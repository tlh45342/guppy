#pragma once
#include "vblk.h"
typedef struct {
    unsigned version;
    uint32_t block_size, inode_size;
    uint32_t compat, incompat, ro_compat;
    bool enabled;
} ext_format_profile;
const ext_format_profile *ext_format_profile_get(unsigned version);
int mkfs_ext_core(vblk_t *dev, uint64_t bytes, const char *label, unsigned version);
