#include "svfs.h"
#include "app_printf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif
int cmd_icat(int argc,char **argv)
{
    int hex=argc==4&&!strcmp(argv[1],"-x"),rc=1;
    unsigned ino=0;
    vblk_t *d,view;
    svfs_super_t s;
    svfs_inode_t n;
    uint8_t *buf;
    size_t got;
    if(argc!=(hex?4:3)) goto usage;
    const char *p=argv[hex?3:2];
    if(!*p) goto usage;
    for(;*p;++p) {
        if(*p<'0'||*p>'9'||ino>6553u) goto usage;
        ino=ino*10u+(unsigned)(*p-'0');
        if(ino>65535u) goto usage;
    }
    if(!ino) goto usage;
    d=vblk_open(argv[hex?2:1]);
    if(!d) goto error;
    view=*d; view.ro=true;
    if(svfs_read_super(&view,&s)||svfs_read_inode(&view,&s,ino,&n)) goto error;
    if(!(n.mode&SVFS_IALLOC)||((n.mode&SVFS_IFMT)!=0&&(n.mode&SVFS_IFMT)!=SVFS_IFDIR)||
       n.size>((n.mode&SVFS_ILARG)?1048576u:4096u)) goto error;
    buf=malloc(n.size?n.size:1);
    if(!buf) goto error;
    if(svfs_read(&view,&s,&n,0,buf,n.size,&got)||got!=n.size) { free(buf); goto error; }
    if(hex) {
        for(unsigned i=0;i<n.size;i+=16) {
            unsigned len=n.size-i<16?n.size-i:16;
            app_printf("%08x  ",i);
            for(unsigned j=0;j<16;++j) {
                if(j<len) app_printf("%02x ",buf[i+j]); else app_printf("   ");
            }
            app_printf(" |");
            for(unsigned j=0;j<len;++j) app_printf("%c",buf[i+j]>=32&&buf[i+j]<=126?buf[i+j]:'.');
            app_printf("|\n");
        }
        rc=0;
    } else {
#ifdef _WIN32
        int old;
        if(fflush(stdout)||(old=_setmode(_fileno(stdout),_O_BINARY))==-1) { free(buf); goto error; }
#endif
        rc=fwrite(buf,1,n.size,stdout)!=n.size||fflush(stdout)!=0;
#ifdef _WIN32
        if(_setmode(_fileno(stdout),old)==-1) rc=1;
#endif
    }
    free(buf); return rc;
usage:
    fprintf(stderr,"usage: icat [-x] <device> <inode-number>\n"); return 1;
error:
    fprintf(stderr,"icat: unreadable inode, unsupported type or invalid SVFS metadata\n"); return 1;
}
