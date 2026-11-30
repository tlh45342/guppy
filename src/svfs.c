#include "svfs.h"
#include <stddef.h>
#include <string.h>

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t pdp32(const uint8_t *p)
{
    return ((uint32_t)le16(p) << 16) | le16(p+2);
}
int svfs_decode_super(const uint8_t *p, uint64_t capacity, svfs_super_t *s)
{
    unsigned i;
    svfs_super_t t;
    if (!p || !s) return -1;
    t.inode_blocks = le16(p);
    t.blocks = le16(p+2);
    t.free_count = le16(p+4);
    t.inode_cache_count = le16(p+206);
    if (!t.inode_blocks || (uint32_t)t.inode_blocks*16 > 65535 ||
        (uint32_t)t.inode_blocks+2 >= t.blocks ||
        (uint64_t)t.blocks*512 > capacity ||
        t.free_count > 100 || t.inode_cache_count > 100) return -1;
    for (i=0; i<100; ++i) {
        t.free_blocks[i] = le16(p+6+2*i);
        t.inode_cache[i] = le16(p+208+2*i);
    }
    *s = t;
    return 0;
}
int svfs_decode_inode(const uint8_t *p, svfs_inode_t *out)
{
    unsigned i;
    if (!p || !out) return -1;
    out->mode = le16(p);
    out->nlink = p[2]; out->uid = p[3]; out->gid = p[4];
    out->size = ((uint32_t)p[5]<<16) | le16(p+6);
    for (i=0; i<8; ++i) out->addr[i] = le16(p+8+2*i);
    out->atime = pdp32(p+24); out->mtime = pdp32(p+28);
    return 0;
}
int svfs_read_super(vblk_t *dev, svfs_super_t *out)
{
    uint8_t raw[512];
    if (!dev || !vblk_read_bytes(dev,512,512,raw)) return -1;
    return svfs_decode_super(raw,vblk_size_bytes(dev),out);
}
int svfs_read_inode(vblk_t *dev, const svfs_super_t *s, uint32_t ino, svfs_inode_t *out)
{
    uint8_t raw[32];
    uint64_t off;
    if (!dev || !s || !ino || ino > (uint32_t)s->inode_blocks*16) return -1;
    off = 1024+(uint64_t)(ino-1)*32;
    if (!vblk_read_bytes(dev,off,32,raw)) return -1;
    return svfs_decode_inode(raw,out);
}

static int svfs_valid_block(const svfs_super_t *s, uint16_t b)
{
    return b == 0 || (b >= (uint32_t)s->inode_blocks+2 && b < s->blocks);
}

int svfs_map_block(vblk_t *dev, const svfs_super_t *s,
                   const svfs_inode_t *ino, uint32_t logical, uint16_t *physical)
{
    uint8_t raw[512];
    uint16_t b;
    uint32_t slot;
    if (!dev || !s || !ino || !physical || !(ino->mode & SVFS_IALLOC))
        return -1;
    if ((ino->mode & SVFS_IFMT) != 0 && (ino->mode & SVFS_IFMT) != SVFS_IFDIR)
        return -1;
    if (logical >= (ino->size+511u)/512u) return -1;
    if (!(ino->mode & SVFS_ILARG)) {
        if (logical >= 8) return -1;
        b = ino->addr[logical];
    } else {
        slot = logical / 256;
        /* V5 uses all eight slots for single indirect blocks. */
        if (slot >= 8) return -1;
        b = ino->addr[slot];
        if (!svfs_valid_block(s,b)) return -1;
        if (b) {
            if (!vblk_read_bytes(dev,(uint64_t)b*512,512,raw)) return -1;
            b = le16(raw+2*(logical%256));
        }
    }
    if (!svfs_valid_block(s,b)) return -1;
    *physical = b;
    return 0;
}



int svfs_read(vblk_t *dev, const svfs_super_t *s, const svfs_inode_t *ino,
              uint32_t offset, void *dst, size_t len, size_t *done)
{
    uint8_t *p = dst;
    uint16_t b;
    size_t chunk;
    uint32_t within;
    if (!done) return -1;
    *done = 0;
    if (!dev || !s || !ino || (!dst && len) ||
        !(ino->mode & SVFS_IALLOC) ||
        ((ino->mode & SVFS_IFMT) != 0 && (ino->mode & SVFS_IFMT) != SVFS_IFDIR))
        return -1;
    if (ino->size > ((ino->mode & SVFS_ILARG) ? 1048576u : 4096u))
        return -1;
    if (offset >= ino->size) return 0;
    if (len > ino->size-offset) len = ino->size-offset;
    while (len) {
        within = offset % 512u;
        chunk = 512u-within;
        if (chunk > len) chunk = len;
        if (svfs_map_block(dev,s,ino,offset/512u,&b)) return -1;
        if (!b) memset(p,0,chunk);
        else if (!vblk_read_bytes(dev,(uint64_t)b*512+within,(uint32_t)chunk,p))
            return -1;
        p += chunk;
        offset += (uint32_t)chunk;
        len -= chunk;
        *done += chunk;
    }
    return 0;
}

int svfs_readdir(vblk_t *dev, const svfs_super_t *s, const svfs_inode_t *dir,
                 uint32_t *cursor, svfs_dirent_t *entry)
{
    uint8_t raw[SVFS_DIRENT_SIZE];
    size_t n;
    uint16_t ino;
    if (!dev || !s || !dir || !cursor || !entry ||
        !(dir->mode & SVFS_IALLOC) ||
        (dir->mode & SVFS_IFMT) != SVFS_IFDIR ||
        dir->size % SVFS_DIRENT_SIZE || *cursor % SVFS_DIRENT_SIZE ||
        *cursor > dir->size) return -1;
    while (*cursor < dir->size) {
        if (svfs_read(dev,s,dir,*cursor,raw,sizeof raw,&n) || n != sizeof raw)
            return -1;
        ino = le16(raw);
        if (ino > (uint32_t)s->inode_blocks*16) return -1;
        if (ino && (!raw[2] || memchr(raw+2,'/',14))) return -1;
        *cursor += SVFS_DIRENT_SIZE;
        if (!ino) continue;
        entry->ino = ino;
        memcpy(entry->name,raw+2,14);
        entry->name[14] = 0;
        return 1;
    }
    return 0;
}

int svfs_lookup(vblk_t *dev, const svfs_super_t *s, const svfs_inode_t *dir,
                const char *name, uint16_t *ino)
{
    uint32_t cursor = 0;
    svfs_dirent_t e;
    int rc;
    if (!name || !ino || !*name || strlen(name)>SVFS_NAME_MAX ||
        strchr(name,'/')) return -1;
    while ((rc=svfs_readdir(dev,s,dir,&cursor,&e))==1) {
        if (!strcmp(name,e.name)) {
            *ino=e.ino;
            return 0;
        }
    }
    return rc<0 ? -1 : 1;
}

int svfs_resolve(vblk_t *dev, const svfs_super_t *s, const char *path,
                 uint16_t *number, svfs_inode_t *out)
{
    svfs_inode_t node;
    uint16_t ino=SVFS_ROOT_INO;
    char name[SVFS_NAME_MAX+1];
    size_t n;
    int rc;
    if (!dev || !s || !path || *path!='/' || !number || !out) return -1;
    if (svfs_read_inode(dev,s,ino,&node) ||
        !(node.mode&SVFS_IALLOC) || (node.mode&SVFS_IFMT)!=SVFS_IFDIR)
        return -1;
    while (*path) {
        if ((node.mode&SVFS_IFMT)!=SVFS_IFDIR) return -1;
        while (*path=='/') ++path;
        if (!*path) break;
        n=0;
        while (*path && *path!='/') {
            if (n==SVFS_NAME_MAX) return -1;
            name[n++]=*path++;
        }
        name[n]=0;
        rc=svfs_lookup(dev,s,&node,name,&ino);
        if (rc) return rc;
        if (svfs_read_inode(dev,s,ino,&node) || !(node.mode&SVFS_IALLOC))
            return -1;
    }
    *number=ino;
    *out=node;
    return 0;
}

static int scan_free(vblk_t *dev, const svfs_super_t *s, uint32_t *count, uint16_t target, int *found)
{
    uint8_t seen[8192]={0}, raw[512];
    uint16_t stack[100], n, b;
    uint32_t total=0;
    unsigned j;
    if (!dev || !s || !count || s->free_count>100 ||
        (uint32_t)s->inode_blocks+2>=s->blocks ||
        (uint64_t)s->blocks*512>vblk_size_bytes(dev)) return -1;
    *count=0; if(found) *found=0;
    n=s->free_count;
    memcpy(stack,s->free_blocks,sizeof stack);
    while(n) {
        b=stack[--n];
        if(!b) {
            if(n) return -1;
            break;
        }
        if(!svfs_valid_block(s,b) || (seen[b/8]&(1u<<(b%8)))) return -1;
        seen[b/8]|=(uint8_t)(1u<<(b%8));
        ++total; if(found && b==target) *found=1;
        if(!n) {
            if(!vblk_read_bytes(dev,(uint64_t)b*512,512,raw)) return -1;
            n=le16(raw);
            if(n>100) return -1;
            for(j=0;j<n;++j) stack[j]=le16(raw+2+2*j);
        }
    }
    *count=total;
    return 0;
}


int svfs_count_free(vblk_t *dev,const svfs_super_t *s,uint32_t *count)
{
    return scan_free(dev,s,count,0,NULL);
}
static void put16(uint8_t *p,uint16_t v)
{
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8);
}
int svfs_alloc_block(vblk_t *dev,svfs_super_t *s,uint16_t *block)
{
    svfs_super_t next;
    uint8_t raw[512]={0};
    uint32_t count;
    uint16_t b;
    unsigned j;
    if(!dev||!s||!block||dev->ro||svfs_count_free(dev,s,&count)) return -1;
    if(!count) return 1;
    next=*s;
    b=next.free_blocks[--next.free_count];
    if(!next.free_count) {
        if(!vblk_read_bytes(dev,(uint64_t)b*512,512,raw)) return -1;
        next.free_count=le16(raw);
        if(next.free_count>100) return -1;
        for(j=0;j<next.free_count;++j) next.free_blocks[j]=le16(raw+2+2*j);
    }
    /* Do not erase the continuation block until metadata is committed. */
    *s=next; *block=b;
    return 0;
}
int svfs_free_block(vblk_t *dev,svfs_super_t *s,uint16_t block)
{
    svfs_super_t next;
    uint8_t raw[512]={0};
    uint32_t count;
    int found;
    unsigned j;
    if(!dev||!s||dev->ro||!block||!svfs_valid_block(s,block)||
       scan_free(dev,s,&count,block,&found)||found) return -1;
    next=*s;
    if(!next.free_count) {
        next.free_count=1; next.free_blocks[0]=0;
    }
    if(next.free_count==100) {
        put16(raw,next.free_count);
        for(j=0;j<100;++j) put16(raw+2+2*j,next.free_blocks[j]);
        if(!vblk_write_bytes(dev,(uint64_t)block*512,512,raw)) return -1;
        next.free_count=0;
    }
    next.free_blocks[next.free_count++]=block;
    *s=next;
    return 0;
}

int svfs_alloc_inode(vblk_t *dev, svfs_super_t *s, uint16_t mode, uint16_t *ino)
{
    svfs_super_t next;
    svfs_inode_t node;

    uint32_t j, limit;
    uint16_t n;
    if(!dev||!s||!ino||dev->ro||s->inode_cache_count>100||
       !s->inode_blocks||(uint32_t)s->inode_blocks*16>65535||
       (uint32_t)s->inode_blocks+2>=s->blocks||
       (uint64_t)s->blocks*512>vblk_size_bytes(dev)||
       (mode&~07777u)) return -1;
    next=*s; limit=(uint32_t)s->inode_blocks*16;
    for(;;) {
        if(!next.inode_cache_count) {
            for(j=2;j<=limit && next.inode_cache_count<100;++j) {
                if(svfs_read_inode(dev,s,j,&node)) return -1;
                if(!node.mode) next.inode_cache[next.inode_cache_count++]=(uint16_t)j;
            }
            if(!next.inode_cache_count) return 1;
        }
        n=next.inode_cache[--next.inode_cache_count];
        if(n<2||n>limit) continue;
        if(svfs_read_inode(dev,s,n,&node)) return -1;
        if(node.mode) continue;
        memset(&node,0,sizeof node); node.mode=SVFS_IALLOC|mode;
        if(svfs_write_inode(dev,s,n,&node)) return -1;
        *s=next; *ino=n; return 0;
    }
}
int svfs_free_inode(vblk_t *dev, svfs_super_t *s, uint16_t ino)
{
    svfs_inode_t node;

    unsigned j;
    if(!dev||!s||dev->ro||ino<2||s->inode_cache_count>100||
       (uint32_t)s->inode_blocks+2>=s->blocks||
       (uint64_t)s->blocks*512>vblk_size_bytes(dev)||
       svfs_read_inode(dev,s,ino,&node)||!(node.mode&SVFS_IALLOC)||
       node.nlink||node.size) return -1;
    for(j=0;j<8;++j) if(node.addr[j]) return -1;
    memset(&node,0,sizeof node); if(svfs_write_inode(dev,s,ino,&node)) return -1;
    for(j=0;j<s->inode_cache_count;++j) if(s->inode_cache[j]==ino) return 0;
    if(s->inode_cache_count<100) s->inode_cache[s->inode_cache_count++]=ino;
    return 0;
}


static int valid_super(const svfs_super_t *s,uint64_t capacity)
{
    return s && s->inode_blocks && (uint32_t)s->inode_blocks*16<=65535 &&
        (uint32_t)s->inode_blocks+2<s->blocks &&
        (uint64_t)s->blocks*512<=capacity &&
        s->free_count<=100 && s->inode_cache_count<=100;
}
int svfs_encode_super(const svfs_super_t *s,uint8_t *raw)
{
    unsigned j;
    if(!raw||!valid_super(s,UINT64_MAX)) return -1;
    put16(raw,s->inode_blocks); put16(raw+2,s->blocks);
    put16(raw+4,s->free_count); put16(raw+206,s->inode_cache_count);
    for(j=0;j<100;++j) {
        put16(raw+6+2*j,s->free_blocks[j]);
        put16(raw+208+2*j,s->inode_cache[j]);
    }
    return 0;
}
int svfs_encode_inode(const svfs_inode_t *inode,uint8_t *raw)
{
    unsigned j;
    if(!inode||!raw||inode->size>0xffffffu) return -1;
    put16(raw,inode->mode); raw[2]=inode->nlink; raw[3]=inode->uid;
    raw[4]=inode->gid; raw[5]=(uint8_t)(inode->size>>16);
    put16(raw+6,(uint16_t)inode->size);
    for(j=0;j<8;++j) put16(raw+8+2*j,inode->addr[j]);
    put16(raw+24,(uint16_t)(inode->atime>>16));
    put16(raw+26,(uint16_t)inode->atime);
    put16(raw+28,(uint16_t)(inode->mtime>>16));
    put16(raw+30,(uint16_t)inode->mtime);
    return 0;
}
int svfs_encode_dirent(uint16_t ino,const char *name,uint8_t *raw)
{
    size_t len=0;
    if(!raw) return -1;
    if(ino) {
        if(!name||!(len=strlen(name))||len>14||strchr(name,'/')) return -1;
    }
    memset(raw,0,16); put16(raw,ino);
    if(len) memcpy(raw+2,name,len);
    return 0;
}
int svfs_write_super(vblk_t *dev,const svfs_super_t *s)
{
    uint8_t raw[512];
    if(!dev||dev->ro||!valid_super(s,vblk_size_bytes(dev))) return -1;
    if(!vblk_read_bytes(dev,512,512,raw)||svfs_encode_super(s,raw)) return -1;
    return vblk_write_bytes(dev,512,512,raw)?0:-1;
}
int svfs_write_inode(vblk_t *dev,const svfs_super_t *s,uint16_t ino,const svfs_inode_t *inode)
{
    uint8_t raw[32];
    if(!dev||dev->ro||!valid_super(s,vblk_size_bytes(dev))||
       !ino||ino>(uint32_t)s->inode_blocks*16||svfs_encode_inode(inode,raw)) return -1;
    return vblk_write_bytes(dev,1024+(uint64_t)(ino-1)*32,32,raw)?0:-1;
}
