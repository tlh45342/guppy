# EXT-SAFE-01 — Feature negotiation audit
2026-12-22

Source audit: fs_probe.c identifies magic only; retain as identification, not authorization.
ext2.c ext2_load_meta (line 344) is shared by core read/write/create/unlink/truncate/mkdir/mknod/symlink/readlink operations. Gate here before metadata traversal; distinguish read and write intent.
vfs_ext2.c ext2_read_layout (86), ext2_mount (911), direct chmod/chown helpers (250/265), buffered write/close (368), create/truncate/unlink/symlink/mkdir/mknod require consistent policy. Mount must reject unsupported layouts before root fallback. Audit VFS read-only enforcement before allowing read-only mounts.
cmd_fsck_ext2.c ext2_fsck_phase1 reads its own superblock and assumes 32-byte group descriptors and traditional inode block maps. Gate independently before allocating or traversing metadata. Sparse-super backup accounting exists but does not establish general feature support.
mkfs_ext2_core deliberately creates zero feature masks; formatting is a separate destructive operation, not authorization to modify an existing filesystem.

## Proposed common policy
Decode little-endian revision, state, feature_compat/incompat/ro_compat at offsets 76,58,92,96,100. Validate geometry and revision before interpretation. Use explicit per-operation allowlists, not magic alone.
Outcomes: supported RW, supported RO, recovery required, unsupported. Initially reject any feature combination not proven safe for the requested operation. Do not silently downgrade unless all VFS mutation paths enforce RO.
RECOVER (incompat 0x4) and external journal (0x8) must not be interpreted as ordinary EXT2. Clean HAS_JOURNAL (compat 0x4) needs separate acceptance. EXTENTS (incompat 0x40), 64BIT (0x80), META_BG (0x10), FLEX_BG (0x200), inline data (0x8000), encryption (0x10000), BIGALLOC (ro_compat 0x200), metadata checksums (0x400) require explicit implementation/validation. Unknown incompat and unknown layout-affecting RO features fail closed. Audit sparse_super, large_file, filetype, ext_attr, resize_inode and dir_index individually; do not break existing Linux EXT2 fixtures by blindly requiring zero masks.
Per-inode flags and unsupported inode sizes also need checks; superblock negotiation is necessary but not sufficient.

## EXT-SAFE-02 acceptance
Generate disposable small images, patch one feature/state at a time, verify mount/core/check rejection or supported behavior, compare whole-image SHA256 before/after rejected operations. Test normal Guppy and Linux-created EXT2 controls. Test direct chmod/chown and buffered write paths. No physical disk or recovery image access. Record exact masks and diagnostics. No implementation or runtime acceptance claimed by this audit.
