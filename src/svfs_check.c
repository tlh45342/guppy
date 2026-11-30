#include "svfs.h"
#include <stdlib.h>
#include <string.h>

static unsigned word(const uint8_t *p)
{ return p[0] | ((unsigned)p[1]<<8); }

static int claim(const svfs_super_t *s,uint8_t *map,unsigned b,svfs_check_t *r)
{
    if(!b) return 0;
    if(b<(unsigned)s->inode_blocks+2||b>=s->blocks) {
        ++r->bad_blocks; return -1;
    }
    if(map[b]) { ++r->duplicate_blocks; return -1; }
    map[b]=1; ++r->used_blocks; return 0;
}

int svfs_check_blocks(vblk_t *dev,svfs_check_t *r)
{
    svfs_super_t s;
    svfs_inode_t node;
    uint8_t *map,raw[512];
    uint16_t stack[100];
    unsigned n,b,j,k,limit;
    if(!r) return -1;
    memset(r,0,sizeof *r);
    if(svfs_read_super(dev,&s)) return -1;
    map=calloc(s.blocks,1);
    if(!map) return -1;
    r->blocks=s.blocks; r->reserved=s.inode_blocks+2;
    limit=s.inode_blocks*16u;
    for(j=1;j<=limit;++j) {
        if(svfs_read_inode(dev,&s,j,&node)) goto io;
        if(!(node.mode&SVFS_IALLOC)) {
            ++r->free_inodes;
            if(node.mode) ++r->bad_inodes;
            continue;
        }
        ++r->used_inodes;
        if(j==1&&(node.mode&SVFS_IFMT)!=SVFS_IFDIR) ++r->bad_inodes;
        if((node.mode&SVFS_IFMT)!=0&&(node.mode&SVFS_IFMT)!=SVFS_IFDIR) continue;
        if(node.size>((node.mode&SVFS_ILARG)?1048576u:4096u)) ++r->bad_inodes;
        for(k=0;k<8;++k) {
            b=node.addr[k];
            if(!b||claim(&s,map,b,r)) continue;
            if(node.mode&SVFS_ILARG) {
                if(!vblk_read_bytes(dev,(uint64_t)b*512,512,raw)) goto io;
                for(unsigned a=0;a<256;++a) claim(&s,map,word(raw+2*a),r);
            }
        }
    }
    n=s.free_count; memcpy(stack,s.free_blocks,sizeof stack);
    while(n) {
        b=stack[--n];
        if(!b) { if(n) ++r->bad_free_chain; break; }
        if(b<r->reserved||b>=s.blocks) { ++r->bad_free_chain; break; }
        if(map[b]&2) { ++r->bad_free_chain; break; }
        if(map[b]&1) ++r->free_owned;
        map[b]|=2; ++r->free_blocks;
        if(!n) {
            if(!vblk_read_bytes(dev,(uint64_t)b*512,512,raw)) goto io;
            n=word(raw);
            if(n>100) { ++r->bad_free_chain; break; }
            for(j=0;j<n;++j) stack[j]=(uint16_t)word(raw+2+2*j);
        }
    }
    for(j=r->reserved;j<s.blocks;++j) if(!map[j]) ++r->lost_blocks;
    for(j=0;j<s.inode_cache_count;++j) {
        b=s.inode_cache[j];
        if(b<2||b>limit) { ++r->cache_warnings; continue; }
        if(svfs_read_inode(dev,&s,b,&node)) goto io;
        if(node.mode) ++r->cache_warnings;
        for(k=0;k<j;++k) if(s.inode_cache[k]==b) { ++r->cache_warnings; break; }
    }
    free(map);
    return (r->bad_blocks||r->duplicate_blocks||r->bad_inodes||r->bad_free_chain||r->free_owned||r->lost_blocks)?1:0;
io:
    free(map); return -1;
}

int svfs_check_dirs(vblk_t *dev,svfs_dir_check_t *r)
{
    svfs_super_t s;
    svfs_inode_t *nodes=NULL;
    uint32_t *refs=NULL,*parent=NULL,*dotdot=NULL,*queue=NULL;
    uint8_t *seen=NULL;
    unsigned limit,head=0,tail=0;
    int rc=-1;
    if(!r) return -1;
    memset(r,0,sizeof *r);
    if(svfs_read_super(dev,&s)) return -1;
    limit=s.inode_blocks*16u;
    nodes=calloc(limit+1,sizeof *nodes);
    refs=calloc(limit+1,sizeof *refs);
    parent=calloc(limit+1,sizeof *parent);
    dotdot=calloc(limit+1,sizeof *dotdot);
    queue=calloc(limit+1,sizeof *queue);
    seen=calloc(limit+1,1);
    if(!nodes||!refs||!parent||!dotdot||!queue||!seen) goto done;
    for(unsigned i=1;i<=limit;++i)
        if(svfs_read_inode(dev,&s,i,&nodes[i])) goto done;
    for(unsigned i=1;i<=limit;++i) {
        uint32_t pos=0,dots=0,parents=0;
        svfs_dirent_t e; int n;
        if(!(nodes[i].mode&SVFS_IALLOC)||(nodes[i].mode&SVFS_IFMT)!=SVFS_IFDIR) continue;
        ++r->directories;
        while((n=svfs_readdir(dev,&s,&nodes[i],&pos,&e))>0) {
            unsigned j=e.ino;
            ++r->entries;
            if(!(nodes[j].mode&SVFS_IALLOC)) { ++r->bad_entries; continue; }
            ++refs[j];
            if(!strcmp(e.name,".")) { ++dots; if(j!=i) ++r->bad_dots; }
            else if(!strcmp(e.name,"..")) { ++parents; dotdot[i]=j; if((nodes[j].mode&SVFS_IFMT)!=SVFS_IFDIR) ++r->bad_parents; }
            else if((nodes[j].mode&SVFS_IFMT)==SVFS_IFDIR) {
                if(parent[j]||j==1) ++r->bad_parents;
                else parent[j]=i;
            }
        }
        if(n<0) ++r->bad_entries;
        if(dots!=1||parents!=1) ++r->bad_dots;
    }
    if(!(nodes[1].mode&SVFS_IALLOC)||(nodes[1].mode&SVFS_IFMT)!=SVFS_IFDIR) ++r->bad_dots;
    else { seen[1]=1; queue[tail++]=1; }
    while(head<tail) {
        unsigned i=queue[head++];
        uint32_t pos=0; svfs_dirent_t e;
        if((nodes[i].mode&SVFS_IFMT)!=SVFS_IFDIR) continue;
        while(svfs_readdir(dev,&s,&nodes[i],&pos,&e)>0) {
            unsigned j=e.ino;
            if(!strcmp(e.name,".")||!strcmp(e.name,"..")||seen[j]||!(nodes[j].mode&SVFS_IALLOC)) continue;
            seen[j]=1; queue[tail++]=j;
        }
    }
    for(unsigned i=1;i<=limit;++i) {
        if(!(nodes[i].mode&SVFS_IALLOC)) continue;
        if(!seen[i]) ++r->orphans;
        if(refs[i]!=nodes[i].nlink) ++r->link_errors;
        if((nodes[i].mode&SVFS_IFMT)==SVFS_IFDIR&&dotdot[i]!=(i==1?1:parent[i])) ++r->bad_parents;
    }
    rc=(r->bad_entries||r->bad_dots||r->bad_parents||r->link_errors||r->orphans)?1:0;
done:
    free(nodes); free(refs); free(parent); free(dotdot); free(queue); free(seen);
    return rc;
}
