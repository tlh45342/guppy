#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>

#include "vblk.h"
#include "ext2.h"
#include "app_printf.h"

static void usage(const char *name) {
    app_printf("%s <device> [--label NAME]%s\n", name,
               strcmp(name, "mkfs.ext2") ? " (formatting not yet enabled)" : "");
}

static int mkfs_command(int argc, char **argv, const char *name, int version)
{
    if (argc == 2 && strcmp(argv[1], "--help") == 0) { usage(name); return 0; }
    if (argc < 2 || !argv[1][0] || argv[1][0] == '-') { usage(name); return 1; }
    const char *target = argv[1];
    const char *label = NULL;
    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--label") == 0 && !label && i + 1 < argc &&
            argv[i+1][0] != '-' && strlen(argv[i+1]) <= 16) label = argv[++i];
        else { fprintf(stderr, "%s: invalid or duplicate option '%s'\n", name, argv[i]); return 1; }
    }
    const ext_format_profile *profile = ext_format_profile_get((unsigned)version);
    if (!profile || !profile->enabled) {
        fprintf(stderr, "%s: formatting not yet implemented; no changes made\n", name);
        return 1;
    }
    vblk_t *dev = vblk_open(target);
    if (!dev) {
        fprintf(stderr, "mkfs.ext2: unknown device %s (use -i <img> %s first)\n", target, target);
        return 1;
    }
    uint64_t len = vblk_size_bytes(dev);
    if (!len) { fprintf(stderr, "mkfs.ext2: cannot determine size for %s\n", target); return 1; }

    app_printf("mkfs.ext2: formatting %s (size=%" PRIu64 " bytes)%s%s\n",
           target, len, label ? " label=" : "", label ? label : "");
    int rc = mkfs_ext_core(dev, len, label ? label : "", (unsigned)version);
    if (rc != 0) { fprintf(stderr, "mkfs.ext2: failed (rc=%d)\n", rc); return 1; }
    if (!vblk_flush(dev)) { fprintf(stderr, "mkfs.ext2: flush failed\n"); return 1; }
    app_printf("mkfs.ext2: done\n");
    return 0;
}


int cmd_mkfs_ext2(int argc, char **argv) { return mkfs_command(argc, argv, "mkfs.ext2", 2); }
int cmd_mkfs_ext3(int argc, char **argv) { return mkfs_command(argc, argv, "mkfs.ext3", 3); }
int cmd_mkfs_ext4(int argc, char **argv) { return mkfs_command(argc, argv, "mkfs.ext4", 4); }
