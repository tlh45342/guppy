#ifndef SVFS_H
#define SVFS_H
#include <stdint.h>
#include "vblk.h"
#define SVFS_BLOCK_SIZE 512u
#define SVFS_INODE_SIZE 32u
#define SVFS_ROOT_INO 1u
#define SVFS_IALLOC 0100000u
#define SVFS_IFMT 060000u
#define SVFS_IFDIR 040000u
#define SVFS_ILARG 010000u
typedef struct {
    uint16_t inode_blocks, blocks, free_count, inode_cache_count;
    uint16_t free_blocks[100], inode_cache[100];
} svfs_super_t;
typedef struct {
    uint16_t mode, addr[8];
    uint8_t nlink, uid, gid;
    uint32_t size, atime, mtime;
} svfs_inode_t;
int svfs_decode_super(const uint8_t *raw, uint64_t capacity, svfs_super_t *out);
int svfs_decode_inode(const uint8_t *raw, svfs_inode_t *out);
int svfs_read_super(vblk_t *dev, svfs_super_t *out);
int svfs_read_inode(vblk_t *dev, const svfs_super_t *s, uint32_t ino, svfs_inode_t *out);
/* Resolve a logical block; zero physical block denotes a hole. */
int svfs_map_block(vblk_t *dev, const svfs_super_t *s,
                   const svfs_inode_t *ino, uint32_t logical, uint16_t *physical); 
/* Return 0 on success, -1 on error; done reports bytes transferred. */
int svfs_read(vblk_t *dev, const svfs_super_t *s, const svfs_inode_t *ino,
              uint32_t offset, void *dst, size_t len, size_t *done);
#define SVFS_NAME_MAX 14
#define SVFS_DIRENT_SIZE 16
typedef struct {
    uint16_t ino;
    char name[SVFS_NAME_MAX+1];
} svfs_dirent_t;
/* Cursor is a byte offset. Returns 1 for entry, 0 for EOF, -1 for error. */
int svfs_readdir(vblk_t *dev, const svfs_super_t *s, const svfs_inode_t *dir,
                 uint32_t *cursor, svfs_dirent_t *entry);
/* Return 0 on success, 1 if absent, -1 on invalid path or I/O error. */
int svfs_lookup(vblk_t *dev, const svfs_super_t *s, const svfs_inode_t *dir,
                const char *name, uint16_t *ino);
int svfs_resolve(vblk_t *dev, const svfs_super_t *s, const char *path,
                 uint16_t *number, svfs_inode_t *out);
/* Validate the free stack chain and return the number of free data blocks. */
int svfs_count_free(vblk_t *dev, const svfs_super_t *s, uint32_t *count);
/* Caller must serialize and persist the modified superblock. */
int svfs_alloc_block(vblk_t *dev, svfs_super_t *s, uint16_t *block);
int svfs_free_block(vblk_t *dev, svfs_super_t *s, uint16_t block);
/* Reserve an inode on disk; caller persists the updated superblock. */
int svfs_alloc_inode(vblk_t *dev, svfs_super_t *s, uint16_t mode, uint16_t *ino);
/* Release only an unlinked inode with no data blocks. */
int svfs_free_inode(vblk_t *dev, svfs_super_t *s, uint16_t ino);
/* Superblock encoder preserves bytes 408..511 in the supplied buffer. */
int svfs_encode_super(const svfs_super_t *s, uint8_t *raw);
int svfs_encode_inode(const svfs_inode_t *inode, uint8_t *raw);
int svfs_encode_dirent(uint16_t ino, const char *name, uint8_t *raw);
int svfs_write_super(vblk_t *dev, const svfs_super_t *s);
int svfs_write_inode(vblk_t *dev, const svfs_super_t *s, uint16_t ino, const svfs_inode_t *inode);
typedef struct {
    uint32_t blocks,reserved,used_blocks,free_blocks,used_inodes,free_inodes;
    uint32_t bad_blocks,duplicate_blocks,bad_inodes,bad_free_chain,free_owned,lost_blocks,cache_warnings;
} svfs_check_t;
/* 0 clean, 1 inconsistencies, -1 unreadable metadata or I/O failure. */
int svfs_check_blocks(vblk_t *dev,svfs_check_t *r);
typedef struct {
    uint32_t directories,entries,bad_entries,bad_dots,bad_parents,link_errors,orphans;
} svfs_dir_check_t;
int svfs_check_dirs(vblk_t *dev,svfs_dir_check_t *r);

/* 0 success, 1 no space, -1 invalid or I/O error. Exclusive access. */
int svfs_ensure_block(vblk_t *dev,svfs_super_t *s,uint16_t ino,uint32_t logical,uint16_t *physical);
int svfs_write(vblk_t *d,svfs_super_t *s,uint16_t ino,uint32_t offset,const void *src,size_t len,size_t *done);
int svfs_truncate(vblk_t *d,svfs_super_t *s,uint16_t ino,uint32_t size);
/* Directory primitives: 0 success, 1 duplicate/missing, 2 no space (insert), -1 error. No link count changes. */
int svfs_dir_insert(vblk_t *d,svfs_super_t *s,uint16_t dir,const char *name,uint16_t target);
int svfs_dir_remove(vblk_t *d,svfs_super_t *s,uint16_t dir,const char *name,uint16_t *target);
/* Create: 0 success, 1 exists, 2 no space/inodes, -1 error. */
int svfs_create(vblk_t *d,svfs_super_t *s,uint16_t dir,const char *name,uint16_t mode,uint8_t uid,uint8_t gid,uint32_t now,uint16_t *out);
/* mkdir: 1 exists, 2 capacity/link limit; rmdir: 1 missing, 2 nonempty. Both: 0 success, -1 error. */
int svfs_mkdir(vblk_t *d,svfs_super_t *s,uint16_t dir,const char *name,uint16_t mode,uint8_t uid,uint8_t gid,uint32_t now,uint16_t *out);
int svfs_rmdir(vblk_t *d,svfs_super_t *s,uint16_t dir,const char *name,uint32_t now);
#endif















