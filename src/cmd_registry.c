// src/cmd_registry.c

#include <stddef.h>   // size_t, NULL
#include <stdio.h>    // printf
#include <ctype.h>    // tolower

#include "app_printf.h"
#include "cmds.h"

/* Local -> VFS copy command. */
int cmd_lcp(int argc, char **argv);
int cmd_lget(int argc, char **argv);
int cmd_chmod(int argc, char **argv);
int cmd_mv(int argc,char **argv);
int cmd_rmdir(int argc,char **argv);
int cmd_chown(int argc, char **argv);
int cmd_date(int argc, char **argv);
int cmd_mkiso(int argc, char **argv);

/* --------------------------------------------------------------------------
   Portable case-insensitive strcmp (avoids _stricmp/strcasecmp differences)
   -------------------------------------------------------------------------- */
static int icmp(const char *s1, const char *s2) {
    while (*s1 && *s2) {
        unsigned char c1 = (unsigned char)tolower((unsigned char)*s1++);
        unsigned char c2 = (unsigned char)tolower((unsigned char)*s2++);
        if (c1 != c2) return (int)c1 - (int)c2;
    }
    return (int)(unsigned char)*s1 - (int)(unsigned char)*s2;
}

/* --------------------------------------------------------------------------
   Command registry
   -------------------------------------------------------------------------- */

static const Command g_cmds[] = {

    { "ar",        cmd_ar,        "ar -q ARCHIVE.a FILE [FILE ...] # create host ar archive" },
    { "blkcat", cmd_blkcat, "blkcat [-x] <device> <block>" },
    { "blkstat", cmd_blkstat, "blkstat <device> <block>" },
    { "bread",     cmd_bread,     "bread <device> <lba> [count] # hex dump logical block(s)" },
    { "cat",       cmd_cat,       "cat <path> [path...]" },
    { "cd",        cmd_cd,        "cd [path]  (cd / if omitted; supports .., ., and cd -)" },
    { "chmod",     cmd_chmod,     "chmod <octal-mode> <path>  # change VFS permission bits" },
    { "chown", cmd_chown, "chown <uid>:<gid> <path> # change VFS ownership" },
    { "cp",        cmd_cp,        "cp <src> <dst>            # copy VFS file" },
    { "create",    cmd_create,    "create [-f raw|vdi] <img> <size> [--mbr] [--sparse]" },
    { "date",      cmd_date,      "date                      # print host local date/time" },
    { "dd",        cmd_dd,        "dd if=PATH of=PATH [bs=N] [count=N] [skip=N] [seek=N] [conv=sync,notrunc]" },
    { "debug",     cmd_debug,     "debug [iso|vfs|all] [on|off|toggle]" },
    { "diskq",     cmd_diskq,     "diskq <image>             # read-only container/partition sanity report" },
    { "do",        cmd_do,        "do <scriptfile>           # run commands from file" },
    { "dpkg-deb",  cmd_dpkg_deb,  "dpkg-deb --build STAGING OUTPUT.deb [--xz]" },
    { "echo",      cmd_echo,      "echo [-n] words... [ >|>> /path ]" },
    { "exit",      cmd_exit,      "exit                      # quit REPL" },
    { "format",    cmd_format,    "format <img|/dev/X> --fat32 --label NAME" },
    { "fsck.ext2", cmd_fsck_ext2, "fsck.ext2 <dev> # read-only geometry/bitmap check" },
    { "fsck.svfs", cmd_fsck_svfs, "fsck.svfs [-n] [-v] <device>" },
    { "gpt",       cmd_gpt,       "gpt <init|add|print> <img|/dev/X> ..." },
    { "help",      cmd_help,      "help                      # list commands" },
    { "hexdump",   cmd_hexdump,   "hexdump [-n bytes] [-s offset] <path>" },
    { "icat", cmd_icat, "icat [-x] <device> <inode-number>" },
    { "icheck", cmd_icheck, "icheck <device> <block>" },
    { "istat",     cmd_istat,     "istat <device> <inode-number> (SVFS)" },
    { "lcat",      cmd_lcat,      "local cat" },
    { "lcd",       cmd_lcd,       "lcd <directory> # change host working directory" },
    { "lcp",       cmd_lcp,       "lcp <local-src> <vfs-dst> # copy host/local file into mounted VFS" },
    { "lget",      cmd_lget,      "lget <vfs-src> <local-dst> # copy mounted VFS file to host/local" },
    { "lls",       cmd_lls,       "local listing" },
    { "ln",        cmd_ln,        "ln [-s] <target> <link>     # create VFS symbolic link" },
    { "logfile",   cmd_logfile,   "logfile [off|-a <file>|<file>] # session/test log" },
    { "lpwd",      cmd_lpwd,      "lpwd # print host working directory" },
    { "ls",        cmd_ls,        "ls [-l] [-a] [path]       # list files or mounts at '/'" },
    { "mbr",       cmd_mbr,       "mbr install <device> <boot-file> # install <=446-byte bootstrap; preserve partition table" },
    { "mkdir",     cmd_mkdir,     "mkdir <path>" },
    { "mkfs.ext2", cmd_mkfs_ext2, "mkfs.ext2 <dev> [--label NAME]" },
    { "mkfs.ext3", cmd_mkfs_ext3, "mkfs.ext3 <dev> [--label NAME] (not yet enabled)" },
    { "mkfs.ext4", cmd_mkfs_ext4, "mkfs.ext4 <dev> [--label NAME] (not yet enabled)" },
    { "mkfs.fat",  cmd_mkfs_fat,  "Format /dev/* as FAT12/16/32" },
    { "mkfs.ntfs", cmd_mkfs_ntfs, "Write minimal NTFS boot sector (probe-only)" },
    { "mkfs.svfs", cmd_mkfs_svfs, "mkfs.svfs <dev> [--blocks N]" },
    { "mkfs_vfat", cmd_mkfs_vfat, "Format /dev/* as FAT (VFAT defaults)" },
    { "mkiso", cmd_mkiso, "mkiso -o local:OUTPUT.iso [-V LABEL] [--timestamps] [-R] [-J] [-b PATH] [-e PATH] [--hybrid-efi] [-c CATALOG] [-no-emul-boot] [-boot-load-size N] [-boot-load-seg N] DIRECTORY | FILE [FILE...] # ISO image creation" },
    { "mknod",     cmd_mknod,     "mknod <path> <c|b> <major> <minor> # create VFS device node" },
    { "mount",     cmd_mount,     "mount [-t fstype] [-o opts] <dev> <mp>" },
    { "mv", cmd_mv, "mv <source> <destination>" },
    { "ncheck", cmd_ncheck, "ncheck <device> [inode-number]" },
    { "part",      cmd_part,      "part add <img|/dev/X> --index N --type 0x0C --start 1MiB --size 32MiB" },
    { "parted",    cmd_parted,    "parted -l <img|/dev/X>   # print partition table (MBR/GPT)" },
    { "partscan",  cmd_partscan,  "Scan GPT and register /dev/<base>N vblks" },
    { "passwd",    cmd_passwd,    "passwd -R <root> <name> <password> | --hash <crypt-hash>" },
    { "pkg",       cmd_pkg,       "pkg repo|lookup|plan|status|install   # Debian package tools" },
    { "pwd",       cmd_pwd,       "pwd                       # print current directory and backing mount" },
    { "quit",      cmd_exit,      "quit                      # quit REPL" },
    { "readlink",  cmd_readlink,  "readlink <path>           # print VFS symbolic-link target" },
    { "rm",        cmd_rm,        "rm <path> [path...]       # remove VFS regular file(s)" },
    { "rmdir", cmd_rmdir, "rmdir <directory>" },
    { "sha256",    cmd_sha256,    "sha256 <path> [path...]   # SHA-256 of VFS file(s)" },
    { "stat",      cmd_stat,      "stat file/device" },
    { "tar",       cmd_tar,       "tar -cf ARCHIVE.tar DIRECTORY # create host TAR archive" },
    { "umount", cmd_umount, "umount <mountpoint>" },
    { "use",       cmd_use,       "use -i <image> <dev> | use # map/list devices (/dev/a, /dev/b, ...)" },
    { "useradd",   cmd_useradd,   "useradd -R <root> [options] <name> # offline account creation" },
    { "version",   cmd_version,   "displays version information" },
    { "write",     cmd_write,     "write <dev> <local-file> [offset] # raw host file -> device/partition" },
    { "xz",        cmd_xz,        "xz INPUT OUTPUT.xz # compress host file" },
};

static size_t cmd_count(void) { return sizeof g_cmds / sizeof g_cmds[0]; }

const Command *find_command(const char *name) {
    for (size_t i = 0; i < cmd_count(); ++i) {
        if (icmp(g_cmds[i].name, name) == 0) return &g_cmds[i];
    }
    return NULL;
}

void print_all_commands(void) {
    for (size_t i = 0; i < cmd_count(); ++i) {
        app_printf("  %-10s %s\n", g_cmds[i].name, g_cmds[i].help);
    }
}







