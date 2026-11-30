#include "svfs.h"
#include "app_printf.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif

static int number(const char *p,unsigned *n)
{
    *n=0;
    if(!*p) return -1;
    for(;*p;++p) {
        if(*p<'0'||*p>'9'||*n>6553u) return -1;
        *n=*n*10u+(unsigned)(*p-'0');
        if(*n>65535u) return -1;
    }
    return 0;
}
static unsigned word(const uint8_t *p) { return p[0]|((unsigned)p[1]<<8); }

static int query(int argc,char **argv,int owners_only)
{
    vblk_t *d,view;
    svfs_super_t s;
    svfs_inode_t node;
    unsigned b,refs=0,owners=0,free_hit=0,n;
    uint8_t raw[512],seen[8192]={0};
    uint16_t stack[100];
    int incomplete=0;
    if(argc!=3||number(argv[2],&b)) goto usage;
    d=vblk_open(argv[1]); if(!d) goto error;
    view=*d; view.ro=true;
    if(svfs_read_super(&view,&s)) goto error;
    app_printf("Device: %s\nFilesystem: svfs\nBlock: %u\nBlock size: 512\nByte offset: %lu\n",argv[1],b,(unsigned long)b*512ul);
    if(b>=s.blocks) { app_printf("Status: OUTSIDE FILESYSTEM\n"); return 0; }
    if(b<(unsigned)s.inode_blocks+2) { app_printf("Status: RESERVED\n"); return 0; }
    for(unsigned i=1;i<=s.inode_blocks*16u;++i) {
        unsigned hits=0,type;
        if(svfs_read_inode(&view,&s,i,&node)) goto error;
        type=node.mode&SVFS_IFMT;
        if(!(node.mode&SVFS_IALLOC)||(type!=0&&type!=SVFS_IFDIR)) continue;
        for(unsigned j=0;j<8;++j) {
            unsigned a=node.addr[j];
            if(!a) continue;
            if(a==b) { ++hits; app_printf("Owner: inode %u (%s), %s slot %u\n",i,type?"directory":"file",node.mode&SVFS_ILARG?"indirect":"direct",j); }
            if(!(node.mode&SVFS_ILARG)) continue;
            if(a<(unsigned)s.inode_blocks+2||a>=s.blocks) { incomplete=1; continue; }
            if(!vblk_read_bytes(&view,(uint64_t)a*512,512,raw)) goto error;
            for(unsigned k=0;k<256;++k) if(word(raw+2*k)==b) {
                ++hits; app_printf("Owner: inode %u (%s), logical block %u via %u\n",i,type?"directory":"file",j*256+k,a);
            }
        }
        if(hits) { ++owners; refs+=hits; }
    }
    n=s.free_count; memcpy(stack,s.free_blocks,sizeof stack);
    while(n) {
        unsigned a=stack[--n];
        if(!a) { if(n) incomplete=1; break; }
        if(a<(unsigned)s.inode_blocks+2||a>=s.blocks||(seen[a/8]&(1u<<(a%8)))) { incomplete=1; break; }
        seen[a/8]|=1u<<(a%8);
        if(a==b) free_hit=1;
        if(!n) {
            if(!vblk_read_bytes(&view,(uint64_t)a*512,512,raw)) goto error;
            n=word(raw); if(n>100) { incomplete=1; break; }
            for(unsigned j=0;j<n;++j) stack[j]=(uint16_t)word(raw+2+2*j);
        }
    }
    app_printf("Reserved: No\nFree list: %s\nInode owners: %u\nReferences: %u\n",free_hit?"Yes":incomplete?"Unknown":"No",owners,refs);
    app_printf("Status: %s\n",incomplete?"INCOMPLETE SCAN":free_hit&&refs?"FREE/OWNED CONFLICT":refs>1?"MULTIPLY ALLOCATED":refs?"ALLOCATED":free_hit?"FREE":"LOST");
    return incomplete?1:0;
usage:
    fprintf(stderr,"usage: %s <device> <block>\n",owners_only?"icheck":"blkstat"); return 1;
error:
    fprintf(stderr,"block query: device or SVFS metadata unreadable\n"); return 1;
}
int cmd_blkstat(int argc,char **argv) { return query(argc,argv,0); }
int cmd_icheck(int argc,char **argv) { return query(argc,argv,1); }
int cmd_blkcat(int argc,char **argv)
{
    unsigned b; vblk_t *d; uint8_t raw[512];
    int hex=argc==4&&!strcmp(argv[1],"-x");
    if(argc!=(hex?4:3)||number(argv[hex?3:2],&b)) {
        fprintf(stderr,"usage: blkcat [-x] <device> <512-byte block>\n"); return 1;
    }
    d=vblk_open(argv[hex?2:1]);
    if(!d||((uint64_t)b+1)*512>vblk_size_bytes(d)||!vblk_read_bytes(d,(uint64_t)b*512,512,raw)) {
        fprintf(stderr,"blkcat: block unreadable or outside device\n"); return 1;
    }
    if(!hex) {
#ifdef _WIN32
        /* Binary output is configured below by the platform wrapper. */
        _setmode(_fileno(stdout),_O_BINARY);
#endif
        return fwrite(raw,1,512,stdout)==512?0:1;
    }
    for(unsigned i=0;i<512;i+=16) {
        app_printf("%08lx  ",(unsigned long)b*512+i);
        for(unsigned j=0;j<16;++j) app_printf("%02x ",raw[i+j]);
        app_printf(" |");
        for(unsigned j=0;j<16;++j) app_printf("%c",raw[i+j]>=32&&raw[i+j]<=126?raw[i+j]:'.');
        app_printf("|\n");
    }
    return 0;
}

