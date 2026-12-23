# Guppy TODO

Last reviewed: 2026-12-22

This is the working development queue, not a release history. Keep detailed
designs in docs/ and record released changes in changelog.md.

## Conventions

- P0: data integrity and safety; P1: active work; P2: planned; P3: exploratory.
- Checked tasks have verified evidence for the stated scope.
- Keep stable task IDs. Record test results and limitations before closing tasks.
- Read this file before selecting a sprint; update it after implementation and tests.
- Use disposable images for destructive tests. Never modify recovery originals.

## EXT family — P0/P1

- [ ] EXT-SAFE-01: Audit feature negotiation on every mount/write/check path.
- [ ] EXT-SAFE-02: Reject unsupported features and dirty journals; test refusal.
- [x] EXT2-01: Reproduce OX extraction truncation at 12 direct blocks.
- [x] EXT2-02A/B: Shared direct/single/double/triple-indirect read resolver.
- [x] EXT2-02C-1K: Verify 128 MiB triple-indirect read against Linux fixture.
- [ ] EXT2-02C-2K: Confirm 640 MiB triple-indirect fixture and extraction.
- [ ] EXT2-02C-4K: Verify 5 GiB triple-indirect read and 64-bit size handling.
- [ ] EXT2-02D: Sparse files, invalid pointers, short reads and failure tests.
- [ ] EXT2-03: Triple-indirect writes, truncation and deletion.
- [ ] EXT2-04: Reconcile superblock/group/bitmap allocation counters; verify with e2fsck.
- [ ] EXT2-05: Audit group-aware inode lookup, positioned reads and i_blocks reporting.
- [ ] EXT2-06: Remove directory-cache fallback after persistent lookup verification.
- [ ] EXT-ARCH-01: Common feature-driven EXT context and metadata access.
- [ ] EXT-ARCH-02: Modularize allocation, block mapping, directories and checksums.

## ISO image creation — P1

Scope: create ISO image files only; no physical optical or disk writer.

- [x] ISO-01: Integrate native mkiso writer.
- [x] ISO-02: Recursive host/VFS tree, streaming and basic overwrite refusal.
- [x] ISO-03: Volume labels and deterministic/source timestamps.
- [x] ISO-04A/B/C: Rock Ridge PX, NM and CE initial acceptance.
- [x] ISO-04D/E: Symbolic links and timestamp regression.
- [x] ISO-04F/G: Independent xorriso extraction and acceptance corrections.
- [x] ISO-05A: BIOS El Torito catalog and checksum validation.
- [x] ISO-05B: QEMU BIOS execution (GUPPY_EL_TORITO_BOOT_OK).
- [x] ISO-05C: Nested boot image, load size and segment; QEMU verified.
- [x] ISO-05D: Root named catalog extraction with/without RR, collision refusal, repeat QEMU boot.
- [x] ISO-06A: EFI platform boot entry and FAT boot image; independent firmware test.
- [x] ISO-06B: Combined BIOS/UEFI boot catalog and boot tests.
- [x] ISO-07: Joliet Unicode names.
- [x] ISO-08: Multi-extent large files.
- [x] ISO-09: Hybrid ISO file layout.
- [ ] ISO-10: Final interoperability and failure tests.
- [ ] ISO-HARD-01: POSIX/macOS compilation and timestamp portability.
- [ ] ISO-HARD-02: 255-byte names, long symlink targets and symlink timestamps.
- [ ] ISO-HARD-03: Nested catalog paths, option validation, output path safety and short reads.
- [ ] ISO-HARD-04: Consolidate portable permanent regressions and command help.
- [ ] ISO-HARD-05: Evaluate shared standalone/Guppy writer and license documentation.

## EXT3/EXT4 — P2

See [EXT-family implementation roadmap](docs/EXT-FAMILY-ROADMAP.md).

- [ ] EXT-CLI-01 through EXT-CLI-04: Early safe formatter commands and shared configuration.
- [ ] EXT-BASE-01 through EXT-BASE-06: Common engine acceptance gates.

- [ ] EXT3-01: Clean journal creation.
- [ ] EXT4-01: Extent reading and mixed inode mapping.
- [ ] EXT4-02: Modern inode/group layouts.
- [ ] EXT4-03: Metadata checksum verification.
- [ ] EXT4-04: Restricted formatting presets.
- [ ] EXT4-05: Extent writing.
- [ ] EXT-JOURNAL-01: Journal recovery and crash consistency.

## NTFS — P2

See [NTFS roadmap](docs/NTFS-ROADMAP.md) for detailed sequencing.

- [ ] NTFS-01: Resume independent formatter and MFT bitmap validation.
- [ ] NTFS-02: Expand fragmented-file and corruption tests.
- [ ] NTFS-03: Extend read-only checker and interoperability.
- [ ] NTFS-04: Evaluate write support only after read-only acceptance.

## Virtual disks, partitions and VFS — P2

- [ ] DISK-01: Sparse VDI torture and external interoperability.
- [ ] DISK-02: Fixed VHD interoperability/hardening.
- [ ] DISK-04: QCOW2 read-only inspection, allocation validation, then sparse creation and safe writes; backing chains/snapshots deferred.
- [ ] DISK-03: Full VMDK before sparse VMDK.
- [ ] PART-01: GPT overlap rejection.
- [ ] PART-02: Complete or retire legacy mbr/part/format placeholders.
- [ ] VFS-01: Recursive cp -r.
- [ ] VFS-02: Device tree unregister before exposing removal.
- [ ] FAT-01: Audit FAT/VFAT mount and write capabilities for EFI images.
- [ ] PKG-01: Package dependency/order and offline Debian image workflow.

## Recovery and utilities — P3

- [ ] REC-01: Read-only Linux software RAID metadata discovery.
- [ ] REC-02: Read-only ReadyNAS reconstruction using disposable copies.
- [ ] UTIL-01: Evaluate rsync-style synchronization.

## Development infrastructure — P1/P2

- [ ] DEV-01: Integrate portable EXT and ISO tests into make check; separate long tests.
- [ ] DEV-02: Audit command registry help and error diagnostics.
- [ ] DEV-03: Verify Linux/macOS builds.
- [ ] DEV-04: Verify Debian package and development headers/libraries.
- [ ] DEV-05: Ignore generated test artifacts without deleting evidence.
- [ ] DEV-07 (Wednesday 2026-12-23): Unify release build identifiers. Debian packaging builds in an isolated checkout and increments its copied BUILD_NUMBER; Windows and CI can diverge. Allocate one release build ID and propagate it to all platform builds without resetting the counter. Verify embedded version and package metadata.
- [ ] DEV-06: Reconcile docs/PROJECT-STATUS.md with verified progress.

## Legacy deferred work — migrated 2026-12-22

All outstanding items from the former docs/FUTURE.md are incorporated above:

| Former limitation | Current tracking |
| --- | --- |
| EXT2 later inode groups | EXT2-05 |
| Triple-indirect addressing | Read implemented; EXT2-02C-2K/4K verification and EXT2-03 writes outstanding |
| Recursive VFS copy | VFS-01 |
| EXT2 directory-cache fallback | EXT2-06 |
| Legacy partition commands | PART-02 |
| GPT partition overlap | PART-01 |
| del_disk() unregister | VFS-02 |
| NTFS formatter scaffolding | NTFS-01 through NTFS-04; see detailed roadmap |
| Broader FAT/VFAT, NTFS and virtual disk support | FAT-01, NTFS and DISK queues |

These are deliberate limitations or deferred features, not necessarily defects
in supported workflows. The former document is retired; TODO.md is authoritative.

## References

- [Project status](docs/PROJECT-STATUS.md)
- [NTFS roadmap](docs/NTFS-ROADMAP.md)
- [Release history](docs/changelog.md)

## Current handoff

ISO-05D passed on 2026-12-22: xorriso extracted both named catalogs, collision
tests passed, nested 64 KiB boot image and original BIOS QEMU regressions passed.
ISO-06A passed xorriso and actual EDK II execution; BIOS regression passed. ISO-06B passed both firmware modes on the same ISO and standalone regressions. Next ISO sprint: ISO-07. EXT safety and allocation integrity remain P0;
large 2K/4K read results need confirmation. No global install or push implied.

2026-12-22: ISO-07 initial Joliet scope passed Windows BMP Unicode, independent ASCII Joliet extraction, overlength rejection and BIOS/UEFI regression. Remaining Unicode CLI/output, VFS and extended interoperability belong to ISO hardening. ISO-08A multi-extent implementation started; verification pending.

2026-12-22: ISO-08 passed 5 GiB multi-extent acceptance, both directory trees and xorriso Rock Ridge/Joliet extraction SHA256 a8ec12581514f6f086a0030d385bfa45d086f6fd8f911e431a45d48b3488279a. ISO-09A MBR EFI partition mapping started.

2026-12-22: ISO-09 EFI hybrid disk and same-image optical firmware acceptance passed. BIOS disk and GPT hybrid deferred. ISO-10 started.

- [ ] UTIL-02: Audit and support sha256 local: host-file streaming; add regression.

2026-12-22: EXT-BASE-01 multigroup 1/2/4 KiB and EXT-BASE-02 formatter accounting 16/144 MiB passed independent e2fsck checks. Next EXT-BASE-03 mutation feature safety. EXT3/4 format commands remain disabled pending native journal/extent acceptance. Release 0.0.49 Windows build 119; Linux package build completed in isolated tree. DEV-07 tracks build ID divergence.
