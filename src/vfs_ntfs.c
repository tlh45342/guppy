#include "vfs.h"
#include "vfs_stat.h"
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

static uint16_t le16(const unsigned char *p) {
    return (uint16_t)(p[0] | (uint16_t)p[1] << 8);
}
static uint64_t le64(const unsigned char *p) {
    uint64_t v = 0;
    for (unsigned i = 0; i < 8; ++i) v |= (uint64_t)p[i] << (8*i);
    return v;
}
static bool power2(uint32_t n) { return n && !(n & (n-1)); }


static uint32_t le32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 |
           (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
/* Validate a base-extent mapping-pairs array, including signed LCN deltas. */
static bool runs_valid(const unsigned char *p, size_t n,
                       uint64_t clusters, uint64_t expected) {
    uint64_t lcn = 0, vcn = 0;
    while (n) {
        unsigned h = *p++; --n;
        if (!h) return vcn == expected;
        unsigned a = h & 15, b = h >> 4;
        if (!a || a > 8 || b > 8 || a+b > n) return false;
        uint64_t len = 0, delta = 0;
        for (unsigned i=0; i<a; ++i) len |= (uint64_t)p[i]<<(8*i);
        if (!len || vcn > expected || len > expected-vcn) return false;
        if (b) {
            for (unsigned i=0; i<b; ++i) delta |= (uint64_t)p[a+i]<<(8*i);
            if (p[a+b-1] & 128) {
                if (b < 8) delta |= UINT64_MAX << (8*b);
                uint64_t magnitude = 0-delta;
                if (magnitude > lcn) return false;
                lcn -= magnitude;
            } else {
                if (delta > UINT64_MAX-lcn) return false;
                lcn += delta;
            }
            if (lcn >= clusters || len > clusters-lcn) return false;
        }
        vcn += len; p += a+b; n -= a+b;
    }
    return false;
}
static bool attributes_valid(const unsigned char *r, size_t size,
                             uint64_t clusters) {
    uint32_t used = le32(r+24), pos = le16(r+20);
    if (used > size || pos < 24 || pos % 8 || pos > used) return false;
    while (used-pos >= 4) {
        const unsigned char *a = r+pos;
        uint32_t type = le32(a);
        if (type == UINT32_MAX) return true;
        if (used-pos < 24) return false;
        uint32_t len = le32(a+4);
        if (len < 24 || len % 8 || len > used-pos || a[8] > 1) return false;
        uint32_t name = le16(a+10), namesz = 2u*a[9];
        if (namesz && (name < (a[8] ? 64u : 24u) ||
                       name > len || namesz > len-name)) return false;
        if (!a[8]) {
            uint32_t off = le16(a+20), bytes = le32(a+16);
            if (off < 24 || off > len || bytes > len-off ||
                (namesz && name+namesz > off)) return false;
        } else {
            if (len < 64) return false;
            uint64_t first = le64(a+16), last = le64(a+24);
            uint32_t off = le16(a+32);
            if (off < 64 || off >= len || (namesz && name+namesz > off) ||
                last < first || last-first == UINT64_MAX) return false;
            if (!runs_valid(a+off, len-off, clusters, last-first+1)) return false;
        }
        pos += len;
    }
    return false;
}


/* Read a validated base-extent stream. Unsupported compression/encryption
 * and attribute-list continuation are rejected rather than guessed. */
static bool stream_read(vblk_t *dev, const unsigned char *a,
                        uint32_t cluster, uint64_t clusters,
                        uint64_t off, uint32_t n, unsigned char *dst) {
    if (!a[8]) {
        uint32_t size=le32(a+16);
        if (off>size || n>size-off) return false;
        memcpy(dst,a+le16(a+20)+off,n);
        return true;
    }
    /* Sparse streams may carry a nonzero compression-unit field without compression. */
    uint16_t flags=le16(a+12);
    if (le64(a+16) || (flags&0x40ff) || (le16(a+34) && !(flags&0x8000))) return false;
    uint64_t size=le64(a+48), init=le64(a+56), last=le64(a+24);
    if (init>size || off>size || n>size-off || last==UINT64_MAX ||
        last+1>UINT64_MAX/cluster || size>(last+1)*cluster) return false;
    uint32_t ro=le16(a+32), alen=le32(a+4);
    const unsigned char *p=a+ro;
    if (!runs_valid(p,alen-ro,clusters,last+1)) return false;
    uint64_t lcn=0, base=0;
    while (n && *p) {
        unsigned h=*p++, x=h&15,y=h>>4;
        uint64_t len=0,d=0;
        for(unsigned i=0;i<x;i++) len|=(uint64_t)p[i]<<(8*i);
        for(unsigned i=0;i<y;i++) d|=(uint64_t)p[x+i]<<(8*i);
        if(y && y<8 && (p[x+y-1]&128)) d|=UINT64_MAX<<(8*y);
        if(y) lcn+=d;
        p+=x+y;
        uint64_t span=len*cluster;
        if(off>=base && off-base<span) {
            uint64_t rel=off-base, avail=span-rel;
            uint32_t take=avail<n?(uint32_t)avail:n;
            uint32_t real=off>=init?0:(init-off<take?(uint32_t)(init-off):take);
            if(real && y) {
                if(!vblk_read_bytes(dev,lcn*cluster+rel,real,dst)) return false;
            } else if(real) memset(dst,0,real);
            memset(dst+real,0,take-real);
            dst+=take; off+=take; n-=take;
        }
        base+=span;
    }
    return n==0;
}
static const unsigned char *find_attr(const unsigned char *r,uint32_t type,
                                      bool i30) {
    uint32_t pos=le16(r+20), used=le32(r+24);
    while(used-pos>=4 && le32(r+pos)!=UINT32_MAX) {
        const unsigned char *a=r+pos;
        if(le32(a)==type && ((!i30 && !a[9]) ||
           (i30 && a[9]==4 && !memcmp(a+le16(a+10),"$\0I\0" "3\0" "0\0",8))))
            return a;
        pos+=le32(a+4);
    }
    return NULL;
}
static bool fix_magic(unsigned char *r,uint32_t record,uint32_t sector,const char *magic) {
    if(record<sector || record%sector || memcmp(r,magic,4)) return false;
    uint32_t usa=le16(r+4), count=le16(r+6);
    if(usa<8 || usa%2 || count!=record/sector+1 ||
       usa+2*count>sector-2) return false;
    uint16_t seq=le16(r+usa);
    for(uint32_t i=1;i<count;i++)
        if(le16(r+(uint64_t)i*sector-2)!=seq) return false;
    for(uint32_t i=1;i<count;i++)
        memcpy(r+(uint64_t)i*sector-2,r+usa+2*i,2);
    return true;
}
static bool fix_record(unsigned char *r,uint32_t record,uint32_t sector) {
    return fix_magic(r,record,sector,"FILE");
}
static bool index_entries_valid(const unsigned char *h,uint32_t size) {
    if(size<16) return false;
    uint32_t pos=le32(h), end=le32(h+4), alloc=le32(h+8);
    if(pos<16 || pos>end || end>alloc || alloc>size) return false;
    while(end-pos>=16) {
        const unsigned char *e=h+pos;
        uint32_t len=le16(e+8), key=le16(e+10), flags=le16(e+12);
        if(len<16 || len%8 || len>end-pos || flags&~3u ||
           len<16+((flags&1)?8u:0u) ||
           key>len-16-((flags&1)?8u:0u)) return false;
        if(flags&2) return key==0 && pos+len==end;
        if(key<66 || 66u+2u*e[16+64]>key) return false;
        pos+=len;
    }
    return false;
}
static bool root_index_valid(const unsigned char *a) {
    if(!a || a[8]) return false;
    uint32_t size=le32(a+16);
    const unsigned char *v=a+le16(a+20);
    return size>=32 && le32(v)==0x30 && index_entries_valid(v+16,size-16);
}
static uint64_t attr_size(const unsigned char *a) {
    return a[8]?le64(a+48):le32(a+16);
}
/* Validate every allocated index block, bounded by the bitmap and stream.
 * This is validation only, not B-tree traversal. */
static bool allocation_valid(vblk_t *dev,const unsigned char *r,
                             uint32_t sector,uint32_t cluster,uint64_t clusters) {
    const unsigned char *root=find_attr(r,0x90,true);
    if(!root_index_valid(root)) return false;
    const unsigned char *v=root+le16(root+20);
    if(!(v[28]&1)) return true;
    const unsigned char *alloc=find_attr(r,0xa0,true), *bitmap=find_attr(r,0xb0,true);
    uint32_t block=le32(v+8);
    if(!alloc || !alloc[8] || !bitmap || !power2(block) ||
       block<sector || block>1048576 || block%sector) return false;
    uint64_t size=attr_size(alloc), count=size/block;
    if(size%block || !count || count>1048576 ||
       attr_size(bitmap)<(count+7)/8) return false;
    unsigned char *buf=malloc(block);
    if(!buf) return false;
    bool ok=true;
    unsigned char bits=0;
    uint32_t unit=cluster<=block?cluster:sector;
    for(uint64_t i=0;i<count;i++) {
        if(!(i%8) && !stream_read(dev,bitmap,cluster,clusters,i/8,1,&bits)) {ok=false;break;}
        if(!(bits&(1u<<(i%8)))) continue;
        if(!stream_read(dev,alloc,cluster,clusters,i*block,block,buf) ||
           !fix_magic(buf,block,sector,"INDX") ||
           le64(buf+16)!=i*block/unit ||
           !index_entries_valid(buf+24,block-24)) {ok=false;break;}
    }
    free(buf);
    return ok;
}


typedef bool (*ntfs_entry_cb)(uint64_t ref,const unsigned char *key,void *arg);
typedef struct {
    vblk_t *dev;
    const unsigned char *alloc,*bitmap;
    uint32_t sector,cluster,block,unit;
    uint64_t clusters,count;
    unsigned char *seen;
    ntfs_entry_cb cb;
    void *arg;
} index_walk_t;
static bool walk_entries(index_walk_t *w,const unsigned char *h,uint32_t size,unsigned depth);
static bool walk_child(index_walk_t *w,uint64_t vcn,unsigned depth) {
    if(depth>64 || !w->alloc || !w->bitmap || !w->unit ||
       vcn>UINT64_MAX/w->unit) return false;
    uint64_t off=vcn*w->unit;
    if(off%w->block || off/w->block>=w->count) return false;
    uint64_t i=off/w->block;
    unsigned char bit=1u<<(i%8), bits;
    if(w->seen[i/8]&bit ||
       !stream_read(w->dev,w->bitmap,w->cluster,w->clusters,i/8,1,&bits) ||
       !(bits&bit)) return false;
    w->seen[i/8]|=bit;
    unsigned char *p=malloc(w->block);
    if(!p) return false;
    bool ok=stream_read(w->dev,w->alloc,w->cluster,w->clusters,off,w->block,p)
       && fix_magic(p,w->block,w->sector,"INDX") && le64(p+16)==vcn
       && walk_entries(w,p+24,w->block-24,depth);
    free(p);return ok;
}
static bool walk_entries(index_walk_t *w,const unsigned char *h,uint32_t size,unsigned depth) {
    if(!index_entries_valid(h,size)) return false;
    uint32_t pos=le32(h);
    for(;;) {
        const unsigned char *e=h+pos;
        uint32_t len=le16(e+8), flags=le16(e+12);
        if((flags&1) && !walk_child(w,le64(e+len-8),depth+1)) return false;
        if(flags&2) return true;
        if(!w->cb(le64(e),e+16,w->arg)) return false;
        pos+=len;
    }
}
static bool walk_directory(vblk_t *dev,const unsigned char *r,uint32_t sector,
                           uint32_t cluster,uint64_t clusters,ntfs_entry_cb cb,void *arg) {
    const unsigned char *root=find_attr(r,0x90,true);
    if(!root_index_valid(root)) return false;
    const unsigned char *v=root+le16(root+20);
    index_walk_t w={0};
    w.dev=dev;w.sector=sector;w.cluster=cluster;w.clusters=clusters;w.cb=cb;w.arg=arg;
    if(v[28]&1) {
        w.alloc=find_attr(r,0xa0,true);w.bitmap=find_attr(r,0xb0,true);
        w.block=le32(v+8);
        if(!w.alloc || !w.alloc[8] || !w.bitmap || !power2(w.block) ||
           w.block<sector || w.block>1048576 || w.block%sector) return false;
        uint64_t size=attr_size(w.alloc);
        w.count=size/w.block;w.unit=cluster<=w.block?cluster:sector;
        if(size%w.block || !w.count || w.count>1048576 ||
           attr_size(w.bitmap)<(w.count+7)/8) return false;
        w.seen=calloc(1,(size_t)((w.count+7)/8));
        if(!w.seen) return false;
    }
    bool ok=walk_entries(&w,v+16,le32(root+16)-16,0);
    free(w.seen);return ok;
}

/* Decode a validated FILE_NAME key. Reject invalid UTF-16 and path separators. */
static bool decode_name(const unsigned char *key,char *out,size_t cap) {
    size_t n=0;
    for(unsigned i=0;i<key[64];i++) {
        uint32_t c=le16(key+66+2*i);
        if(c>=0xd800 && c<=0xdbff) {
            if(++i>=key[64]) return false;
            uint32_t lo=le16(key+66+2*i);
            if(lo<0xdc00 || lo>0xdfff) return false;
            c=0x10000+((c-0xd800)<<10)+(lo-0xdc00);
        } else if(c>=0xdc00 && c<=0xdfff) return false;
        if(!c || c=='/' || c==92) return false;
        unsigned k=c<0x80?1:c<0x800?2:c<0x10000?3:4;
        if(n>=cap || k>=cap-n) return false;
        if(k==1) out[n++]=(char)c;
        else {
            static const unsigned char lead[]={0,0,0xc0,0xe0,0xf0};
            out[n++]=(char)(lead[k]|(c>>(6*(k-1))));
            for(unsigned j=k-1;j;j--) out[n++]=(char)(0x80|((c>>(6*(j-1)))&63));
        }
    }
    if(!n || n>=cap) return false;
    out[n]=0;return true;
}
static bool utf8_units(const char *s,uint16_t *out,size_t *len) {
    size_t n=0;const unsigned char *p=(const unsigned char *)s;
    while(*p) {
        uint32_t c=*p++;unsigned k=0;uint32_t min=0;
        if(c>=0xc2&&c<=0xdf){c&=31;k=1;min=0x80;}
        else if(c>=0xe0&&c<=0xef){c&=15;k=2;min=0x800;}
        else if(c>=0xf0&&c<=0xf4){c&=7;k=3;min=0x10000;}
        else if(c>=128)return false;
        while(k--){if((*p&0xc0)!=0x80)return false;c=(c<<6)|(*p++&63);}
        if(c<min||c>0x10ffff||(c>=0xd800&&c<=0xdfff)||c=='/'||c==92)return false;
        if(c>=0x10000){if(n>=254)return false;c-=0x10000;out[n++]=0xd800+(c>>10);c=0xdc00+(c&1023);}
        if(n>=255)return false;
        out[n++]=(uint16_t)c;
    }
    *len=n;return n!=0;
}
typedef struct {const char *name;uint64_t ref;bool found,ambiguous;const unsigned char *upcase;uint16_t units[255];size_t len;bool exact;} lookup_name_t;
static bool lookup_entry(uint64_t ref,const unsigned char *key,void *arg) {
    lookup_name_t *q=arg;char name[1021];
    if(!decode_name(key,name,sizeof name)) return false;
    bool exact=!strcmp(name,q->name),match=exact;
    if(!match && q->upcase && key[65]!=0 && q->len==key[64]) {
        match=true;
        for(size_t i=0;i<q->len;i++) if(le16(q->upcase+2u*q->units[i])!=le16(q->upcase+2u*le16(key+66+2*i))){match=false;break;}
    }
    if(match && (!q->exact || exact)) {
        if(exact&&!q->exact){q->found=false;q->ambiguous=false;}
        if(q->found && q->ref!=ref) q->ambiguous=true;
        q->found=true;q->ref=ref;q->exact=exact;
    }
    return true;
}
static bool lookup_name_fold(vblk_t *dev,const unsigned char *r,uint32_t sector,
                        uint32_t cluster,uint64_t clusters,const char *name,uint64_t *ref,const unsigned char *upcase) {
    lookup_name_t q={0};q.name=name;q.upcase=upcase;
    if(!utf8_units(name,q.units,&q.len))return false;
    if(!walk_directory(dev,r,sector,cluster,clusters,lookup_entry,&q) ||
       !q.found || q.ambiguous) return false;
    *ref=q.ref;return true;
}

static bool lookup_name(vblk_t *dev,const unsigned char *r,uint32_t sector,uint32_t cluster,uint64_t clusters,const char *name,uint64_t *ref) {
    return lookup_name_fold(dev,r,sector,cluster,clusters,name,ref,NULL);
}
static bool validate_entry(uint64_t ref,const unsigned char *key,void *arg) {
    (void)ref;(void)arg;char name[1021];return decode_name(key,name,sizeof name);
}


typedef struct {
    vblk_t *dev;
    uint32_t sector,cluster,record_size;
    uint64_t clusters;
    const unsigned char *mft_record;
    unsigned char *upcase;
} ntfs_volume_t;
typedef struct {
    uint64_t record_number,size,allocated_size,atime,mtime,ctime,birthtime;
    uint16_t sequence,links;
    uint32_t attributes;
    bool directory,resident;
} ntfs_metadata_t;
static bool ntfs_read_record(const ntfs_volume_t *v,uint64_t number,unsigned char *r) {
    const unsigned char *a=find_attr(v->mft_record,0x80,false);
    return a && a[8] && number<=UINT64_MAX/v->record_size &&
        stream_read(v->dev,a,v->cluster,v->clusters,number*v->record_size,v->record_size,r)
        && fix_record(r,v->record_size,v->sector)
        && attributes_valid(r,v->record_size,v->clusters);
}
static bool ntfs_load_upcase(ntfs_volume_t *v) {
    unsigned char *r=malloc(v->record_size);if(!r)return false;
    bool ok=false;
    if(ntfs_read_record(v,10,r)&&(le16(r+22)&1)&&!le64(r+32)) {
        const unsigned char *a=find_attr(r,0x80,false);
        if(a&&attr_size(a)==131072) {
            v->upcase=malloc(131072);
            if(v->upcase&&stream_read(v->dev,a,v->cluster,v->clusters,0,131072,v->upcase)) {
                ok=true;
                for(unsigned i=0;i<65536;i++){uint16_t u=le16(v->upcase+2*i);if(le16(v->upcase+2u*u)!=u){ok=false;break;}}
                for(unsigned i=0;i<26;i++)if(le16(v->upcase+2*('a'+i))!='A'+i)ok=false;
            }
        }
    }
    free(r);if(!ok){free(v->upcase);v->upcase=NULL;}return ok;
}
/* Self-relative Windows security descriptors; no Unix permission inference. */
static bool sid_valid(const unsigned char *p,size_t n) {
    return n>=8 && p[0]==1 && p[1]<=15 && 8u+4u*p[1]<=n;
}
static bool acl_valid(const unsigned char *p,size_t n) {
    if(n<8 || (p[0]!=2&&p[0]!=4))return false;
    size_t end=le16(p+2),pos=8;
    if(end<8||end>n)return false;
    for(unsigned i=0;i<le16(p+4);i++){
        if(end-pos<4)return false;
        size_t len=le16(p+pos+2);
        if(len<4||len%4||len>end-pos)return false;
        if(p[pos]<=3 && (len<16||!sid_valid(p+pos+8,len-8)))return false;
        pos+=len;
    }
    return true;
}
static bool security_valid(const unsigned char *p,size_t n) {
    if(n<20||p[0]!=1||!(le16(p+2)&0x8000))return false;
    for(unsigned i=0;i<4;i++){
        uint32_t off=le32(p+4+4*i);
        if(!off)continue;
        if(off<20||off%4||off>=n)return false;
        if(i<2){if(!sid_valid(p+off,n-off))return false;}
        else {if(!(le16(p+2)&(i==2?0x10:4))||!acl_valid(p+off,n-off))return false;}
    }
    return true;
}
/* Resolve shared descriptors by scanning bounded SDS entries. Index validation
 * is separate; never infer Unix permissions from these descriptors. */
static bool ntfs_security_shared(const ntfs_volume_t *v,uint32_t id) {
    unsigned char *r=malloc(v->record_size);if(!r)return false;
    bool ok=false;
    if(!ntfs_read_record(v,9,r))goto done;
    uint32_t pos=le16(r+20),used=le32(r+24);
    const unsigned char *a=NULL;
    while(used-pos>=4&&le32(r+pos)!=UINT32_MAX){
        const unsigned char *p=r+pos;
        if(le32(p)==0x80&&p[9]==4&&!memcmp(p+le16(p+10),"$\0S\0D\0S\0",8)){a=p;break;}
        pos+=le32(p+4);
    }
    if(!a||attr_size(a)>UINT64_C(67108864))goto done;
    uint64_t size=attr_size(a);
    for(uint64_t off=0;off+20<=size;){
        unsigned char h[20];
        if(!stream_read(v->dev,a,v->cluster,v->clusters,off,20,h))break;
        uint32_t len=le32(h+16);
        if(!len){off=(off/262144+1)*262144;continue;}
        if(len<40||len>1048576||len>size-off||len>262144-off%262144)break;
        if(le32(h+4)==id&&le64(h+8)==off){
            unsigned char *p=malloc(len-20);if(!p)break;
            ok=stream_read(v->dev,a,v->cluster,v->clusters,off+20,len-20,p)&&security_valid(p,len-20);
            free(p);break;
        }
        off+=(len+15u)&~15u;
    }
done:free(r);return ok;
}
static bool ntfs_security_direct(const ntfs_volume_t *v,const unsigned char *r) {
    const unsigned char *a=find_attr(r,0x50,false);
    if(!a){
        const unsigned char *si=find_attr(r,0x10,false);
        if(si&&!si[8]&&attr_size(si)>=72){
            uint32_t id=le32(si+le16(si+20)+52);
            if(id)return ntfs_security_shared(v,id);
        }
        return true;
    }
    uint64_t n=attr_size(a);
    if(n<20||n>1048576)return false;
    unsigned char *p=malloc((size_t)n);if(!p)return false;
    bool ok=stream_read(v->dev,a,v->cluster,v->clusters,0,(uint32_t)n,p)&&security_valid(p,(size_t)n);
    free(p);return ok;
}
static bool ntfs_read_reference(const ntfs_volume_t *v,uint64_t ref,unsigned char *r) {
    return ntfs_read_record(v,ref&UINT64_C(0xffffffffffff),r)
        && (le16(r+22)&1) && le16(r+16)==(uint16_t)(ref>>48)
        && !le64(r+32) && ntfs_security_direct(v,r);
}
static uint64_t ntfs_filetime(uint64_t ticks) {
    const uint64_t epoch=UINT64_C(116444736000000000);
    return ticks<epoch?0:(ticks-epoch)/10000000;
}
static bool ntfs_extract_metadata(const unsigned char *r,uint64_t number,ntfs_metadata_t *m) {
    memset(m,0,sizeof *m);
    if(!(le16(r+22)&1) || le64(r+32)) return false;
    m->record_number=number;m->sequence=le16(r+16);m->links=le16(r+18);
    m->directory=(le16(r+22)&2)!=0;
    const unsigned char *a=find_attr(r,0x10,false);
    if(!a || a[8] || le32(a+16)<48) return false;
    const unsigned char *p=a+le16(a+20);
    m->birthtime=ntfs_filetime(le64(p));m->mtime=ntfs_filetime(le64(p+8));
    m->ctime=ntfs_filetime(le64(p+16));m->atime=ntfs_filetime(le64(p+24));
    m->attributes=le32(p+32);
    if(m->directory) return true;
    if(find_attr(r,0x20,false)) return false;
    a=find_attr(r,0x80,false);
    if(!a) { /* Metadata-only NTFS system files may lack unnamed DATA. */
        if(number>=16) return false;
        m->resident=true;return true;
    }
    m->resident=!a[8];m->size=attr_size(a);
    m->allocated_size=a[8]?le64(a+40):m->size;
    return !a[8] || (!le64(a+16) && le64(a+56)<=m->size);
}

/* Read an unnamed file stream, clipping reads at EOF. */
static int64_t ntfs_read_file(const ntfs_volume_t *v,const unsigned char *r,
                              uint64_t off,void *buf,uint32_t bytes) {
    ntfs_metadata_t m;
    if(!ntfs_extract_metadata(r,le32(r+44),&m) || m.directory) return -1;
    const unsigned char *a=find_attr(r,0x80,false);
    if(off>=m.size || !bytes) return 0;
    if(!a || (le16(a+12)&0x4001)) return -1;
    if(m.size-off<bytes) bytes=(uint32_t)(m.size-off);
    return stream_read(v->dev,a,v->cluster,v->clusters,off,bytes,buf)?(int64_t)bytes:-1;
}
/* Validate the bootstrap FILE record without modifying the device. */
static bool ntfs_load(vblk_t *dev,ntfs_volume_t *out) {

    unsigned char b[512];
    if (!dev || !vblk_read_bytes(dev, 0, sizeof b, b)) return false;
    if (memcmp(b+3, "NTFS    ", 8) || le16(b+510) != 0xaa55) return false;
    uint32_t sector = le16(b+11), spc = b[13];
    if (!power2(sector) || sector < 512 || sector > 4096 ||
        !power2(spc) || spc > 128) return false;
    uint32_t cluster = sector * spc;
    uint64_t sectors = le64(b+40), mft = le64(b+48), mirror = le64(b+56);
    if (!sectors || sectors > vblk_size_bytes(dev)/sector ||
        mft >= sectors/spc || mirror >= sectors/spc) return false;
    int code = (int)(int8_t)b[64];
    uint64_t record;
    if (code < 0) {
        if (code < -20) return false;
        record = UINT64_C(1) << -code;
    } else {
        if (!power2((uint32_t)code)) return false;
        record = (uint64_t)code * cluster;
    }
    if (record < sector || record > 1048576 || record % sector) return false;
    uint64_t offset = mft * cluster, bytes = sectors * sector;
    if (record > bytes - offset) return false;
    unsigned char *r = malloc((size_t)record);
    if (!r) return false;
    bool ok = false;
    if (!vblk_read_bytes(dev, offset, (uint32_t)record, r) ||
        memcmp(r, "FILE", 4)) goto done;
    if (!fix_record(r,(uint32_t)record,sector) ||
        !attributes_valid(r,(size_t)record,sectors/spc)) goto done;
    const unsigned char *data=find_attr(r,0x80,false);
    if (!data || !data[8]) goto done;
    unsigned char *root=malloc((size_t)record);
    if (!root) goto done;
    ntfs_volume_t vol={dev,sector,cluster,(uint32_t)record,sectors/spc,r,NULL};

    ok=ntfs_read_record(&vol,5,root)
       && (le16(root+22)&3)==3
       && allocation_valid(dev,root,sector,cluster,sectors/spc)
       && walk_directory(dev,root,sector,cluster,sectors/spc,validate_entry,NULL);
    free(root);
done:
    if(ok && out) { *out=(ntfs_volume_t){dev,sector,cluster,(uint32_t)record,sectors/spc,r,NULL}; }
    else free(r);
    return ok;
}
static bool ntfs_probe(vblk_t *dev, char *label, size_t cap) {
    if (label && cap) label[0] = 0;
    return ntfs_load(dev,NULL);
}

extern const filesystem_type_t VFS_NTFS;
static const inode_ops_t ntfs_dir_iops,ntfs_file_iops;
static const file_ops_t ntfs_dir_fops,ntfs_file_fops;
static inode_t *ntfs_make_inode(superblock_t *sb,const ntfs_metadata_t *m) {
    inode_t *i=calloc(1,sizeof *i);if(!i)return NULL;
    i->i_ino=m->record_number;i->i_sb=sb;i->i_size=m->size;
    i->i_mode=m->directory?(VFS_S_IFDIR|0555):(VFS_S_IFREG|0444);
    i->i_nlink=m->links;i->i_atime=m->atime;i->i_mtime=m->mtime;i->i_ctime=m->ctime;
    i->i_op=m->directory?&ntfs_dir_iops:&ntfs_file_iops;
    i->i_fop=m->directory?&ntfs_dir_fops:&ntfs_file_fops;
    return i;
}
static int ntfs_getattr(inode_t *i,struct g_stat *st) {
    memset(st,0,sizeof *st);st->st_ino=i->i_ino;st->st_mode=i->i_mode;
    st->st_nlink=i->i_nlink;st->st_size=i->i_size;st->st_atime=i->i_atime;
    st->st_mtime=i->i_mtime;st->st_ctime=i->i_ctime;st->st_blksize=i->i_sb->block_size;
    return 0;
}
static int ntfs_lookup(inode_t *dir,const char *name,inode_t **out) {
    *out=NULL;ntfs_volume_t *v=dir->i_sb->fs_private;
    unsigned char *r=malloc(v->record_size);if(!r)return -ENOMEM;
    uint64_t ref;ntfs_metadata_t m;int rc=-EIO;
    if(ntfs_read_record(v,dir->i_ino,r)) {
        rc=-ENOENT;
        if(v->upcase?lookup_name_fold(v->dev,r,v->sector,v->cluster,v->clusters,name,&ref,v->upcase):lookup_name(v->dev,r,v->sector,v->cluster,v->clusters,name,&ref)) {
            rc=-EIO;
            if(ntfs_read_reference(v,ref,r)&&ntfs_extract_metadata(r,ref&UINT64_C(0xffffffffffff),&m)) {
                *out=ntfs_make_inode(dir->i_sb,&m);rc=*out?0:-ENOMEM;
            }
        }
    }
    free(r);return rc;
}
static int ntfs_open(inode_t *i,file_t **out,int flags,uint32_t mode) {
    (void)mode;*out=NULL;
    if(flags&(VFS_O_ACCMODE|VFS_O_CREAT|VFS_O_TRUNC|VFS_O_APPEND|VFS_O_EXCL))return -EROFS;
    if((flags&VFS_O_DIRECTORY)&&!VFS_S_ISDIR(i->i_mode))return -ENOTDIR;
    file_t *f=calloc(1,sizeof *f);if(!f)return -ENOMEM;
    f->f_inode=i;f->f_flags=flags;f->f_op=i->i_fop;*out=f;return 0;
}
static int ntfs_release(file_t *f){free(f);return 0;}
static ssize_t ntfs_read(file_t *f,void *buf,size_t n,uint64_t *pos) {
    ntfs_volume_t *v=f->f_inode->i_sb->fs_private;
    unsigned char *r=malloc(v->record_size);if(!r)return -ENOMEM;
    int64_t rc=-1;
    if(ntfs_read_record(v,f->f_inode->i_ino,r))
        rc=ntfs_read_file(v,r,*pos,buf,n>0x7fffffff?0x7fffffff:(uint32_t)n);
    free(r);if(rc<0)return -EIO;*pos+=(uint64_t)rc;return (ssize_t)rc;
}
typedef struct {unsigned char *buf;size_t cap,used;uint64_t skip,index;bool full;} ntfs_dents_t;
static bool ntfs_dent(uint64_t ref,const unsigned char *key,void *arg) {
    ntfs_dents_t *d=arg;char name[1021];
    if(key[65]==2)return true;
    if(!decode_name(key,name,sizeof name))return false;
    if(d->index++<d->skip || d->full)return true;
    size_t len=(offsetof(vfs_dirent64_t,d_name)+strlen(name)+1+7)&~(size_t)7;
    if(len>d->cap-d->used){d->full=true;return true;}
    vfs_dirent64_t *e=(void *)(d->buf+d->used);memset(e,0,len);
    e->d_ino=ref&UINT64_C(0xffffffffffff);e->d_off=d->index;e->d_reclen=(uint16_t)len;
    e->d_type=(le32(key+56)&0x10000000)?VFS_DT_DIR:VFS_DT_REG;
    memcpy(e->d_name,name,strlen(name)+1);d->used+=len;return true;
}
static ssize_t ntfs_getdents(file_t *f,void *buf,size_t n) {
    ntfs_volume_t *v=f->f_inode->i_sb->fs_private;
    unsigned char *r=malloc(v->record_size);if(!r)return -ENOMEM;
    ntfs_dents_t d={buf,n,0,f->f_pos,0,false};
    bool ok=ntfs_read_record(v,f->f_inode->i_ino,r)&&walk_directory(v->dev,r,v->sector,v->cluster,v->clusters,ntfs_dent,&d);
    free(r);if(!ok)return -EIO;if(d.full&&!d.used)return -EINVAL;
    if(d.used){size_t p=0;while(p<d.used){vfs_dirent64_t *e=(void *)(d.buf+p);f->f_pos=e->d_off;p+=e->d_reclen;}}
    return (ssize_t)d.used;
}
static const inode_ops_t ntfs_dir_iops={.lookup=ntfs_lookup,.getattr=ntfs_getattr};
static const inode_ops_t ntfs_file_iops={.getattr=ntfs_getattr};
static const file_ops_t ntfs_dir_fops={.open=ntfs_open,.release=ntfs_release,.getdents64=ntfs_getdents};
static const file_ops_t ntfs_file_fops={.open=ntfs_open,.release=ntfs_release,.read=ntfs_read};
static void ntfs_umount(superblock_t *sb) {
    ntfs_volume_t *v=sb->fs_private;free(v->upcase);free((void *)v->mft_record);free(v);free(sb->root);free(sb);
}
static int ntfs_statfs(superblock_t *sb,struct g_statvfs *st) {
    ntfs_volume_t *v=sb->fs_private;memset(st,0,sizeof *st);
    st->f_bsize=v->cluster;st->f_frsize=v->cluster;st->f_blocks=v->clusters;st->f_namemax=255;return 0;
}
static const super_ops_t ntfs_sops={.statfs=ntfs_statfs,.kill_sb=ntfs_umount};
static int ntfs_mount(vblk_t *dev,const char *opts,superblock_t **out) {
    (void)opts;if(!out)return -EINVAL;*out=NULL;
    ntfs_volume_t *v=calloc(1,sizeof *v);superblock_t *sb=calloc(1,sizeof *sb);
    if(!v||!sb){free(v);free(sb);return -ENOMEM;}
    if(!ntfs_load(dev,v)){free(v);free(sb);return -EIO;}
    (void)ntfs_load_upcase(v);
    sb->fs_private=v;sb->bdev=dev;sb->block_size=v->cluster;sb->s_flags=VFS_SB_RDONLY;
    sb->fs_type=(filesystem_type_t *)&VFS_NTFS;sb->s_op=&ntfs_sops;
    unsigned char *r=malloc(v->record_size);ntfs_metadata_t m;
    if(r&&ntfs_read_record(v,5,r)&&ntfs_extract_metadata(r,5,&m)&&m.directory)
        sb->root=ntfs_make_inode(sb,&m);
    free(r);if(!sb->root){ntfs_umount(sb);return -EIO;}
    *out=sb;return 0;
}
const filesystem_type_t VFS_NTFS={.name="ntfs",.probe=ntfs_probe,.mount=ntfs_mount,.umount=ntfs_umount};