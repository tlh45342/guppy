#include "svfs.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
static FILE *image;
static unsigned writes,fail_at;
bool vblk_read_bytes(vblk_t *d,uint64_t off,uint32_t len,void *dst)
{ (void)d; return !fseek(image,(long)off,SEEK_SET)&&fread(dst,1,len,image)==len; }
bool vblk_write_bytes(vblk_t *d,uint64_t off,uint32_t len,const void *src)
{ if(d->ro||++writes==fail_at) return false; return !fseek(image,(long)off,SEEK_SET)&&fwrite(src,1,len,image)==len; }
bool vblk_flush(vblk_t *d) { (void)d; return fflush(image)==0; }
uint64_t vblk_size_bytes(vblk_t *d) { (void)d; return 2494464; }
int main(int argc,char **argv)
{
    vblk_t d={0}; svfs_super_t s; svfs_inode_t n; svfs_check_t r; svfs_dir_check_t q;
    uint16_t id,b,prev; uint32_t count; uint8_t raw[512],zero[512]={0};
    assert(argc==2); image=fopen(argv[1],"r+b"); assert(image);
    assert(!svfs_read_super(&d,&s));
    assert(!svfs_alloc_inode(&d,&s,0644,&id));
    assert(!svfs_write_super(&d,&s));
    assert(!svfs_read_inode(&d,&s,id,&n));
    /* Link test file in root so both independent checks can pass. */
    { svfs_inode_t root; uint8_t e[16];
      assert(!svfs_read_inode(&d,&s,1,&root)&&root.size==32);
      assert(!svfs_encode_dirent(id,"test",e));
      assert(vblk_write_bytes(&d,(uint64_t)root.addr[0]*512+32,16,e));
      root.size=48; assert(!svfs_write_inode(&d,&s,1,&root));
      n.nlink=1; assert(!svfs_write_inode(&d,&s,id,&n)); }
    assert(!svfs_count_free(&d,&s,&count));
    for(unsigned j=0;j<8;++j) {
        assert(!svfs_ensure_block(&d,&s,id,j,&b));
        assert(vblk_read_bytes(&d,(uint64_t)b*512,512,raw)&&!memcmp(raw,zero,512));
        prev=b; unsigned before=writes;
        assert(!svfs_ensure_block(&d,&s,id,j,&b)&&b==prev&&writes==before);
        assert(!svfs_read_inode(&d,&s,id,&n)&&n.addr[j]==b&&n.size==j*512);
        n.size=(j+1)*512; assert(!svfs_write_inode(&d,&s,id,&n));
        assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q));
        assert(r.free_blocks==count-j-1);
    }
    {
        uint16_t old[8], mapped;
        unsigned points[]={8,255,256,1791,1792,2047};
        assert(!svfs_read_inode(&d,&s,id,&n));
        memcpy(old,n.addr,sizeof old);
        memset(raw,0x5a,512);
        for(unsigned j=0;j<8;++j) assert(vblk_write_bytes(&d,(uint64_t)old[j]*512,512,raw));
        for(unsigned j=0;j<sizeof points/sizeof points[0];++j) {
            unsigned logical=points[j];
            assert(!svfs_ensure_block(&d,&s,id,logical,&b));
            assert(vblk_read_bytes(&d,(uint64_t)b*512,512,raw)&&!memcmp(raw,zero,512));
            assert(!svfs_read_inode(&d,&s,id,&n)&&(n.mode&SVFS_ILARG));
            n.size=(logical+1)*512; assert(!svfs_write_inode(&d,&s,id,&n));
            assert(!svfs_map_block(&d,&s,&n,logical,&mapped)&&mapped==b);
            unsigned before=writes;
            assert(!svfs_ensure_block(&d,&s,id,logical,&mapped)&&mapped==b&&writes==before);
            assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q));
        }
        for(unsigned j=0;j<8;++j) {
            assert(!svfs_map_block(&d,&s,&n,j,&mapped)&&mapped==old[j]);
            assert(vblk_read_bytes(&d,(uint64_t)mapped*512,512,raw));
            for(unsigned k=0;k<512;++k) assert(raw[k]==0x5a);
        }
        assert(!svfs_map_block(&d,&s,&n,9,&mapped)&&mapped==0);
        assert(svfs_ensure_block(&d,&s,id,2048,&b)==-1);
        assert(r.free_blocks==count-8-6-4);
        puts("PASS: promotion, preserved data, sparse mapping, indirect boundaries, accounting");
    }
    d.ro=true; assert(svfs_ensure_block(&d,&s,id,0,&b)==-1); d.ro=false;
    fclose(image); image=fopen(argv[1],"r+b"); assert(image);
    assert(!svfs_read_super(&d,&s)&&!svfs_read_inode(&d,&s,id,&n)&&n.size==1048576);
    assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q));
    printf("PASS: eight direct blocks, zeroing, reuse, read-only, persistence, fsck after each allocation\n");
    {
        uint8_t payload[5000], result[5000];
        size_t done;
        memset(payload,0x37,sizeof payload);
        assert(!svfs_truncate(&d,&s,id,0));
        assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q)&&r.free_blocks==count);
        assert(!svfs_write(&d,&s,id,0,payload,sizeof payload,&done)&&done==sizeof payload);
        assert(!svfs_read_inode(&d,&s,id,&n)&&n.size==5000);
        assert(!svfs_read(&d,&s,&n,0,result,sizeof result,&done)&&done==5000&&!memcmp(payload,result,5000));
        assert(!svfs_write(&d,&s,id,510,"ABCD",4,&done)&&done==4);
        assert(!svfs_read_inode(&d,&s,id,&n));
        assert(!svfs_read(&d,&s,&n,508,result,8,&done)&&!memcmp(result,"77ABCD77",8));
        assert(!svfs_truncate(&d,&s,id,513));
        assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q)&&r.free_blocks==count-3);
        assert(!svfs_truncate(&d,&s,id,900));
        assert(!svfs_read_inode(&d,&s,id,&n));
        assert(!svfs_read(&d,&s,&n,513,result,387,&done)&&done==387);
        for(unsigned j=0;j<387;++j) assert(!result[j]);
        assert(!svfs_write(&d,&s,id,8193,"X",1,&done)&&done==1);
        assert(!svfs_read_inode(&d,&s,id,&n)&&n.size==8194);
        assert(!svfs_read(&d,&s,&n,4096,result,4098,&done)&&done==4098);
        for(unsigned j=0;j<4097;++j) assert(!result[j]);
        assert(result[4097]=='X');
        assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q));
        assert(!svfs_truncate(&d,&s,id,0));
        assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q)&&r.free_blocks==count);
        puts("PASS: byte writes, cross-block overwrite, sparse gap, shrink, regrow, complete reclamation");
    }
    {
        uint16_t found; svfs_inode_t root;
        char name[15];
        assert(svfs_dir_insert(&d,&s,1,"test",id)==1);
        assert(svfs_dir_insert(&d,&s,1,".",id)==-1);
        assert(svfs_dir_remove(&d,&s,1,"..",&found)==-1);
        assert(svfs_dir_insert(&d,&s,1,"123456789012345",id)==-1);
        assert(svfs_dir_insert(&d,&s,1,"a/b",id)==-1);
        assert(svfs_dir_insert(&d,&s,1,"bad",0)==-1);
        assert(svfs_dir_remove(&d,&s,1,"missing",&found)==1);
        assert(!svfs_dir_remove(&d,&s,1,"test",&found)&&found==id);
        assert(!svfs_dir_insert(&d,&s,1,"12345678901234",id));
        assert(!svfs_read_inode(&d,&s,1,&root)&&root.size==48);
        assert(!svfs_lookup(&d,&s,&root,"12345678901234",&found)&&found==id);
        /* Use multiple links with caller-managed link counts. */
        for(unsigned j=0;j<254;++j) {
            snprintf(name,sizeof name,"entry%03u",j);
            assert(!svfs_dir_insert(&d,&s,1,name,id));
        }
        /* 255 links is the maximum representable in the V5 inode. */
        assert(!svfs_read_inode(&d,&s,id,&n)); n.nlink=255;
        assert(!svfs_write_inode(&d,&s,id,&n));
        assert(!svfs_read_inode(&d,&s,1,&root)&&root.size==4112&&(root.mode&SVFS_ILARG));
        assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q));
        assert(!svfs_dir_remove(&d,&s,1,"entry031",&found)&&found==id);
        assert(!svfs_dir_insert(&d,&s,1,"replacement",id));
        assert(!svfs_read_inode(&d,&s,1,&root)&&root.size==4112);
        assert(!svfs_lookup(&d,&s,&root,"replacement",&found)&&found==id);
        assert(svfs_lookup(&d,&s,&root,"entry031",&found)==1);
        d.ro=true; assert(svfs_dir_insert(&d,&s,1,"readonly",id)==-1);
        assert(svfs_dir_remove(&d,&s,1,"replacement",&found)==-1); d.ro=false;
        assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q));
        puts("PASS: directory insertion, removal, slot reuse, 14-byte names, promotion, protection, fsck");
    }
    {
        uint16_t created,found; size_t done;
        uint32_t free_before,ino_before;
        assert(!svfs_check_blocks(&d,&r));
        free_before=r.free_blocks; ino_before=r.free_inodes;
        assert(!svfs_create(&d,&s,1,"hello.c",0640,42,7,123456789,&created));
        assert(!svfs_resolve(&d,&s,"/hello.c",&found,&n)&&found==created);
        assert(n.mode==0100640&&n.uid==42&&n.gid==7&&n.nlink==1&&n.size==0);
        assert(n.atime==123456789&&n.mtime==123456789);
        assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q)&&r.free_blocks==free_before&&r.free_inodes==ino_before-1);
        unsigned before=writes;
        assert(svfs_create(&d,&s,1,"hello.c",0644,0,0,0,&found)==1);
        assert(svfs_create(&d,&s,1,"..",0644,0,0,0,&found)==-1);
        assert(svfs_create(&d,&s,created,"bad",0644,0,0,0,&found)==-1);
        assert(svfs_create(&d,&s,1,"bad",0100000,0,0,0,&found)==-1);
        d.ro=true; assert(svfs_create(&d,&s,1,"readonly",0644,0,0,0,&found)==-1); d.ro=false;
        assert(writes==before);
        assert(!svfs_write(&d,&s,created,0,"hello world",11,&done)&&done==11);
        assert(!svfs_resolve(&d,&s,"/hello.c",&found,&n)&&found==created&&n.size==11);
        assert(!svfs_read(&d,&s,&n,0,raw,11,&done)&&done==11&&!memcmp(raw,"hello world",11));
        assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q)&&r.free_blocks==free_before-1);
        fclose(image); image=fopen(argv[1],"r+b"); assert(image);
        assert(!svfs_read_super(&d,&s)&&!svfs_resolve(&d,&s,"/hello.c",&found,&n)&&found==created);
        assert(!svfs_read(&d,&s,&n,0,raw,11,&done)&&done==11&&!memcmp(raw,"hello world",11));
        puts("PASS: create, metadata, duplicate rejection without writes, pathname, write/read, reopen, fsck");
    }
    {
        uint16_t a,b,c,found; svfs_inode_t root;
        uint32_t fb,fi;
        assert(!svfs_check_blocks(&d,&r)); fb=r.free_blocks; fi=r.free_inodes;
        assert(!svfs_mkdir(&d,&s,1,"usr",0755,42,7,123456789,&a));
        assert(!svfs_mkdir(&d,&s,a,"bin",0750,42,7,123456790,&b));
        assert(!svfs_resolve(&d,&s,"/usr/bin",&found,&n)&&found==b&&n.nlink==2&&n.mode==0140750);
        assert(n.uid==42&&n.gid==7&&n.atime==123456790);
        assert(!svfs_lookup(&d,&s,&n,".",&found)&&found==b);
        assert(!svfs_lookup(&d,&s,&n,"..",&found)&&found==a);
        assert(!svfs_read_inode(&d,&s,a,&n)&&n.nlink==3);
        assert(!svfs_read_inode(&d,&s,1,&root)&&root.nlink==3);
        assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q)&&r.free_blocks==fb-2&&r.free_inodes==fi-2);
        unsigned before=writes;
        assert(svfs_mkdir(&d,&s,1,"usr",0755,0,0,0,&c)==1);
        assert(svfs_rmdir(&d,&s,1,"usr",0)==2);
        assert(svfs_rmdir(&d,&s,1,".",0)==-1);
        assert(svfs_rmdir(&d,&s,1,"hello.c",0)==-1);
        assert(svfs_rmdir(&d,&s,1,"missing",0)==1);
        d.ro=true; assert(svfs_mkdir(&d,&s,1,"bad",0755,0,0,0,&c)==-1);
        assert(svfs_rmdir(&d,&s,a,"bin",0)==-1); d.ro=false;
        assert(writes==before);
        fclose(image); image=fopen(argv[1],"r+b"); assert(image);
        assert(!svfs_read_super(&d,&s)&&!svfs_resolve(&d,&s,"/usr/bin",&found,&n)&&found==b);
        assert(!svfs_rmdir(&d,&s,a,"bin",123456791));
        assert(!svfs_read_inode(&d,&s,a,&n)&&n.nlink==2);
        assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q)&&r.free_blocks==fb-1&&r.free_inodes==fi-1);
        assert(!svfs_rmdir(&d,&s,1,"usr",123456792));
        assert(!svfs_read_inode(&d,&s,1,&root)&&root.nlink==2);
        assert(!svfs_read_inode(&d,&s,a,&n)&&!n.mode);
        assert(!svfs_read_inode(&d,&s,b,&n)&&!n.mode);
        assert(!svfs_check_blocks(&d,&r)&&!svfs_check_dirs(&d,&q)&&r.free_blocks==fb&&r.free_inodes==fi);
        puts("PASS: nested mkdir/rmdir, dots, parent links, rejection without writes, reopen, full reclamation");
    }
    /* Fill remaining space using the allocator, then test ENOSPC on a new inode. */
    assert(!svfs_alloc_inode(&d,&s,0644,&id));
    while(!svfs_alloc_block(&d,&s,&b)) {}
    assert(!svfs_write_super(&d,&s));
    assert(svfs_ensure_block(&d,&s,id,0,&b)==1);
    fclose(image); puts("PASS: ENOSPC"); return 0;
}
