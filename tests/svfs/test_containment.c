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
static int failed, fail_read;
static int fault(void) { if(++calls==fail_at) failed=1; return failed; }
bool vblk_read_bytes(vblk_t *d,uint64_t off,uint32_t len,void *dst)
{
    if(fail_read) { ++d->io_errors; return false; }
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
    vblk_t d={0}; superblock_t *sb; inode_t *n,*other; file_t *f;
    uint64_t pos=4096; unsigned before; char data[5000]={0};
    assert(argc==2); image=fopen(argv[1],"rb"); assert(image);
    assert(fread(persistent_disk,1,CAPACITY,image)==CAPACITY);
    assert(!fclose(image));
    memcpy(volatile_disk,persistent_disk,CAPACITY);
    assert(!VFS_SVFS.mount(&d,"rw",&sb));
    assert(!sb->root->i_op->lookup(sb->root,"file",&n)&&n);
    assert(!n->i_fop->open(n,&f,VFS_O_RDWR,0));
    assert(sb->root->i_op->create(sb->root,"file",0644,&other)==-EEXIST);
    assert(!(sb->s_flags&VFS_SB_RDONLY));
    fail_at=calls+12;
    assert(f->f_op->write(f,data,sizeof data,&pos)<(ssize_t)sizeof data);
    assert(failed && d.io_errors && (sb->s_flags&VFS_SB_RDONLY));
    before=calls;
    assert(f->f_op->write(f,data,1,&pos)<0);
    assert(n->i_op->truncate(n,0)<0);
    assert(sb->root->i_op->mkdir(sb->root,"blocked",0755)<0);
    assert(sb->root->i_op->unlink(sb->root,"file")<0);
    assert(sb->root->i_op->create(sb->root,"blocked",0644,&other)<0);
    assert(calls==before);
    pos=0; assert(f->f_op->read(f,data,1,&pos)==1);
    f->f_op->release(f); VFS_SVFS.umount(sb);
    memcpy(volatile_disk,persistent_disk,CAPACITY);
    /* Reload the original clean fixture, not the interrupted state. */
    image=fopen(argv[1],"rb"); assert(image);
    assert(fread(volatile_disk,1,CAPACITY,image)==CAPACITY); fclose(image);
    memcpy(persistent_disk,volatile_disk,CAPACITY);
    failed=0; fail_at=0;
    assert(!VFS_SVFS.mount(&d,"rw",&sb));
    assert(!sb->root->i_op->lookup(sb->root,"file",&n)&&n);
    assert(!n->i_fop->open(n,&f,VFS_O_RDWR,0));
    fail_read=1; pos=0;
    assert(f->f_op->read(f,data,1,&pos)<0);
    assert(sb->s_flags&VFS_SB_RDONLY);
    fail_read=0; before=calls;
    assert(f->f_op->write(f,data,1,&pos)<0 && calls==before);
    f->f_op->release(f); VFS_SVFS.umount(sb);
    assert(!VFS_SVFS.mount(&d,"rw",&sb));
    VFS_SVFS.umount(sb);
    puts("PASS: read failure and clean writable remount");
    puts("PASS: fault latch, existing handle, mutation rejection, read and unmount");
    return 0;
}
