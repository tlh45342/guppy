// include/cmd.h

#pragma once
#include <stdbool.h>

typedef struct {
    const char *name;                     // "create", "format", "part", "mbr", "do", "help", "exit"
    int  (*fn)(int argc, char **argv);    // handler
    const char *help;                     // short help line
} Command;

struct vblk;

const Command *find_command(const char *name);
int run_command_line(const char *line);
void print_all_commands(void);
int cmd_parted(int argc, char **argv);

#define GUPPY_RC_EXIT 101  // special code meaning "please exit"

void guppy_request_exit(void);
int  guppy_exit_requested(void);
void guppy_clear_exit_request(void);

// commands
int cmd_bread(int argc, char **argv);
int cmd_create(int argc, char **argv);
int cmd_do(int argc, char **argv);
int cmd_diskq(int argc, char **argv);
int cmd_exit(int argc, char **argv);
int cmd_format(int argc, char **argv);
int cmd_help(int argc, char **argv);
int cmd_mbr(int argc, char **argv);
int cmd_part(int argc, char **argv);
int cmd_parted(int argc, char **argv);
int cmd_gpt(int argc, char **argv);
int cmd_use(int argc, char **argv);
int cmd_pwd(int argc, char **argv);
int cmd_lcd(int argc, char **argv);
int cmd_lpwd(int argc, char **argv);
int cmd_rm(int argc, char **argv);
int cmd_sha256(int argc, char **argv);
int cmd_ls(int argc, char **argv);
int cmd_mkdir(int argc, char **argv);
int cmd_mknod(int argc, char **argv);
int cmd_cp(int argc, char **argv);
int cmd_mount(int argc, char **argv);
int cmd_mkfs_ext2(int argc, char **argv);
int cmd_mkfs_ext3(int argc, char **argv);
int cmd_mkfs_ext4(int argc, char **argv);
int cmd_fsck_ext2(int argc, char **argv);
int cmd_cd(int argc, char **argv);
int cmd_cat(int argc, char **argv);
int cmd_debug(int, char**);
int cmd_echo(int argc, char **argv);
int cmd_mkfs_fat(int argc, char **argv);
int cmd_mkfs_vfat(int argc, char **argv);
int cmd_mkfs_ntfs(int argc, char **argv);
int cmd_partscan(int argc, char **argv);
int cmd_pkg(int argc, char **argv);
int cmd_useradd(int argc, char **argv);
int cmd_passwd(int argc, char **argv);
int cmd_version(int argc, char **argv);
int cmd_lls(int argc, char **argv);
int cmd_logfile(int argc, char **argv);
int cmd_lcat(int argc, char **argv);
int cmd_stat(int argc, char **argv);
int cmd_istat(int argc, char **argv);
int cmd_hexdump(int argc, char **argv);
int cmd_dd(int argc, char **argv);
int cmd_write(int argc, char **argv);
int cmd_ln(int argc, char **argv);
int cmd_readlink(int argc, char **argv);

int cmd_dpkg_deb(int argc, char **argv);
int cmd_tar(int argc, char **argv);
int cmd_xz(int argc, char **argv);
int cmd_ar(int argc, char **argv);

int cmd_umount(int argc, char **argv);

int cmd_mkfs_svfs(int argc, char **argv);


int cmd_blkstat(int argc,char **argv);
int cmd_icheck(int argc,char **argv);
int cmd_blkcat(int argc,char **argv);
int cmd_icat(int argc,char **argv);
int cmd_ncheck(int argc,char **argv);
int cmd_fsck_svfs(int argc,char **argv);
