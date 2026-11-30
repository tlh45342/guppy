#include <assert.h>
#include <stdio.h>
#include "../../src/vfs_ntfs.c"
static unsigned char disk[8192];
bool vblk_read_bytes(vblk_t *d,uint64_t o,uint32_t n,void *p) {
    (void)d; if(o>sizeof disk || n>sizeof disk-o) return false;
    memcpy(p,disk+o,n); return true;
}
uint64_t vblk_size_bytes(vblk_t *d) {(void)d;return sizeof disk;}
static void put16(unsigned char *p,unsigned v){p[0]=v;p[1]=v>>8;}
static void put32(unsigned char *p,unsigned v){put16(p,v);put16(p+2,v>>16);}
static bool count_entry(uint64_t ref,const unsigned char *key,void *arg) {
    assert(ref==42 && key[64]==1 && key[66]=='X');
    ++*(unsigned *)arg;return true;
}
static void allocation_test(void) {
    unsigned char r[512]={0}, *a=r+48, *b=a+80, *c=b+80;
    vblk_t d={0};
    put16(r+20,48);put32(r+24,252);
    put32(a,0x90);put32(a+4,80);a[9]=4;put16(a+10,24);
    memcpy(a+24,"$\0I\0" "3\0" "0\0",8);
    put32(a+16,48);put16(a+20,32);
    put32(a+32,0x30);put32(a+40,512);
    put32(a+48,16);put32(a+52,32);put32(a+56,32);a[60]=1;
    put16(a+72,16);put16(a+76,2);
    put32(b,0xa0);put32(b+4,80);b[8]=1;b[9]=4;put16(b+10,64);
    memcpy(b+64,a+24,8);put16(b+32,72);
    put32(b+48,512);put32(b+56,512);
    b[72]=0x11;b[73]=1;b[74]=8;
    put32(c,0xb0);put32(c+4,40);c[9]=4;put16(c+10,24);
    memcpy(c+24,a+24,8);put32(c+16,1);put16(c+20,32);c[32]=1;
    put32(c+40,0xffffffff);
    unsigned char *p=disk+4096;memset(p,0,512);
    memcpy(p,"INDX",4);put16(p+4,40);put16(p+6,2);
    put16(p+40,0x1234);put16(p+510,0x1234);
    put32(p+24,24);put32(p+28,40);put32(p+32,488);
    put16(p+56,16);put16(p+60,2);
    assert(attributes_valid(r,sizeof r,16));
    assert(allocation_valid(&d,r,512,512,16));
    p[510]=0;assert(!allocation_valid(&d,r,512,512,16));
    c[32]=0;assert(allocation_valid(&d,r,512,512,16));
    c[32]=1;put16(p+510,0x1234);p[16]=1;
    assert(!allocation_valid(&d,r,512,512,16));
    p[16]=0;
    /* Expand root terminal entry to carry a child VCN, moving attributes. */
    memmove(a+88,a+80,124);b=a+88;c=b+80;
    put32(r+24,260);put32(a+4,88);put32(a+16,56);
    put32(a+52,40);put32(a+56,40);put16(a+72,24);put16(a+76,3);
    memset(a+80,0,8);
    /* One filename entry followed by terminal entry in child. */
    memset(p+48,0,160);put32(p+28,128);
    put32(p+48,42);put16(p+56,88);put16(p+58,68);
    p[128]=1;p[130]='X';
    put16(p+144,16);put16(p+148,2);
    unsigned count=0;
    assert(attributes_valid(r,sizeof r,16));
    assert(walk_directory(&d,r,512,512,16,count_entry,&count)&&count==1);
    uint64_t ref=0;
    assert(lookup_name(&d,r,512,512,16,"X",&ref)&&ref==42);
    assert(!lookup_name(&d,r,512,512,16,"missing",&ref));
    c[32]=0;assert(!walk_directory(&d,r,512,512,16,count_entry,&count));
    c[32]=1;
    /* Child terminal entry points back to itself. */
    put32(p+28,136);put16(p+144,24);put16(p+148,3);
    assert(!walk_directory(&d,r,512,512,16,count_entry,&count));
}
static void metadata_test(void) {
    unsigned char r[512]={0}, *a=r+48,*b=a+72;
    ntfs_metadata_t m;
    put16(r+20,48);put16(r+16,7);put16(r+18,2);put16(r+22,1);
    put32(r+24,156);
    put32(a,0x10);put32(a+4,72);put32(a+16,48);put16(a+20,24);
    uint64_t ticks=UINT64_C(116444736000000000)+UINT64_C(420000000);
    for(unsigned i=0;i<8;i++)a[24+i]=(unsigned char)(ticks>>(8*i));
    put32(a+56,32);
    put32(b,0x80);put32(b+4,32);put32(b+16,3);put16(b+20,24);
    put32(b+32,0xffffffff);
    assert(attributes_valid(r,sizeof r,16));
    assert(ntfs_extract_metadata(r,42,&m));
    assert(m.record_number==42&&m.sequence==7&&m.links==2&&m.size==3);
    assert(m.birthtime==42&&m.attributes==32&&m.resident&&!m.directory);
    memcpy(b+24,"abc",3);
    ntfs_volume_t v={0};char out[8]={0};
    assert(ntfs_read_file(&v,r,1,out,8)==2&&!memcmp(out,"bc",2));
    assert(ntfs_read_file(&v,r,3,out,8)==0);
    put16(b+12,0x4000);assert(ntfs_read_file(&v,r,0,out,1)==-1);
    put16(b+12,0);
    put16(r+22,3);assert(ntfs_extract_metadata(r,42,&m)&&m.directory);
    put16(r+22,0);assert(!ntfs_extract_metadata(r,42,&m));
    assert(ntfs_filetime(0)==0);
}
static void vfs_test(void) {
    superblock_t sb={0};ntfs_metadata_t m={0};m.record_number=42;m.size=3;m.links=1;
    sb.block_size=512;inode_t *i=ntfs_make_inode(&sb,&m);assert(i);
    struct g_stat st;assert(!ntfs_getattr(i,&st)&&st.st_size==3&&st.st_ino==42);
    file_t *f=NULL;
    assert(ntfs_open(i,&f,VFS_O_RDWR,0)==-EROFS&&!f);
    assert(ntfs_open(i,&f,VFS_O_TRUNC,0)==-EROFS&&!f);
    assert(!ntfs_open(i,&f,VFS_O_RDONLY,0)&&f&&f->f_op->read);
    assert(!f->f_op->write);ntfs_release(f);free(i);
    m.directory=true;i=ntfs_make_inode(&sb,&m);assert(i&&i->i_fop->getdents64);
    assert(!ntfs_open(i,&f,VFS_O_DIRECTORY,0));ntfs_release(f);free(i);
}
static void fixture_record(unsigned char *r,unsigned flags,unsigned seq) {
    memcpy(r,"FILE",4);put16(r+4,40);put16(r+6,2);put16(r+16,seq);
    put16(r+18,1);put16(r+20,48);put16(r+22,flags);
    put16(r+40,0x1234);put16(r+510,0x1234);
}
static void mount_test(void) {
    memset(disk,0,sizeof disk);memcpy(disk+3,"NTFS    ",8);
    put16(disk+11,512);disk[13]=1;put32(disk+40,16);
    put32(disk+48,1);put32(disk+56,15);disk[64]=1;put16(disk+510,0xaa55);
    unsigned char *r=disk+512,*a=r+48;
    fixture_record(r,1,1);put32(r+24,124);
    put32(a,0x80);put32(a+4,72);a[8]=1;put32(a+24,7);
    put16(a+32,64);put32(a+40,4096);put32(a+48,4096);put32(a+56,4096);
    a[64]=0x11;a[65]=8;a[66]=1;put32(a+72,0xffffffff);
    r=disk+6*512;a=r+48;fixture_record(r,3,1);
    put32(a,0x10);put32(a+4,72);put32(a+16,48);put16(a+20,24);
    a+=72;put32(a,0x90);put32(a+4,168);a[9]=4;put16(a+10,24);
    memcpy(a+24,"$\0I\0" "3\0" "0\0",8);put32(a+16,136);put16(a+20,32);
    unsigned char *h=a+48;put32(a+32,0x30);put32(a+40,512);
    put32(h,16);put32(h+4,120);put32(h+8,120);
    unsigned char *e=h+16;put32(e,6);put16(e+6,7);put16(e+8,88);put16(e+10,68);
    e[80]=1;e[81]=1;e[82]='X';put16(e+96,16);put16(e+100,2);
    put32(a+168,0xffffffff);put32(r+24,292);
    r=disk+7*512;a=r+48;fixture_record(r,1,7);
    put32(a,0x10);put32(a+4,72);put32(a+16,48);put16(a+20,24);
    a+=72;put32(a,0x80);put32(a+4,32);put32(a+16,3);put16(a+20,24);
    memcpy(a+24,"abc",3);put32(a+32,0xffffffff);put32(r+24,156);
    vblk_t dev={0};superblock_t *sb=NULL;unsigned char before[sizeof disk];
    memcpy(before,disk,sizeof disk);
    assert(!ntfs_mount(&dev,"ro",&sb)&&sb&&(sb->s_flags&VFS_SB_RDONLY));
    inode_t *i=NULL;assert(!ntfs_lookup(sb->root,"X",&i)&&i->i_size==3);
    file_t *f=NULL;char out[128];assert(!ntfs_open(i,&f,0,0));
    assert(ntfs_read(f,out,sizeof out,&f->f_pos)==3&&!memcmp(out,"abc",3));
    assert(ntfs_read(f,out,sizeof out,&f->f_pos)==0);ntfs_release(f);free(i);
    assert(!ntfs_open(sb->root,&f,VFS_O_DIRECTORY,0));
    assert(ntfs_getdents(f,out,sizeof out)>0&&!strcmp(((vfs_dirent64_t*)out)->d_name,"X"));
    assert(ntfs_getdents(f,out,sizeof out)==0);ntfs_release(f);
    ntfs_umount(sb);assert(!memcmp(before,disk,sizeof disk));
    put16(r+16,8);assert(!ntfs_mount(&dev,"ro",&sb));
    assert(ntfs_lookup(sb->root,"X",&i)<0);ntfs_umount(sb);
}
static void upcase_test(void) {
    uint16_t u[255];size_t n;
    assert(utf8_units("\xc3\xa9",u,&n)&&n==1&&u[0]==0xe9);
    assert(utf8_units("\xf0\x9f\x98\x80",u,&n)&&n==2&&u[0]==0xd83d&&u[1]==0xde00);
    assert(!utf8_units("\xc0\xaf",u,&n));
    assert(!utf8_units("\xed\xa0\x80",u,&n));
    assert(!utf8_units("\xf0\x9f",u,&n));
    unsigned char *table=malloc(131072);assert(table);
    for(unsigned i=0;i<65536;i++)put16(table+2*i,i);
    put16(table+2*0xe9,0xc9);
    unsigned char key[68]={0};key[64]=1;key[65]=1;put16(key+66,0xe9);
    lookup_name_t q={0};q.name="\xc3\x89";q.upcase=table;
    assert(utf8_units(q.name,q.units,&q.len));
    assert(lookup_entry(42,key,&q)&&q.found&&q.ref==42);
    assert(lookup_entry(43,key,&q)&&q.ambiguous);
    put16(key+66,0xc9);assert(lookup_entry(44,key,&q)&&q.exact&&!q.ambiguous&&q.ref==44);
    free(table);
}
static void security_test(void) {
    unsigned char p[48]={0};p[0]=1;put16(p+2,0x8004);put32(p+4,20);put32(p+16,32);
    p[20]=1;p[21]=1;p[27]=5;put32(p+28,18);
    p[32]=2;put16(p+34,8);
    assert(security_valid(p,sizeof p));
    p[21]=16;assert(!security_valid(p,sizeof p));p[21]=1;
    put16(p+34,20);assert(!security_valid(p,sizeof p));put16(p+34,8);
    put32(p+16,47);assert(!security_valid(p,sizeof p));
    put32(p+16,0);assert(security_valid(p,sizeof p));
}
int main(void) {
    security_test();
    upcase_test();
    mount_test();
    vfs_test();
    metadata_test();
    allocation_test();
    unsigned char key[80]={0};char name[16];
    key[64]=3;put16(key+66,0x00e9);put16(key+68,0xd83d);put16(key+70,0xde00);
    assert(decode_name(key,name,sizeof name)&&!strcmp(name,"\xc3\xa9\xf0\x9f\x98\x80"));
    assert(!decode_name(key,name,6));
    put16(key+70,65);assert(!decode_name(key,name,sizeof name));
    key[64]=1;put16(key+66,47);assert(!decode_name(key,name,sizeof name));
    unsigned char a[80]={0}, out[1024], r[1024]={0}, h[32]={0};
    vblk_t d={0};
    unsigned char runs[]={0x11,1,4,0x01,1,0x11,1,0xfe,0};
    assert(runs_valid(runs,sizeof runs,16,3));
    assert(!runs_valid(runs,sizeof runs-1,16,3));
    assert(!runs_valid(runs,sizeof runs,3,3));
    put32(a+16,3);put16(a+20,24);memcpy(a+24,"abc",3);
    assert(stream_read(&d,a,512,16,1,2,out)&&!memcmp(out,"bc",2));
    assert(!stream_read(&d,a,512,16,2,2,out));
    memset(a,0,sizeof a);a[8]=1;put32(a+4,sizeof a);put32(a+24,2);
    put16(a+32,64);put32(a+48,1536);put32(a+56,1280);
    memcpy(a+64,runs,sizeof runs);memset(disk+2048,0x41,512);
    memset(disk+1024,0x42,512);
    assert(stream_read(&d,a,512,16,256,1024,out));
    for(unsigned i=0;i<1024;i++)assert(out[i]==(i<256?0x41:i<768?0:0x42));
    assert(stream_read(&d,a,512,16,1280,256,out));
    for(unsigned i=0;i<256;i++)assert(!out[i]);
    memcpy(r,"INDX",4);put16(r+4,40);put16(r+6,3);
    put16(r+40,0x1234);put16(r+42,0xabcd);put16(r+44,0xef01);
    put16(r+510,0x1234);put16(r+1022,0x1234);
    assert(fix_magic(r,1024,512,"INDX"));
    assert(le16(r+510)==0xabcd&&le16(r+1022)==0xef01);
    assert(!fix_magic(r,1024,512,"INDX"));
    put32(h,16);put32(h+4,32);put32(h+8,32);
    put16(h+24,16);put16(h+28,2);
    assert(index_entries_valid(h,sizeof h));
    put16(h+24,8);assert(!index_entries_valid(h,sizeof h));
    puts("NTFS reader unit tests PASS");return 0;
}