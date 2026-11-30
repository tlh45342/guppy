#include "svfs.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
static FILE *image;
static unsigned calls,fail_at;
static int failed;
static int fault(void) { if(++calls==fail_at) failed=1; return failed; }
bool vblk_read_bytes(vblk_t *d,uint64_t off,uint32_t len,void *dst)
{ (void)d; return !fseek(image,(long)off,SEEK_SET)&&fread(dst,1,len,image)==len; }
bool vblk_write_bytes(vblk_t *d,uint64_t off,uint32_t len,const void *src)
{ return !d->ro&&!fault()&&!fseek(image,(long)off,SEEK_SET)&&fwrite(src,1,len,image)==len; }
bool vblk_flush(vblk_t *d) { (void)d; return !fault()&&fflush(image)==0; }
uint64_t vblk_size_bytes(vblk_t *d) { (void)d; return 2494464; }
int main(int argc,char **argv)
{
    vblk_t d={0}; svfs_super_t s; svfs_inode_t n;
    svfs_check_t b; svfs_dir_check_t q;
    uint16_t id; size_t done; int rc;
    unsigned char data[5000]; memset(data,0x5a,sizeof data);
    assert(argc==4); image=fopen(argv[1],"r+b"); assert(image);
    assert(!svfs_read_super(&d,&s));
    assert(!svfs_resolve(&d,&s,"/file",&id,&n));
    fail_at=(unsigned)strtoul(argv[3],NULL,10);
    if(!strcmp(argv[2],"write")) rc=svfs_write(&d,&s,id,4096,data,sizeof data,&done);
    else if(!strcmp(argv[2],"truncate")) rc=svfs_truncate(&d,&s,id,0);
    else if(!strcmp(argv[2],"mkdir")) rc=svfs_mkdir(&d,&s,1,"new",0755,0,0,1,&id);
    else rc=svfs_rmdir(&d,&s,1,"empty",1);
    assert(!fclose(image)); image=fopen(argv[1],"rb"); assert(image); d.ro=true;
    assert(svfs_check_blocks(&d,&b)>=0); assert(svfs_check_dirs(&d,&q)>=0);
    printf("%u %d %d %u %u %u %u %u %u\n",calls,failed,rc,b.duplicate_blocks,b.free_owned,b.bad_blocks,b.lost_blocks,q.link_errors,q.orphans);
    assert(!b.duplicate_blocks&&!b.free_owned&&!b.bad_blocks);
    if(failed) assert(rc!=0);
    fclose(image); return 0;
}
