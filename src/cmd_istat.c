#include "svfs.h"
#include "app_printf.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <inttypes.h>

static void stamp(const char *label,uint32_t value)
{
    time_t t=(time_t)value;
    struct tm *tm=gmtime(&t);
    char buf[40];
    if(tm&&strftime(buf,sizeof buf,"%Y-%m-%d %H:%M:%S UTC",tm))
        app_printf("%s: %s (raw %" PRIu32 ")\n",label,buf,value);
    else app_printf("%s: raw %" PRIu32 "\n",label,value);
}

int cmd_istat(int argc,char **argv)
{
    vblk_t *dev;
    vblk_t view;
    svfs_super_t s;
    svfs_inode_t n;
    uint32_t ino=0;
    unsigned type;
    const char *kind;
    if(argc!=3||!argv[2][0]) goto usage;
    for(const char *p=argv[2];*p;++p) {
        if(*p<'0'||*p>'9'||ino>6553u) goto usage;
        ino=ino*10u+(unsigned)(*p-'0');
        if(ino>65535u) goto usage;
    }
    if(!ino) goto usage;
    dev=vblk_open(argv[1]);
    if(!dev) { fprintf(stderr,"istat: unknown device\n"); return 1; }
    view=*dev; view.ro=true;
    if(svfs_read_super(&view,&s)) {
        fprintf(stderr,"istat: invalid or unsupported SVFS superblock\n"); return 1;
    }
    if(svfs_read_inode(&view,&s,ino,&n)) {
        fprintf(stderr,"istat: inode out of range or unreadable\n"); return 1;
    }
    type=n.mode&SVFS_IFMT;
    kind=type==SVFS_IFDIR?"directory":type==020000u?"character device":type==060000u?"block device":"regular file";
    app_printf("Device: %s\nFilesystem: svfs (V5 layout)\nInode: %" PRIu32 "\n",argv[1],ino);
    app_printf("Inode offset: %" PRIu32 "\n",1024u+(ino-1u)*32u);
    app_printf("Allocation: %s\n",n.mode&SVFS_IALLOC?"allocated":"unallocated");
    app_printf("Raw mode: %07o\n",(unsigned)n.mode);
    app_printf("Type: %s\n",n.mode&SVFS_IALLOC?kind:"not allocated");
    app_printf("Permissions: %04o\nSize: %" PRIu32 "\nLinks: %u\nUID: %u\nGID: %u\n",(unsigned)(n.mode&07777u),n.size,(unsigned)n.nlink,(unsigned)n.uid,(unsigned)n.gid);
    stamp("Access",n.atime); stamp("Modify",n.mtime);
    app_printf("Change: unavailable (not stored in V5)\n");
    if(!(n.mode&SVFS_IALLOC)) app_printf("Addressing: raw unallocated inode\n");
    else if(type==020000u||type==060000u) app_printf("Addressing: special device (not data blocks)\n");
    else app_printf("Addressing: %s\n",n.mode&SVFS_ILARG?"single indirect":"direct");
    for(unsigned j=0;j<8;++j) {
        unsigned b=n.addr[j];
        app_printf("addr[%u]: %u",j,b);
        if(b&&(n.mode&SVFS_IALLOC)&&(type==0||type==SVFS_IFDIR)) {
            if(b<(unsigned)s.inode_blocks+2||b>=s.blocks) app_printf(" (out of range)");
            else app_printf(" (byte offset %lu)",(unsigned long)b*512ul);
        }
        app_printf("\n");
    }
    return 0;
usage:
    fprintf(stderr,"usage: istat <device> <inode-number>\n"); return 1;
}
