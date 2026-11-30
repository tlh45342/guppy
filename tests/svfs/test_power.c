#include "svfs.h"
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
    if(d->ro||fault()||off>CAPACITY||len>CAPACITY-off) return false;
    memcpy(volatile_disk+off,src,len); return true;
}
bool vblk_flush(vblk_t *d)
{
    (void)d;
    if(fault()) return false;
    memcpy(persistent_disk,volatile_disk,CAPACITY); return true;
}
uint64_t vblk_size_bytes(vblk_t *d) { (void)d; return CAPACITY; }
int main(int argc,char **argv)
{
    vblk_t d={0}; svfs_super_t s; svfs_inode_t n;
    svfs_check_t b; svfs_dir_check_t q;
    uint16_t id; size_t done; int rc;
    unsigned char data[5000]; memset(data,0x5a,sizeof data);
    assert(argc==4); image=fopen(argv[1],"rb"); assert(image);
    assert(fread(persistent_disk,1,CAPACITY,image)==CAPACITY);
    assert(!fclose(image));
    memcpy(volatile_disk,persistent_disk,CAPACITY);
    assert(!svfs_read_super(&d,&s));
    assert(!svfs_resolve(&d,&s,"/file",&id,&n));
    fail_at=(unsigned)strtoul(argv[3],NULL,10);
    if(!strcmp(argv[2],"write")) rc=svfs_write(&d,&s,id,4096,data,sizeof data,&done);
    else if(!strcmp(argv[2],"truncate")) rc=svfs_truncate(&d,&s,id,0);
    else if(!strcmp(argv[2],"mkdir")) rc=svfs_mkdir(&d,&s,1,"new",0755,0,0,1,&id);
    else rc=svfs_rmdir(&d,&s,1,"empty",1);
    /* Power loss: discard all unflushed writes. */
    memcpy(volatile_disk,persistent_disk,CAPACITY); d.ro=true;
    assert(svfs_check_blocks(&d,&b)>=0); assert(svfs_check_dirs(&d,&q)>=0);
    printf("%u %d %d %u %u %u %u %u %u\n",calls,failed,rc,b.duplicate_blocks,b.free_owned,b.bad_blocks,b.lost_blocks,q.link_errors,q.orphans);
    assert(!b.duplicate_blocks&&!b.free_owned&&!b.bad_blocks);
    if(failed) assert(rc!=0);
    return 0;
}
