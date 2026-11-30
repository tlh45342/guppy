#include "svfs.h"
#include <stdio.h>
#include <assert.h>
static FILE *image;
static uint64_t capacity;
bool vblk_read_bytes(vblk_t *d,uint64_t off,uint32_t len,void *dst)
{ (void)d; return fseek(image,(long)off,SEEK_SET)==0 && fread(dst,1,len,image)==len; }
bool vblk_write_bytes(vblk_t *d,uint64_t off,uint32_t len,const void *src)
{ (void)d;(void)off;(void)len;(void)src; assert(0); return false; }
uint64_t vblk_size_bytes(vblk_t *d) { (void)d; return capacity; }
int main(int argc,char **argv)
{
    vblk_t dev={0}; svfs_check_t r; svfs_dir_check_t d; int rc,dr;
    if(argc!=2) return 2;
    image=fopen(argv[1],"rb"); if(!image) return 2;
    fseek(image,0,SEEK_END); capacity=ftell(image); dev.ro=true;
    rc=svfs_check_blocks(&dev,&r); dr=svfs_check_dirs(&dev,&d); fclose(image);
    printf("rc=%d blocks=%u reserved=%u used=%u free=%u inodes=%u free_inodes=%u bad_blocks=%u duplicate=%u bad_inodes=%u bad_chain=%u free_owned=%u lost=%u cache_warnings=%u\n",rc,r.blocks,r.reserved,r.used_blocks,r.free_blocks,r.used_inodes,r.free_inodes,r.bad_blocks,r.duplicate_blocks,r.bad_inodes,r.bad_free_chain,r.free_owned,r.lost_blocks,r.cache_warnings);
    printf("dirs=%u entries=%u bad_entries=%u bad_dots=%u bad_parents=%u link_errors=%u orphans=%u\n",d.directories,d.entries,d.bad_entries,d.bad_dots,d.bad_parents,d.link_errors,d.orphans); return rc<0||dr<0?2:(rc||dr);
}

