#include "svfs.h"
#include "app_printf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    vblk_t *dev;
    svfs_super_t s;
    unsigned target, matches, errors;
    unsigned char *seen;
} scan_t;

static void walk(scan_t *c,unsigned ino,const char *path,unsigned depth)
{
    svfs_inode_t n,child;
    uint8_t raw[16];
    size_t got;
    unsigned limit=c->s.inode_blocks*16u;
    if(depth>128) { ++c->errors; return; }
    if(c->seen[ino]) { ++c->errors; return; }
    c->seen[ino]=1;
    if(svfs_read_inode(c->dev,&c->s,ino,&n)||!(n.mode&SVFS_IALLOC)||
       (n.mode&SVFS_IFMT)!=SVFS_IFDIR) { ++c->errors; return; }
    if(n.size>((n.mode&SVFS_ILARG)?1048576u:4096u)) { ++c->errors; return; }
    if(n.size%16) ++c->errors;
    for(unsigned off=0;off+16<=n.size;off+=16) {
        unsigned id,len=0;
        char name[15],*next;
        size_t plen=strlen(path);
        if(svfs_read(c->dev,&c->s,&n,off,raw,16,&got)||got!=16) { ++c->errors; continue; }
        id=raw[0]|((unsigned)raw[1]<<8);
        if(!id) continue;
        while(len<14&&raw[2+len]) ++len;
        memcpy(name,raw+2,len); name[len]=0;
        if(!len||strchr(name,'/')||id>limit) { ++c->errors; continue; }
        if(!strcmp(name,".")||!strcmp(name,"..")) continue;
        if(svfs_read_inode(c->dev,&c->s,id,&child)||!(child.mode&SVFS_IALLOC)) { ++c->errors; continue; }
        next=malloc(plen+len+2);
        if(!next) { ++c->errors; return; }
        sprintf(next,"%s%s%s",path,plen==1?"":"/",name);
        if(!c->target||c->target==id) { app_printf("%u %s\n",id,next); ++c->matches; }
        if((child.mode&SVFS_IFMT)==SVFS_IFDIR) walk(c,id,next,depth+1);
        free(next);
    }
}
int cmd_ncheck(int argc,char **argv)
{
    scan_t c={0};
    vblk_t *d,view;
    svfs_inode_t n;
    if(argc!=2&&argc!=3) goto usage;
    if(argc==3) {
        const char *p=argv[2];
        if(!*p) goto usage;
        for(;*p;++p) {
            if(*p<'0'||*p>'9'||c.target>6553u) goto usage;
            c.target=c.target*10u+(unsigned)(*p-'0');
            if(c.target>65535u) goto usage;
        }
        if(!c.target) goto usage;
    }
    d=vblk_open(argv[1]); if(!d) goto error;
    view=*d; view.ro=true; c.dev=&view;
    if(svfs_read_super(&view,&c.s)||c.target>c.s.inode_blocks*16u) goto error;
    if(c.target&&svfs_read_inode(&view,&c.s,c.target,&n)) goto error;
    if(c.target&&!(n.mode&SVFS_IALLOC)) { fprintf(stderr,"ncheck: inode unallocated\n"); return 1; }
    if(svfs_read_inode(&view,&c.s,1,&n)||!(n.mode&SVFS_IALLOC)||(n.mode&SVFS_IFMT)!=SVFS_IFDIR) goto error;
    c.seen=calloc(c.s.inode_blocks*16u+1,1); if(!c.seen) goto error;
    if(!c.target||c.target==1) { app_printf("1 /\n"); ++c.matches; }
    walk(&c,1,"/",0);
    free(c.seen);
    if(c.target&&!c.matches) app_printf("No reachable pathname found for inode %u\n",c.target);
    if(c.errors) fprintf(stderr,"ncheck: incomplete traversal (%u errors); absence is not proof of orphaning\n",c.errors);
    return c.errors?1:0;
usage:
    fprintf(stderr,"usage: ncheck <device> [inode-number]\n"); return 1;
error:
    fprintf(stderr,"ncheck: invalid device, inode or SVFS metadata\n"); return 1;
}
