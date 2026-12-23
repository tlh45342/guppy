# EXT-family implementation roadmap
2026-12-22

Early CLI commands must parse and validate, then refuse unsupported formatting before any write. Never substitute EXT2 for EXT3/4. CLI and REPL share the implementation. Native formatter; Linux tools are independent test oracles only.

## Ordered work
- EXT-CLI-01: Register mkfs.ext3 and mkfs.ext4, CLI and REPL.
- EXT-CLI-02: Common argument parser/help, invalid argument tests.
- EXT-CLI-03: Common formatter configuration and feature profiles.
- EXT-CLI-04: Device validation and no-write refusal tests.
- EXT-BASE-01: Finish first-data-block addressing audit, allocation/free/truncate across groups.
- EXT-BASE-02: Reconcile counters and independently check with e2fsck.
- EXT-BASE-03: Finish feature/state policy and enforce write restrictions on all mutation paths.
- EXT-BASE-04: Shared metadata access, group-aware inode lookup and inode sizes.
- EXT-BASE-05: Shared formatter refactor with EXT2 regression.
- EXT-BASE-06: Traditional mapping read/write/truncate/delete, sparse and triple indirect tests.
- EXT3-01: Journal layout and reserved inode.
- EXT3-02: Journal allocation and counters.
- EXT3-03: Initialize JBD journal superblock.
- EXT3-04: Activate native mkfs.ext3 after independent e2fsck and Linux mount acceptance.
- EXT3-05: Clean EXT3 read-only access and payload hashes.
- EXT3-06: EXT3 checker and journal validation.
- EXT3-07: Journal transaction writing.
- EXT3-08: Interrupted transactions and recovery.
- EXT4-01: Extent headers and leaves.
- EXT4-02: Extent index trees and fragmented files.
- EXT4-03: Sparse/unwritten extents.
- EXT4-04: Modern inode layouts.
- EXT4-05: Extended group descriptors and 64-bit addressing.
- EXT4-06: JBD2 clean journal.
- EXT4-07: CRC32C metadata verification.
- EXT4-08: Extent allocation/writing.
- EXT4-09: Activate restricted native mkfs.ext4 after independent acceptance.
- EXT4-10: Extent split/merge/truncate.
- EXT4-11: Modern feature expansion, one feature at a time.
- EXT4-12: Journal recovery and crash consistency.

Existing TODO IDs remain stable; EXT3/EXT4 numbers in this document are roadmap-local sequence numbers, not replacements for existing TODO IDs. Existing EXT2 long tests remain outstanding. Run independent Linux-created and Guppy-created fixtures, e2fsck -fn, payload SHA256, counter checks, rejection image hashes, failure injection and regression at each applicable gate. Do not enable general writable mounts until all mutation paths are safe. Format activation does not imply writable mount support. Use disposable images only. Long tests requiring X: wait for reconnection.

## Verified baseline
First-data-block correction: build and Linux-created 32 MiB EXT2 mkdir/e2fsck passed at 1024, 2048, 4096 bytes, 128-byte inodes, default features (0x38,2,3). Feature gate 11 cases / 22 refusals passed with unchanged hashes. PID 110772 exit 0, 29.76s. This does not establish general write safety or close allocation accounting. Prior 1 KiB resize inode corruption resolved in this fixture.
