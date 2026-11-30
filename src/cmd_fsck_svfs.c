#include "svfs.h"
#include "app_printf.h"
#include <stdio.h>
#include <string.h>
int cmd_fsck_svfs(int argc,char **argv)
{
    const char *device=NULL;
    int verbose=0,a,b;
    vblk_t *d,view;
    svfs_super_t s;
    svfs_check_t r;
    svfs_dir_check_t q;
    for(int i=1;i<argc;++i) {
        if(!strcmp(argv[i],"-n")) continue;
        if(!strcmp(argv[i],"-v")) { verbose=1; continue; }
        if(argv[i][0]=='-'||device) goto usage;
        device=argv[i];
    }
    if(!device) goto usage;
    d=vblk_open(device); if(!d) goto error;
    view=*d; view.ro=true;
    app_printf("fsck.svfs: %s (read-only)\n",device);
    if(svfs_read_super(&view,&s)) goto error;
    app_printf("Checking block and inode allocation\n");
    a=svfs_check_blocks(&view,&r); if(a<0) goto error;
    app_printf("Checking directory connectivity and links\n");
    b=svfs_check_dirs(&view,&q); if(b<0) goto error;
    app_printf("Total blocks: %u\nReserved blocks: %u\nAllocated blocks: %u\nFree blocks: %u\nLost blocks: %u\n",r.blocks,r.reserved,r.used_blocks,r.free_blocks,r.lost_blocks);
    app_printf("Duplicate references: %u\nInvalid block references: %u\nFree/owned conflicts: %u\nFree chain errors: %u\n",r.duplicate_blocks,r.bad_blocks,r.free_owned,r.bad_free_chain);
    app_printf("Total inodes: %u\nAllocated inodes: %u\nFree inodes: %u\nInvalid inodes: %u\nInode cache warnings: %u\n",r.used_inodes+r.free_inodes,r.used_inodes,r.free_inodes,r.bad_inodes,r.cache_warnings);
    app_printf("Directories: %u\nDirectory entries: %u\nInvalid entries: %u\nDot errors: %u\nParent errors: %u\nLink errors: %u\nUnreachable inodes: %u\n",q.directories,q.entries,q.bad_entries,q.bad_dots,q.bad_parents,q.link_errors,q.orphans);
    if(verbose) {
        app_printf("Geometry: %u inode blocks, %u filesystem blocks, 512 bytes/block\n",s.inode_blocks,s.blocks);
        app_printf("Accounting: reserved + allocated + free + lost - overlap = %u\n",r.reserved+r.used_blocks+r.free_blocks+r.lost_blocks-r.free_owned);
        app_printf("Use blkstat, icheck, istat and ncheck for individual object diagnostics.\n");
    }
    app_printf("%s\nFilesystem was not modified.\n",a||b?"FILESYSTEM INCONSISTENCIES DETECTED":r.cache_warnings?"NO STRUCTURAL ERRORS (cache warnings)":"FILESYSTEM CLEAN");
    return a||b?1:0;
usage:
    fprintf(stderr,"usage: fsck.svfs [-n] [-v] <device> (repair unsupported)\n"); return 2;
error:
    fprintf(stderr,"fsck.svfs: invalid device, geometry or unreadable metadata\n"); return 2;
}
