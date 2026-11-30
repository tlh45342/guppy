#include "svfs.h"
#include <string.h>

static int reserve(vblk_t *dev,svfs_super_t *s,uint16_t *b)
{
    svfs_super_t next=*s;
    int rc=svfs_alloc_block(dev,&next,b);
    if(rc) return rc;
    if(svfs_write_super(dev,&next)) return -1;
    *s=next;
    return vblk_flush(dev)?0:-1;
}
static int valid(const svfs_super_t *s,uint16_t b)
{ return b>=s->inode_blocks+2u&&b<s->blocks; }
static int store(vblk_t *d,uint16_t b,const uint8_t *raw)
{ return vblk_write_bytes(d,(uint64_t)b*512,512,raw)&&vblk_flush(d)?0:-1; }
static void put(uint8_t *p,uint16_t b)
{ p[0]=(uint8_t)b; p[1]=(uint8_t)(b>>8); }
static int save(vblk_t *d,svfs_super_t *s,uint16_t ino,svfs_inode_t *n)
{ return svfs_write_inode(d,s,ino,n)||!vblk_flush(d)?-1:0; }

/* Exclusive access to a consistent filesystem required. On I/O failure,
 * stop writing and check metadata. File size is managed by the caller. */
static int ensure_block(vblk_t *dev,svfs_super_t *s,uint16_t ino,
                      uint32_t logical,uint16_t *physical,int directory)
{
    svfs_inode_t n;
    uint16_t b,ind;
    uint8_t raw[512]={0},zero[512]={0};
    unsigned slot,index;
    int rc;
    if(!dev||dev->ro||!s||!physical||logical>=2048) return -1;
    if(svfs_read_super(dev,s)||svfs_read_inode(dev,s,ino,&n)) return -1;
    if(!(n.mode&SVFS_IALLOC)||(n.mode&SVFS_IFMT)!=(directory?SVFS_IFDIR:0)||
       n.size>((n.mode&SVFS_ILARG)?1048576u:4096u)) return -1;
    if(!(n.mode&SVFS_ILARG)&&logical<8) {
        b=n.addr[logical];
        if(!b) {
            if((rc=reserve(dev,s,&b))) return rc;
            if(store(dev,b,zero)) return -1;
            n.addr[logical]=b;
            if(save(dev,s,ino,&n)) return -1;
        } else if(!valid(s,b)) return -1;
        *physical=b; return 0;
    }
    slot=logical/256; index=logical%256;
    /* Preflight all required allocations before changing anything on ENOSPC. */
    {
        uint32_t free_count,need=0;
        if(!(n.mode&SVFS_ILARG)) {
            for(unsigned j=0;j<8;++j)
                if(n.addr[j]&&!valid(s,n.addr[j])) return -1;
            need=2+(slot!=0);
        } else if(!n.addr[slot]) need=2;
        else {
            ind=n.addr[slot];
            if(!valid(s,ind)||!vblk_read_bytes(dev,(uint64_t)ind*512,512,raw)) return -1;
            b=raw[index*2]|((uint16_t)raw[index*2+1]<<8);
            if(b) { if(!valid(s,b)) return -1; *physical=b; return 0; }
            need=1;
        }
        if(svfs_count_free(dev,s,&free_count)) return -1;
        if(free_count<need) return 1;
    }
    if(!(n.mode&SVFS_ILARG)) {
        memset(raw,0,512);
        for(unsigned j=0;j<8;++j) put(raw+2*j,n.addr[j]);
        if((rc=reserve(dev,s,&ind))) return rc;
        if(store(dev,ind,raw)) return -1;
        memset(n.addr,0,sizeof n.addr); n.addr[0]=ind; n.mode|=SVFS_ILARG;
        if(save(dev,s,ino,&n)) return -1;
    }
    ind=n.addr[slot];
    if(!ind) {
        if((rc=reserve(dev,s,&ind))) return rc;
        if(store(dev,ind,zero)) return -1;
        n.addr[slot]=ind;
        if(save(dev,s,ino,&n)) return -1;
    }
    if(!vblk_read_bytes(dev,(uint64_t)ind*512,512,raw)) return -1;
    if((rc=reserve(dev,s,&b))) return rc;
    if(store(dev,b,zero)) return -1;
    put(raw+2*index,b);
    if(store(dev,ind,raw)) return -1;
    *physical=b; return 0;
}
int svfs_ensure_block(vblk_t *dev,svfs_super_t *s,uint16_t ino,
                      uint32_t logical,uint16_t *physical)
{ return ensure_block(dev,s,ino,logical,physical,0); }

/* Release only after the referencing metadata has been persisted. */
static int release(vblk_t *d,svfs_super_t *s,uint16_t b)
{
    if(svfs_free_block(d,s,b)||!vblk_flush(d)||svfs_write_super(d,s)||!vblk_flush(d)) return -1;
    return 0;
}
static int load_node(vblk_t *d,svfs_super_t *s,uint16_t ino,svfs_inode_t *n,int directory)
{
    return !d||d->ro||!s||svfs_read_super(d,s)||svfs_read_inode(d,s,ino,n)||
        !(n->mode&SVFS_IALLOC)||(n->mode&SVFS_IFMT)!=(directory?SVFS_IFDIR:0)||
        n->size>((n->mode&SVFS_ILARG)?1048576u:4096u);
}
static int truncate_node(vblk_t *d,svfs_super_t *s,uint16_t ino,uint32_t size,int directory)
{
    svfs_inode_t n;
    uint8_t raw[512];
    uint16_t b;
    unsigned keep=(size+511u)/512u;
    if(size>1048576u||load_node(d,s,ino,&n,directory)) return -1;
    if(size>4096&&!(n.mode&SVFS_ILARG)) {
        /* Promote using the existing mapper; the last block is allocated. */
        int rc=svfs_ensure_block(d,s,ino,(size-1)/512,&b);
        if(rc) return rc;
        if(svfs_read_inode(d,s,ino,&n)) return -1;
    }
    if(size<n.size&&size%512) {
        if(svfs_map_block(d,s,&n,size/512,&b)) return -1;
        if(b) {
            if(!vblk_read_bytes(d,(uint64_t)b*512,512,raw)) return -1;
            memset(raw+size%512,0,512-size%512);
            if(store(d,b,raw)) return -1;
        }
    }
    if(size<n.size||!size) {
        n.size=size;
        if(save(d,s,ino,&n)) return -1;
        for(unsigned j=0;j<8;++j) {
            b=n.addr[j]; if(!b) continue;
            if(!valid(s,b)) return -1;
            if(!(n.mode&SVFS_ILARG)) {
                if(j<keep) continue;
                n.addr[j]=0;
                if(save(d,s,ino,&n)||release(d,s,b)) return -1;
            } else {
                unsigned live=0;
                if(!vblk_read_bytes(d,(uint64_t)b*512,512,raw)) return -1;
                for(unsigned k=0;k<256;++k) {
                    uint16_t data=raw[2*k]|((uint16_t)raw[2*k+1]<<8);
                    if(!data) continue;
                    if(!valid(s,data)) return -1;
                    if(j*256+k<keep) { ++live; continue; }
                    put(raw+2*k,0);
                    if(store(d,b,raw)||release(d,s,data)) return -1;
                }
                if(!live) {
                    n.addr[j]=0;
                    if(save(d,s,ino,&n)||release(d,s,b)) return -1;
                }
            }
        }
        if(!size) n.mode&=~SVFS_ILARG;
    }
    n.size=size;
    return save(d,s,ino,&n);
}
int svfs_truncate(vblk_t *d,svfs_super_t *s,uint16_t ino,uint32_t size)
{ return truncate_node(d,s,ino,size,0); }
int svfs_write(vblk_t *d,svfs_super_t *s,uint16_t ino,uint32_t offset,
               const void *src,size_t len,size_t *done)
{
    svfs_inode_t n;
    const uint8_t *p=src;
    uint8_t raw[512];
    if(!done) return -1;
    *done=0;
    if((len&&!src)||offset>1048576u||len>1048576u-offset||load_node(d,s,ino,&n,0)) return -1;
    while(*done<len) {
        uint32_t pos=offset+(uint32_t)*done;
        unsigned start=pos%512;
        size_t chunk=512-start;
        uint16_t b;
        int rc;
        if(chunk>len-*done) chunk=len-*done;
        rc=svfs_ensure_block(d,s,ino,pos/512,&b);
        if(rc) return rc;
        if(!vblk_read_bytes(d,(uint64_t)b*512,512,raw)) return -1;
        memcpy(raw+start,p+*done,chunk);
        if(store(d,b,raw)||svfs_read_inode(d,s,ino,&n)) return -1;
        if(pos+chunk>n.size) {
            n.size=(uint32_t)(pos+chunk);
            if(save(d,s,ino,&n)) return -1;
        }
        *done+=chunk;
    }
    return 0;
}

/* Directory primitives do not change target inode link counts. */
static int dir_load(vblk_t *d,svfs_super_t *s,uint16_t ino,svfs_inode_t *n)
{
    return !d||d->ro||!s||svfs_read_super(d,s)||svfs_read_inode(d,s,ino,n)||
        !(n->mode&SVFS_IALLOC)||(n->mode&SVFS_IFMT)!=SVFS_IFDIR||
        n->size%16||n->size>((n->mode&SVFS_ILARG)?1048576u:4096u);
}
static int dir_name(const char *name)
{
    return name&&*name&&strlen(name)<=14&&!strchr(name,'/')&&
        strcmp(name,".")&&strcmp(name,"..");
}
/* Scan all records before writing; reject malformed entries and duplicates. */
static int dir_scan(vblk_t *d,svfs_super_t *s,svfs_inode_t *n,const char *name,
                    uint32_t *hole,uint32_t *match,uint16_t *target)
{
    uint8_t raw[512]; uint16_t b;
    *hole=*match=n->size;
    for(uint32_t pos=0;pos<n->size;pos+=16) {
        if(!(pos%512)) {
            if(svfs_map_block(d,s,n,pos/512,&b)||!b||
               !vblk_read_bytes(d,(uint64_t)b*512,512,raw)) return -1;
        }
        uint8_t *e=raw+pos%512;
        uint16_t id=e[0]|((uint16_t)e[1]<<8);
        if(!id) { if(*hole==n->size) *hole=pos; continue; }
        if(id>(uint32_t)s->inode_blocks*16||!e[2]||memchr(e+2,'/',14)) return -1;
        char key[15]; memcpy(key,e+2,14); key[14]=0;
        if(!strcmp(key,name)) {
            if(*match!=n->size) return -1;
            *match=pos; *target=id;
        }
    }
    return 0;
}
int svfs_dir_insert(vblk_t *d,svfs_super_t *s,uint16_t dir,const char *name,uint16_t target)
{
    svfs_inode_t n,t; uint32_t hole,match; uint16_t found,b;
    uint8_t raw[16]; int rc;
    if(!dir_name(name)||dir_load(d,s,dir,&n)||svfs_read_inode(d,s,target,&t)||
       !(t.mode&SVFS_IALLOC)||svfs_encode_dirent(target,name,raw)||
       dir_scan(d,s,&n,name,&hole,&match,&found)) return -1;
    if(match!=n.size) return 1;
    if(hole>=1048576u) return -1;
    rc=ensure_block(d,s,dir,hole/512,&b,1);
    if(rc) return rc==1?2:-1;
    if(!vblk_write_bytes(d,(uint64_t)b*512+hole%512,16,raw)||!vblk_flush(d)) return -1;
    if(hole==n.size) {
        if(svfs_read_inode(d,s,dir,&n)) return -1;
        n.size+=16;
        if(save(d,s,dir,&n)) return -1;
    }
    return 0;
}
int svfs_dir_remove(vblk_t *d,svfs_super_t *s,uint16_t dir,const char *name,uint16_t *target)
{
    svfs_inode_t n; uint32_t hole,match; uint16_t found,b;
    uint8_t raw[16]={0};
    if(!target||!dir_name(name)||dir_load(d,s,dir,&n)||
       dir_scan(d,s,&n,name,&hole,&match,&found)) return -1;
    if(match==n.size) return 1;
    if(svfs_map_block(d,s,&n,match/512,&b)||!b||
       !vblk_write_bytes(d,(uint64_t)b*512+match%512,16,raw)||!vblk_flush(d)) return -1;
    *target=found; return 0;
}

/* Create a new regular file. Caller supplies V5-width ownership and time.
 * Preflight expected failures; after an I/O error stop and check the disk. */
int svfs_create(vblk_t *d,svfs_super_t *s,uint16_t dir,const char *name,
                uint16_t mode,uint8_t uid,uint8_t gid,uint32_t now,uint16_t *out)
{
    svfs_inode_t parent,n;
    uint32_t hole,match,free_count,need=0;
    uint16_t found,id;
    int rc;
    if(!out||(mode&~07777u)||!dir_name(name)||dir_load(d,s,dir,&parent)||
       dir_scan(d,s,&parent,name,&hole,&match,&found)) return -1;
    if(match!=parent.size) return 1;
    if(hole>=1048576u) return 2;
    if(hole==parent.size && !(hole%512)) {
        unsigned logical=hole/512;
        if(!(parent.mode&SVFS_ILARG)) need=logical<8?1:2+(logical/256!=0);
        else need=parent.addr[logical/256]?1:2;
    }
    if(svfs_count_free(d,s,&free_count)) return -1;
    if(free_count<need) return 2;
    rc=svfs_alloc_inode(d,s,mode,&id);
    if(rc) return rc==1?2:-1;
    if(!vblk_flush(d)||svfs_write_super(d,s)||!vblk_flush(d)) return -1;
    if(svfs_read_inode(d,s,id,&n)) return -1;
    n.uid=uid; n.gid=gid; n.nlink=1; n.atime=n.mtime=now;
    if(save(d,s,id,&n)) return -1;
    rc=svfs_dir_insert(d,s,dir,name,id);
    if(rc) return -1; /* unexpected failure: do not free a possibly linked inode */
    *out=id; return 0;
}

int svfs_mkdir(vblk_t *d,svfs_super_t *s,uint16_t dir,const char *name,
               uint16_t mode,uint8_t uid,uint8_t gid,uint32_t now,uint16_t *out)
{
    svfs_inode_t parent,n;
    uint32_t hole,match,available,need=1;
    uint16_t found,id,b;
    uint8_t raw[512]={0};
    int rc;
    if(!out||(mode&~07777u)||!dir_name(name)||dir_load(d,s,dir,&parent)||
       dir_scan(d,s,&parent,name,&hole,&match,&found)) return -1;
    if(match!=parent.size) return 1;
    if(parent.nlink==255||hole>=1048576u) return 2;
    if(hole==parent.size&&!(hole%512)) {
        unsigned logical=hole/512;
        if(!(parent.mode&SVFS_ILARG)) need+=logical<8?1:2+(logical/256!=0);
        else need+=parent.addr[logical/256]?1:2;
    }
    if(svfs_count_free(d,s,&available)) return -1;
    if(available<need) return 2;
    rc=svfs_alloc_inode(d,s,mode,&id);
    if(rc) return rc==1?2:-1;
    if(!vblk_flush(d)||svfs_write_super(d,s)||!vblk_flush(d)) return -1;
    if(svfs_read_inode(d,s,id,&n)) return -1;
    n.mode|=SVFS_IFDIR; n.uid=uid; n.gid=gid; n.atime=n.mtime=now;
    if(save(d,s,id,&n)||reserve(d,s,&b)) return -1;
    if(svfs_encode_dirent(id,".",raw)||svfs_encode_dirent(dir,"..",raw+16)||store(d,b,raw)) return -1;
    n.addr[0]=b; n.size=32; n.nlink=2;
    if(save(d,s,id,&n)||svfs_dir_insert(d,s,dir,name,id)) return -1;
    if(svfs_read_inode(d,s,dir,&parent)) return -1;
    ++parent.nlink; parent.mtime=now;
    if(save(d,s,dir,&parent)) return -1;
    *out=id; return 0;
}

int svfs_rmdir(vblk_t *d,svfs_super_t *s,uint16_t dir,const char *name,uint32_t now)
{
    svfs_inode_t parent,n;
    uint32_t hole,match,cursor=0;
    uint16_t id,removed;
    svfs_dirent_t e;
    unsigned dots=0,parents=0;
    int rc;
    if(!dir_name(name)||dir_load(d,s,dir,&parent)||
       dir_scan(d,s,&parent,name,&hole,&match,&id)) return -1;
    if(match==parent.size) return 1;
    if(id==1||id==dir||dir_load(d,s,id,&n)||parent.nlink<3) return -1;
    while((rc=svfs_readdir(d,s,&n,&cursor,&e))==1) {
        if(!strcmp(e.name,".")&&e.ino==id) ++dots;
        else if(!strcmp(e.name,"..")&&e.ino==dir) ++parents;
        else return 2;
    }
    if(rc<0||dots!=1||parents!=1||n.nlink!=2) return -1;
    if(svfs_dir_remove(d,s,dir,name,&removed)||removed!=id) return -1;
    if(svfs_read_inode(d,s,dir,&parent)) return -1;
    --parent.nlink; parent.mtime=now;
    if(save(d,s,dir,&parent)||truncate_node(d,s,id,0,1)) return -1;
    if(svfs_read_inode(d,s,id,&n)) return -1;
    n.nlink=0;
    if(save(d,s,id,&n)||svfs_free_inode(d,s,id)||!vblk_flush(d)||
       svfs_write_super(d,s)||!vblk_flush(d)) return -1;
    return 0;
}
