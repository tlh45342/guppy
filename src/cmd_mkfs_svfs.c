#include "svfs.h"
#include "vfs.h"
#include "app_printf.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

int cmd_mkfs_svfs(int argc,char **argv)
{
    vblk_t *dev;
    svfs_super_t s={0};
    svfs_inode_t root={0};
    uint8_t raw[512]={0};
    uint64_t blocks;
    uint32_t b,first,count;
    char *end;
    unsigned long requested=0;
    if(argc!=2 && argc!=4) goto usage;
    if(argc==4) {
        if(strcmp(argv[2],"--blocks")||!argv[3][0]) goto usage;
        for(const char *p=argv[3];*p;++p) if(*p<'0'||*p>'9') goto usage;
        requested=strtoul(argv[3],&end,10);
        if(*end||!requested||requested>65535) goto usage;
    }
    dev=vblk_open(argv[1]);
    if(!dev||dev->ro||vfs_mount_count()!=0) {
        fprintf(stderr,"mkfs.svfs: unknown/read-only device or active mounts\n");
        return 1;
    }
    blocks=vblk_size_bytes(dev)/512;
    if(requested) {
        if(requested>blocks) goto usage;
        blocks=requested;
    }
    if(blocks>65535||blocks<84) goto usage;
    s.blocks=(uint16_t)blocks; s.inode_blocks=80;
    first=82;
    /* Invalidate old metadata before constructing the new filesystem. */
    if(!vblk_write_bytes(dev,512,512,raw)) goto fail;
    for(b=2;b<first;++b)
        if(!vblk_write_bytes(dev,(uint64_t)b*512,512,raw)) goto fail;
    /* Build the historical stack in descending block order, reserving root. */
    for(b=(uint32_t)blocks-1;b>first;--b)
        if(svfs_free_block(dev,&s,(uint16_t)b)) goto fail;
    for(b=2;b<=101;++b) s.inode_cache[s.inode_cache_count++]=(uint16_t)b;
    root.mode=SVFS_IALLOC|SVFS_IFDIR|0755;
    root.nlink=2; root.size=32; root.addr[0]=(uint16_t)first;
    root.atime=root.mtime=(uint32_t)time(NULL);
    if(svfs_encode_dirent(1,".",raw)||svfs_encode_dirent(1,"..",raw+16)||
       !vblk_write_bytes(dev,(uint64_t)first*512,512,raw)||
       svfs_write_inode(dev,&s,1,&root)||
       svfs_count_free(dev,&s,&count)||count!=blocks-first-1||
       svfs_write_super(dev,&s)||!vblk_flush(dev)) goto fail;
    app_printf("mkfs.svfs: %u blocks, 1280 inodes, %u free blocks\n",(unsigned)blocks,(unsigned)count);
    return 0;
fail:
    fprintf(stderr,"mkfs.svfs: format failed; device may be partially formatted\n");
    return 1;
usage:
    fprintf(stderr,"usage: mkfs.svfs <device> [--blocks N] (84..65535 blocks)\n");
    return 1;
}
