#include "vfs.h"
#include "vfs_stat.h"
#include "svfs.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <stdio.h>

extern const filesystem_type_t VFS_SVFS;
static const inode_ops_t dir_ops, file_ops;
static const file_ops_t dir_fops, reg_fops;
typedef struct svfs_node {
    inode_t v;
    svfs_inode_t raw;
    struct svfs_node *next;
} svfs_node_t;
typedef struct {
    svfs_super_t super;
    svfs_node_t *nodes;
    uint64_t io_baseline;
    int faulted;
} svfs_mount_t;

/* Latch backend errors for the lifetime of this mount. */
static int faulted(superblock_t *sb)
{
    svfs_mount_t *fs=sb->fs_private;
    if(!fs->faulted && !(sb->s_flags&VFS_SB_RDONLY) &&
       sb->bdev->io_errors!=fs->io_baseline) {
        fs->faulted=1;
        sb->s_flags|=VFS_SB_RDONLY;
        fprintf(stderr,"svfs: storage I/O failure; mount forced read-only; unmount and check\n");
    }
    return fs->faulted;
}
static uint32_t mode_of(uint16_t mode)
{
    static const uint32_t types[]={VFS_S_IFREG,VFS_S_IFCHR,VFS_S_IFDIR,VFS_S_IFBLK};
    return types[(mode&SVFS_IFMT)>>13] | (mode&07777);
}
static int truncate_file(inode_t *n,uint64_t size);
static inode_t *node_get(superblock_t *sb, uint16_t ino)
{
    svfs_mount_t *fs=sb->fs_private;
    svfs_node_t *n;
    for(n=fs->nodes;n;n=n->next) if(n->v.i_ino==ino) {
        if(svfs_read_inode(sb->bdev,&fs->super,ino,&n->raw)||!(n->raw.mode&SVFS_IALLOC)) return NULL;
        goto refresh;
    }
    n=calloc(1,sizeof *n);
    if(!n) return NULL;
    if(svfs_read_inode(sb->bdev,&fs->super,ino,&n->raw) ||
       !(n->raw.mode&SVFS_IALLOC)) { free(n); return NULL; }
    n->next=fs->nodes; fs->nodes=n;
refresh:
    n->v.i_ino=ino; n->v.i_mode=mode_of(n->raw.mode);
    n->v.i_uid=n->raw.uid; n->v.i_gid=n->raw.gid;
    n->v.i_nlink=n->raw.nlink; n->v.i_size=n->raw.size;
    n->v.i_atime=n->raw.atime; n->v.i_mtime=n->raw.mtime;
    n->v.i_sb=sb; n->v.i_private=&n->raw;
    n->v.i_op=VFS_S_ISDIR(n->v.i_mode)?&dir_ops:&file_ops;
    n->v.i_fop=VFS_S_ISDIR(n->v.i_mode)?&dir_fops:
        VFS_S_ISREG(n->v.i_mode)?&reg_fops:NULL;
    return &n->v;
}
static int lookup(inode_t *dir,const char *name,inode_t **out)
{
    svfs_mount_t *fs=dir->i_sb->fs_private;
    uint16_t ino;
    int rc=svfs_lookup(dir->i_sb->bdev,&fs->super,dir->i_private,name,&ino);
    *out=NULL;
    if(rc) return rc==1?0:-EIO;
    *out=node_get(dir->i_sb,ino);
    return *out?0:-EIO;
}
static int getattr(inode_t *n,struct g_stat *st)
{
    memset(st,0,sizeof *st);
    st->st_ino=n->i_ino; st->st_mode=n->i_mode; st->st_size=n->i_size;
    st->st_uid=n->i_uid; st->st_gid=n->i_gid; st->st_nlink=n->i_nlink;
    st->st_atime=n->i_atime; st->st_mtime=n->i_mtime; st->st_blksize=512;
    return 0;
}
static int open_file(inode_t *n,file_t **out,int flags,uint32_t mode)
{
    file_t *f;
    (void)mode;
    faulted(n->i_sb);
    if((n->i_sb->s_flags&VFS_SB_RDONLY)&&(flags&(VFS_O_ACCMODE|VFS_O_CREAT|VFS_O_TRUNC|VFS_O_APPEND))) return -EROFS;
    if((flags&(VFS_O_ACCMODE|VFS_O_TRUNC|VFS_O_APPEND))&&!VFS_S_ISREG(n->i_mode)) return -EINVAL;
    if((flags&VFS_O_TRUNC)&&(!(flags&VFS_O_ACCMODE)||truncate_file(n,0))) return -EIO;
    if((flags&VFS_O_DIRECTORY)&&!VFS_S_ISDIR(n->i_mode)) return -ENOTDIR;
    if(!n->i_fop) return -EINVAL;
    f=calloc(1,sizeof *f); if(!f) return -ENOMEM;
    f->f_inode=n; f->f_op=n->i_fop; f->f_flags=flags; *out=f;
    return 0;
}
static int release(file_t *f) { free(f); return 0; }
static ssize_t read_file(file_t *f,void *buf,size_t len,uint64_t *pos)
{
    inode_t *n=f->f_inode;
    svfs_mount_t *fs=n->i_sb->fs_private;
    size_t done=0;
    int rc;
    if(*pos>=n->i_size) return 0;
    rc=svfs_read(n->i_sb->bdev,&fs->super,n->i_private,(uint32_t)*pos,buf,len,&done);
    *pos+=done;
    faulted(n->i_sb);
    return rc&&!done?-EIO:(ssize_t)done;
}
static ssize_t getdents(file_t *f,void *buf,size_t cap)
{
    inode_t *n=f->f_inode,*child;
    svfs_mount_t *fs=n->i_sb->fs_private;
    size_t used=0,need;
    uint32_t cursor;
    svfs_dirent_t e;
    int rc;
    while(f->f_pos<n->i_size) {
        cursor=(uint32_t)f->f_pos;
        rc=svfs_readdir(n->i_sb->bdev,&fs->super,n->i_private,&cursor,&e);
        if(rc<0) return used?(ssize_t)used:-EIO;
        if(!rc) { f->f_pos=cursor; break; }
        need=(offsetof(vfs_dirent64_t,d_name)+strlen(e.name)+1+7)&~(size_t)7;
        if(need>cap-used) return used?(ssize_t)used:-EINVAL;
        child=node_get(n->i_sb,e.ino);
        if(!child) return used?(ssize_t)used:-EIO;
        vfs_dirent64_t *d=(void *)((char *)buf+used);
        memset(d,0,need);
        d->d_ino=e.ino; d->d_off=cursor; d->d_reclen=(uint16_t)need;
        d->d_type=VFS_S_ISDIR(child->i_mode)?VFS_DT_DIR:
            VFS_S_ISCHR(child->i_mode)?VFS_DT_CHR:
            VFS_S_ISBLK(child->i_mode)?VFS_DT_BLK:VFS_DT_REG;
        strcpy(d->d_name,e.name);
        used+=need; f->f_pos=cursor;
    }
    return (ssize_t)used;
}
static int writable(inode_t *n)
{ return !faulted(n->i_sb)&&!(n->i_sb->s_flags&VFS_SB_RDONLY)&&!n->i_sb->bdev->ro; }
/* Offline edits preserve V5 allocation, type and addressing flags. */
static int save_metadata(inode_t *n, svfs_inode_t *raw)
{
    superblock_t *sb=n->i_sb; svfs_mount_t *fs=sb->fs_private;
    if(!writable(n)) return -EROFS;
    if(svfs_write_inode(sb->bdev,&fs->super,(uint16_t)n->i_ino,raw) ||
       !vblk_flush(sb->bdev)) return -EIO;
    return node_get(sb,(uint16_t)n->i_ino)?0:-EIO;
}
static int setattr(inode_t *n,const void *arg)
{
    const vfs_iattr_t *a=arg;
    svfs_inode_t raw;
    if(!writable(n)) return -EROFS;
    if(!a || (a->valid&~(VFS_IATTR_MODE|VFS_IATTR_UID|VFS_IATTR_GID))) return -EINVAL;
    if(((a->valid&VFS_IATTR_MODE)&&a->mode>07777) ||
       ((a->valid&VFS_IATTR_UID)&&a->uid>255) ||
       ((a->valid&VFS_IATTR_GID)&&a->gid>255)) return -EINVAL;
    if(!node_get(n->i_sb,(uint16_t)n->i_ino)) return -EIO;
    raw=*(svfs_inode_t *)n->i_private;
    if(a->valid&VFS_IATTR_MODE) raw.mode=(raw.mode&~07777u)|a->mode;
    if(a->valid&VFS_IATTR_UID) raw.uid=(uint8_t)a->uid;
    if(a->valid&VFS_IATTR_GID) raw.gid=(uint8_t)a->gid;
    return save_metadata(n,&raw);
}
static int modified(inode_t *n)
{
    if(!node_get(n->i_sb,(uint16_t)n->i_ino)) return -EIO;
    svfs_inode_t raw=*(svfs_inode_t *)n->i_private;
    raw.mtime=(uint32_t)time(NULL);
    return save_metadata(n,&raw);
}
static int create_file(inode_t *dir,const char *name,uint32_t mode,inode_t **out)
{
    superblock_t *sb=dir->i_sb; svfs_mount_t *fs=sb->fs_private;
    uint16_t id; int rc;
    *out=NULL;
    if(!writable(dir)) return -EROFS;
    rc=svfs_create(sb->bdev,&fs->super,(uint16_t)dir->i_ino,name,mode&07777,0,0,(uint32_t)time(NULL),&id);
    if(rc) return rc==1?-EEXIST:rc==2?-ENOSPC:-EIO;
    if(modified(dir)) return -EIO;
    *out=node_get(sb,id); return *out?0:-EIO;
}
static int mkdir_node(inode_t *dir,const char *name,uint32_t mode)
{
    superblock_t *sb=dir->i_sb; svfs_mount_t *fs=sb->fs_private;
    uint16_t id; int rc;
    if(!writable(dir)) return -EROFS;
    rc=svfs_mkdir(sb->bdev,&fs->super,(uint16_t)dir->i_ino,name,mode&07777,0,0,(uint32_t)time(NULL),&id);
    if(rc) return rc==1?-EEXIST:rc==2?-ENOSPC:-EIO;
    return node_get(sb,(uint16_t)dir->i_ino)?0:-EIO;
}
static int truncate_file(inode_t *n,uint64_t size)
{
    superblock_t *sb=n->i_sb; svfs_mount_t *fs=sb->fs_private;
    if(!writable(n)) return -EROFS;
    if(size>1048576) return -EFBIG;
    if(svfs_truncate(sb->bdev,&fs->super,(uint16_t)n->i_ino,(uint32_t)size)) return -EIO;
    return modified(n);
}
static ssize_t write_file(file_t *f,const void *buf,size_t len,uint64_t *pos)
{
    inode_t *n=f->f_inode; superblock_t *sb=n->i_sb; svfs_mount_t *fs=sb->fs_private;
    size_t done=0; int rc;
    if(!writable(n)) return -EROFS;
    if(!(f->f_flags&VFS_O_ACCMODE)) return -EINVAL;
    if(f->f_flags&VFS_O_APPEND) *pos=n->i_size;
    if(*pos>1048576||len>1048576-*pos) return -EFBIG;
    rc=svfs_write(sb->bdev,&fs->super,(uint16_t)n->i_ino,(uint32_t)*pos,buf,len,&done);
    *pos+=done;
    if(faulted(sb)||rc<0) return done?(ssize_t)done:-EIO;
    if(done ? modified(n) : !node_get(sb,(uint16_t)n->i_ino)) return -EIO;
    return rc&&!done?-ENOSPC:(ssize_t)done;
}
static int link_node(inode_t *dir,const char *name,inode_t *n)
{
    superblock_t *sb=dir->i_sb; svfs_mount_t *fs=sb->fs_private;
    if(!writable(dir)||n->i_sb!=sb||!VFS_S_ISREG(n->i_mode)||!node_get(sb,(uint16_t)n->i_ino)||n->i_nlink>=255) return -EINVAL;
    if(svfs_dir_insert(sb->bdev,&fs->super,(uint16_t)dir->i_ino,name,(uint16_t)n->i_ino)) return -EIO;
    svfs_inode_t raw=*(svfs_inode_t *)n->i_private;
    ++raw.nlink;
    if(save_metadata(n,&raw)) return -EIO;
    return modified(dir);
}
static int unlink_node(inode_t *dir,const char *name)
{
    superblock_t *sb=dir->i_sb; svfs_mount_t *fs=sb->fs_private;
    inode_t *n=NULL; uint16_t id;
    if(!writable(dir)||lookup(dir,name,&n)||!n||!VFS_S_ISREG(n->i_mode)||!n->i_nlink) return -EINVAL;
    if(svfs_dir_remove(sb->bdev,&fs->super,(uint16_t)dir->i_ino,name,&id)||id!=n->i_ino) return -EIO;
    svfs_inode_t raw=*(svfs_inode_t *)n->i_private;
    --raw.nlink;
    if(save_metadata(n,&raw)) return -EIO;
    if(!raw.nlink && (svfs_truncate(sb->bdev,&fs->super,id,0)||svfs_free_inode(sb->bdev,&fs->super,id)||!vblk_flush(sb->bdev)||svfs_write_super(sb->bdev,&fs->super)||!vblk_flush(sb->bdev))) return -EIO;
    return modified(dir);
}
static int rename_node(inode_t *dir,const char *name,inode_t *dest,const char *newname)
{
    inode_t *n=NULL;
    if(!writable(dir)||dir->i_sb!=dest->i_sb||lookup(dir,name,&n)||!n||!VFS_S_ISREG(n->i_mode)) return -EINVAL;
    if(link_node(dest,newname,n)) return -EIO;
    return unlink_node(dir,name);
}
static int rmdir_node(inode_t *dir,const char *name)
{
    superblock_t *sb=dir->i_sb; svfs_mount_t *fs=sb->fs_private;
    if(!writable(dir)) return -EROFS;
    if(svfs_rmdir(sb->bdev,&fs->super,(uint16_t)dir->i_ino,name,(uint32_t)time(NULL))) return -EIO;
    return node_get(sb,(uint16_t)dir->i_ino)?0:-EIO;
}
static const inode_ops_t dir_ops={.lookup=lookup,.getattr=getattr,.setattr=setattr,.create=create_file,.mkdir=mkdir_node,.link=link_node,.unlink=unlink_node,.rename=rename_node,.rmdir=rmdir_node};
static const inode_ops_t file_ops={.getattr=getattr,.setattr=setattr,.truncate=truncate_file};
static const file_ops_t dir_fops={.open=open_file,.release=release,.getdents64=getdents};
static const file_ops_t reg_fops={.open=open_file,.release=release,.read=read_file,.write=write_file};
static void svfs_kill_sb(superblock_t *sb)
{
    svfs_mount_t *fs=sb->fs_private;
    svfs_node_t *n=fs->nodes;
    while(n) { svfs_node_t *next=n->next; free(n); n=next; }
    free(fs); free(sb);
}
static int statfs(superblock_t *sb,struct g_statvfs *st)
{
    svfs_mount_t *fs=sb->fs_private;
    memset(st,0,sizeof *st);
    st->f_bsize=st->f_frsize=512;
    st->f_blocks=fs->super.blocks-fs->super.inode_blocks-2;
    st->f_files=fs->super.inode_blocks*16;
    uint32_t free_blocks, free_inodes=0;
    svfs_inode_t inode;
    if(svfs_count_free(sb->bdev,&fs->super,&free_blocks)) return -EIO;
    for(uint32_t j=2;j<=st->f_files;++j) {
        if(svfs_read_inode(sb->bdev,&fs->super,j,&inode)) return -EIO;
        if(!inode.mode) ++free_inodes;
    }
    st->f_bfree=st->f_bavail=free_blocks;
    st->f_ffree=st->f_favail=free_inodes;
    faulted(sb);
    st->f_namemax=14; st->f_flag=(sb->s_flags&VFS_SB_RDONLY)?G_VFS_FLAG_RDONLY:0;
    return 0;
}
static const super_ops_t sops={.statfs=statfs,.kill_sb=svfs_kill_sb};
static int mount_fs(vblk_t *dev,const char *opts,superblock_t **out)
{
    superblock_t *sb;
    svfs_mount_t *fs;
    uint16_t dot,parent;
    *out=NULL;
    int rw=opts&&!strcmp(opts,"rw");
    if(opts&&*opts&&strcmp(opts,"ro")&&!rw) return -EINVAL;
    if(rw&&dev->ro) return -EROFS;
    if(rw&&vfs_mount_count()) return -EBUSY;
    if(rw) { svfs_check_t b; svfs_dir_check_t q;
        if(svfs_check_blocks(dev,&b)||svfs_check_dirs(dev,&q)) return -EIO; }
    sb=calloc(1,sizeof *sb); fs=calloc(1,sizeof *fs);
    if(!sb||!fs) { free(sb); free(fs); return -ENOMEM; }
    fs->io_baseline=dev->io_errors;
    sb->fs_private=fs; sb->bdev=dev; sb->block_size=512;
    sb->s_flags=rw?0:VFS_SB_RDONLY; sb->s_op=&sops;
    sb->fs_type=(filesystem_type_t *)&VFS_SVFS;
    if(svfs_read_super(dev,&fs->super)) { svfs_kill_sb(sb); return -EINVAL; }
    sb->root=node_get(sb,1);
    if(!sb->root||!VFS_S_ISDIR(sb->root->i_mode)||
       svfs_lookup(dev,&fs->super,sb->root->i_private,".",&dot)||dot!=1||
       svfs_lookup(dev,&fs->super,sb->root->i_private,"..",&parent)||parent!=1) {
        svfs_kill_sb(sb); return -EINVAL;
    }
    *out=sb; return 0;
}
const filesystem_type_t VFS_SVFS={.name="svfs",.mount=mount_fs,.umount=svfs_kill_sb};

