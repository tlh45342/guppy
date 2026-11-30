#include "svfs.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
static FILE *image;
bool vblk_read_bytes(vblk_t *d,uint64_t off,uint32_t len,void *dst)
{ (void)d; return fseek(image,(long)off,SEEK_SET)==0 && fread(dst,1,len,image)==len; }
bool vblk_write_bytes(vblk_t *d,uint64_t off,uint32_t len,const void *src)
{ (void)d; return fseek(image,(long)off,SEEK_SET)==0 && fwrite(src,1,len,image)==len; }
uint64_t vblk_size_bytes(vblk_t *d) { (void)d; return 2494464; }
int main(int argc,char **argv)
{
    vblk_t dev={0}; svfs_super_t s; svfs_inode_t i; uint8_t raw[512];
    assert(argc==2); dev.ro=true;
    image=fopen(argv[1],"rb"); assert(image);
    assert(!svfs_read_super(&dev,&s));
    {
        uint8_t a[512], b[512];
        unsigned j;
        assert(vblk_read_bytes(&dev,512,512,a));
        memset(b,0x55,sizeof b);
        assert(!svfs_encode_super(&s,b));
        assert(!memcmp(a,b,408));
        for(j=408;j<512;++j) assert(b[j]==0x55);
        for(j=1;j<=1280;++j) {
            assert(vblk_read_bytes(&dev,1024+(j-1)*32,32,a));
            assert(!svfs_read_inode(&dev,&s,j,&i));
            assert(!svfs_encode_inode(&i,b)&&!memcmp(a,b,32));
        }
        assert(!svfs_encode_dirent(42,"hello.c",b));
        assert(b[0]==42 && !b[1] && !memcmp(b+2,"hello.c",7));
        assert(!svfs_encode_dirent(1,"12345678901234",b));
        assert(svfs_encode_dirent(1,"123456789012345",b));
        assert(svfs_encode_dirent(1,"a/b",b));
        assert(!svfs_encode_dirent(0,NULL,b));
        for(j=0;j<16;++j) assert(!b[j]);
        assert(svfs_write_super(&dev,&s));
        assert(svfs_write_inode(&dev,&s,1,&i));
        puts("SVFS serialization: 1280 inode round trips and superblock fields PASS");
    }
    assert(s.blocks==4000 && s.inode_blocks==80 && s.free_count==2 && s.inode_cache_count==75);
    assert(!svfs_read_inode(&dev,&s,1,&i));
    assert(i.mode==0140755 && i.size==192 && i.addr[0]==3557 && i.nlink==11 && i.uid==3 && i.gid==1);
    assert(i.atime==0x09d424a4u);
    assert(!svfs_read_inode(&dev,&s,4,&i));
    assert(i.size==7308 && i.addr[0]==100 && (i.mode&SVFS_ILARG));
        {
        uint16_t b;
        assert(!svfs_map_block(&dev,&s,&i,0,&b) && b==85);
        assert(!svfs_map_block(&dev,&s,&i,14,&b) && b==99);
        assert(svfs_map_block(&dev,&s,&i,15,&b));
        assert(!svfs_read_inode(&dev,&s,1,&i));
        assert(!svfs_map_block(&dev,&s,&i,0,&b) && b==3557);
        i.addr[0]=4000; assert(svfs_map_block(&dev,&s,&i,0,&b));
        i.addr[0]=81; assert(svfs_map_block(&dev,&s,&i,0,&b));
        i.addr[0]=0; assert(!svfs_map_block(&dev,&s,&i,0,&b) && b==0);
    }
        {
        uint16_t b;
        memset(&i,0,sizeof i);
        i.mode=SVFS_IALLOC|SVFS_ILARG;
        i.size=1048576;
        i.addr[7]=100;
        assert(!svfs_map_block(&dev,&s,&i,1792,&b) && b==85);
        assert(!svfs_map_block(&dev,&s,&i,2047,&b) && b==0);
        assert(svfs_map_block(&dev,&s,&i,2048,&b));
        i.size++;
        assert(svfs_map_block(&dev,&s,&i,2048,&b));
        i.addr[7]=4000;
        assert(svfs_map_block(&dev,&s,&i,1792,&b));
    }
        {
        uint8_t got[8000], expected[8000];
        size_t n;
        assert(!svfs_read_inode(&dev,&s,4,&i));
        assert(vblk_read_bytes(&dev,85u*512,7308,expected));
        assert(!svfs_read(&dev,&s,&i,0,got,sizeof got,&n));
        assert(n==7308 && !memcmp(got,expected,n));
        assert(!svfs_read(&dev,&s,&i,500,got,1000,&n));
        assert(n==1000 && !memcmp(got,expected+500,n));
        assert(!svfs_read(&dev,&s,&i,7300,got,100,&n) && n==8);
        assert(!memcmp(got,expected+7300,n));
        assert(!svfs_read(&dev,&s,&i,7308,got,100,&n) && n==0);
        assert(!svfs_read(&dev,&s,&i,99999,got,100,&n) && n==0);
        assert(!svfs_read_inode(&dev,&s,1,&i));
        assert(vblk_read_bytes(&dev,3557u*512,192,expected));
        assert(!svfs_read(&dev,&s,&i,0,got,512,&n) && n==192);
        assert(!memcmp(got,expected,n));
        i.addr[0]=0; memset(got,255,192); memset(expected,0,192);
        assert(!svfs_read(&dev,&s,&i,0,got,192,&n) && n==192);
        assert(!memcmp(got,expected,n));
        i.addr[0]=4000; assert(svfs_read(&dev,&s,&i,0,got,192,&n) && n==0);
        i.mode=SVFS_IALLOC|020000; assert(svfs_read(&dev,&s,&i,0,got,1,&n));
        i.mode=SVFS_IALLOC; i.size=4097; assert(svfs_read(&dev,&s,&i,0,got,1,&n));
    }
        {
        uint32_t cursor=0;
        svfs_dirent_t e;
        int rc, count=0;
        assert(!svfs_read_inode(&dev,&s,1,&i));
        while ((rc=svfs_readdir(&dev,&s,&i,&cursor,&e))==1) {
            printf("%u %s\n",e.ino,e.name);
            assert(strcmp(e.name,"home32"));
            ++count;
        }
        assert(rc==0 && cursor==192 && count==12);
        assert(svfs_readdir(&dev,&s,&i,&cursor,&e)==0);
        cursor=1; assert(svfs_readdir(&dev,&s,&i,&cursor,&e)==-1);
        cursor=0; i.size=191; assert(svfs_readdir(&dev,&s,&i,&cursor,&e)==-1);
        i.size=192; i.addr[0]=0;
        assert(svfs_readdir(&dev,&s,&i,&cursor,&e)==0 && cursor==192);
        i.mode=SVFS_IALLOC; cursor=0;
        assert(svfs_readdir(&dev,&s,&i,&cursor,&e)==-1);
    }
        {
        uint16_t ino, passwd;
        uint8_t data[128];
        size_t n;
        assert(!svfs_resolve(&dev,&s,"/",&ino,&i) && ino==1);
        assert(!svfs_resolve(&dev,&s,"/etc",&ino,&i) && ino==64);
        assert(!svfs_resolve(&dev,&s,"/etc/passwd",&passwd,&i));
        assert((i.mode&SVFS_IFMT)==0);
        assert(!svfs_read(&dev,&s,&i,0,data,sizeof data-1,&n) && n>0);
        data[n]=0;
        printf("passwd inode=%u size=%u\n",passwd,(unsigned)i.size);
        assert(strstr((char *)data,"root:"));
        assert(!svfs_resolve(&dev,&s,"//etc/./../etc//passwd",&ino,&i) && ino==passwd);
        assert(!svfs_resolve(&dev,&s,"/etc/..",&ino,&i) && ino==1);
        assert(svfs_resolve(&dev,&s,"/home32",&ino,&i)==1);
        assert(svfs_resolve(&dev,&s,"/etc/passwd/",&ino,&i)==-1);
        assert(svfs_resolve(&dev,&s,"/etc/passwd/x",&ino,&i)==-1);
        assert(svfs_resolve(&dev,&s,"/123456789012345",&ino,&i)==-1);
        assert(svfs_resolve(&dev,&s,"etc",&ino,&i)==-1);
    }
        {
        svfs_super_t bad=s;
        uint32_t count;
        assert(!svfs_count_free(&dev,&s,&count) && count==401);
        printf("SVFS free blocks=%u\n",(unsigned)count);
        bad.free_count=2; bad.free_blocks[0]=0; bad.free_blocks[1]=4000;
        assert(svfs_count_free(&dev,&bad,&count));
        bad.free_blocks[1]=81; assert(svfs_count_free(&dev,&bad,&count));
        bad.free_count=3; bad.free_blocks[0]=0;
        bad.free_blocks[1]=bad.free_blocks[2]=3589;
        assert(svfs_count_free(&dev,&bad,&count));
        bad.free_count=101; assert(svfs_count_free(&dev,&bad,&count));
        bad.free_count=1; bad.free_blocks[0]=0;
        assert(!svfs_count_free(&dev,&bad,&count) && count==0);
        bad.free_count=0;
        assert(!svfs_count_free(&dev,&bad,&count) && count==0);
    }
    {
        FILE *original=image;
        svfs_super_t work=s;
        uint16_t blocks[401], b;
        uint32_t count;
        unsigned j;
        assert(svfs_alloc_block(&dev,&work,&b)==-1);
        image=tmpfile(); assert(image);
        rewind(original);
        while(fread(raw,1,512,original)==512) assert(fwrite(raw,1,512,image)==512);
        dev.ro=false;
        {
            uint8_t a[512],b[512];
            svfs_super_t check;
            assert(vblk_read_bytes(&dev,512,512,a));
            work.inode_cache_count=0;
            assert(!svfs_write_super(&dev,&work));
            assert(!svfs_read_super(&dev,&check)&&check.inode_cache_count==0);
            assert(vblk_read_bytes(&dev,512,512,b));
            assert(!memcmp(a+408,b+408,104));
            work=s; assert(!svfs_write_super(&dev,&work));
            assert(vblk_read_bytes(&dev,512,512,b)&&!memcmp(a,b,512));
        }
        for(j=0;j<401;++j) {
            assert(!svfs_alloc_block(&dev,&work,&blocks[j]));
            assert(!svfs_count_free(&dev,&work,&count) && count==400-j);
        }
        assert(svfs_alloc_block(&dev,&work,&b)==1);
        for(j=0;j<401;++j) {
            assert(!svfs_free_block(&dev,&work,blocks[j]));
            assert(!svfs_count_free(&dev,&work,&count) && count==j+1);
        }
        assert(svfs_free_block(&dev,&work,blocks[0])==-1);
        assert(svfs_free_block(&dev,&work,81)==-1);
        assert(svfs_free_block(&dev,&work,4000)==-1);
        for(j=401;j>0;--j) {
            assert(!svfs_alloc_block(&dev,&work,&b) && b==blocks[j-1]);
        }
        assert(svfs_alloc_block(&dev,&work,&b)==1);
                {
            uint16_t ids[1280], id;
            unsigned total=0,k;
            int rc;
            work=s;
            assert(svfs_free_inode(&dev,&work,1)==-1);
            while((rc=svfs_alloc_inode(&dev,&work,0644,&id))==0) {
                assert(id>1 && total<1280);
                for(k=0;k<total;++k) assert(ids[k]!=id);
                ids[total++]=id;
                assert(!svfs_read_inode(&dev,&work,id,&i) && i.mode==0100644);
            }
            assert(rc==1 && total==733);
            for(k=0;k<total;++k) assert(!svfs_free_inode(&dev,&work,ids[k]));
            assert(svfs_free_inode(&dev,&work,ids[0])==-1);
            assert(!svfs_alloc_inode(&dev,&work,0600,&id));
            printf("SVFS inode allocation: %u unique inodes exhausted and released\n",total);
        }
        fclose(image); image=original; dev.ro=true;
        puts("SVFS allocation: 401 blocks exhausted, released, reallocated in reverse order");
    }
    assert(svfs_read_inode(&dev,&s,0,&i));
    assert(svfs_read_inode(&dev,&s,1281,&i));
    assert(vblk_read_bytes(&dev,512,512,raw));
    assert(svfs_decode_super(raw,1000,&s));
    raw[4]=101; assert(svfs_decode_super(raw,2494464,&s));
    memset(raw,0,sizeof raw); assert(svfs_decode_super(raw,2494464,&s));
    fclose(image); puts("SVFS decoder tests passed"); return 0;
}









