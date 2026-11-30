#include "svfs.h"
#include "vfs.h"
#include <errno.h>
extern const filesystem_type_t VFS_SVFS;
int vfs_mount_count(void) { return 0; }
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
static FILE *image;
#define CAPACITY 2494464u
static unsigned char volatile_disk[CAPACITY], persistent_disk[CAPACITY];
static unsigned calls,fail_at;
static int failed;
static int fault(void) { if(++calls==fail_at) failed=1; return failed; }
bool vblk_read_bytes(vblk_t *d,uint64_t off,uint32_t len,void *dst)
{
    (void)d;
    if(off>CAPACITY||len>CAPACITY-off) return false;
    memcpy(dst,volatile_disk+off,len); return true;
}
bool vblk_write_bytes(vblk_t *d,uint64_t off,uint32_t len,const void *src)
{
    if(d->ro||off>CAPACITY||len>CAPACITY-off) return false;
    if(fault()) { ++d->io_errors; return false; }
    memcpy(volatile_disk+off,src,len); return true;
}
bool vblk_flush(vblk_t *d)
{
    (void)d;
    if(fault()) { ++d->io_errors; return false; }
    memcpy(persistent_disk,volatile_disk,CAPACITY); return true;
}
uint64_t vblk_size_bytes(vblk_t *d) { (void)d; return CAPACITY; }
int main(int argc,char **argv)
{
    vblk_t d={0}; superblock_t *sb; inode_t *n,*dest;
    svfs_check_t b; svfs_dir_check_t q;
    int rc; unsigned before;
    assert(argc==4); image=fopen(argv[1],"rb"); assert(image);
    assert(fread(persistent_disk,1,CAPACITY,image)==CAPACITY);
    assert(!fclose(image));
    memcpy(volatile_disk,persistent_disk,CAPACITY);
    assert(!VFS_SVFS.mount(&d,"rw",&sb));
    assert(!sb->root->i_op->lookup(sb->root,"file",&n)&&n);
    assert(!sb->root->i_op->lookup(sb->root,"empty",&dest)&&dest);
    fail_at=(unsigned)strtoul(argv[3],NULL,10);
    if(!strcmp(argv[2],"link")) rc=dest->i_op->link(dest,"alias",n);
    else if(!strcmp(argv[2],"unlink")) rc=sb->root->i_op->unlink(sb->root,"file");
    else if(!strcmp(argv[2],"rename")) rc=sb->root->i_op->rename(sb->root,"file",dest,"moved");
    else if(!strcmp(argv[2],"create")) rc=dest->i_op->create(dest,"new",0644,&n);
    else return 2;
    if(failed) {
        assert(rc!=0);
        before=calls;
        assert(sb->root->i_op->mkdir(sb->root,"blocked",0755)<0);
        assert(sb->s_flags&VFS_SB_RDONLY);
        assert(calls==before);
    } else assert(!rc);
    VFS_SVFS.umount(sb);
    memcpy(volatile_disk,persistent_disk,CAPACITY); d.ro=true;
    int br=svfs_check_blocks(&d,&b), qr=svfs_check_dirs(&d,&q);
    assert(br>=0&&qr>=0);
    assert(!b.duplicate_blocks&&!b.free_owned&&!b.bad_blocks&&!b.bad_free_chain);
    if(!failed) assert(!br&&!qr);
    printf("%u %d %d %u %u %u %u %u %u %u\n",calls,failed,rc,b.lost_blocks,q.link_errors,q.orphans,q.bad_entries,q.bad_dots,q.bad_parents,b.bad_inodes);
    return 0;
}
