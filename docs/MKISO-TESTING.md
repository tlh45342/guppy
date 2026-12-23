# Guppy mkiso — Development acceptance record

Date: 2026-12-22
Scope: image-file creation only; Windows x64 development build.

## Verified results

| Stage | Evidence |
| --- | --- |
| ISO-02 | Recursive tree, 81 files, independent directory parser, VFS-source round trip |
| ISO-03 | Volume label, deterministic timestamps, source timestamp option, overwrite refusal |
| ISO-04 | Rock Ridge PX/NM/CE/SL/TF; independent xorriso extraction and symbolic-link inspection |
| ISO-05 | El Torito BIOS catalog, named catalog, nested boot image, actual QEMU BIOS execution |
| ISO-06 | EFI FAT12 boot fixture, independent catalog inspection, actual QEMU UEFI execution; dual BIOS/UEFI optical boot |
| ISO-07 | Joliet supplementary descriptor, independent extraction, BMP Unicode filenames (café.txt, 日本.txt, Ωmega.txt) verified by independent parser |
| ISO-08 | 5 GiB multi-extent file, both primary and Joliet extent records, independent xorriso extraction through Rock Ridge and Joliet, matching SHA-256 |
| ISO-09A/B | MBR EFI partition mapping, actual QEMU UEFI hard disk boot, separate dual BIOS/UEFI optical regression |

## Large-file acceptance

Fixture: X:\guppy-tests\iso-large-5sug5oss
Payload: 5,368,709,120 bytes.
SHA-256: a8ec12581514f6f086a0030d385bfa45d086f6fd8f911e431a45d48b3488279a
Extent lengths: 4,294,965,248 and 1,073,743,872 bytes.
Primary and supplementary records had matching identifiers within each extent chain, contiguous LBAs, continuation flag on first record only.
Independent xorriso 1.5.6 extraction passed in both namespace modes.
Process 110788: exit 0, 2088.52 seconds.

## Hybrid acceptance

Fixture: X:\guppy-tests\efi-run-rj6lazdk
Command option: --hybrid-efi -e EFI.IMG
MBR signature 55AA, partition type EF, start LBA equals ISO extent LBA times four, length 2880 512-byte sectors.
El Torito catalog LBA 21, EFI image LBA 23.
QEMU q35 with EDK II firmware, raw IDE disk presentation, executed fixture marker GUPPY_UEFI_BOOT_OK and returned debug-exit code 33.
Separate dual optical ISO booted under both BIOS and UEFI.
Process 114944: exit 0, 32.58 seconds.

## Reproduction and limitations

Development scripts under build/: test-iso-tree.py, test-iso-accept.py, test-iso-sl-external.py, test-iso-tf.py, test-iso-qemu.py, test-iso-dual.py, test-iso-joliet.py, test-iso-unicode.py, test-iso-large.py, test-iso-hybrid.py, test-iso-efi-run.py, efi-fixture.py.
Independent xorriso runs through WSL Ubuntu using X:\guppy-tests\iso-accept.sh.
Scripts are development fixtures, not yet a fully portable permanent regression suite. Hybrid test uses a disposable writable QEMU image. No physical disk writing or recovery-image modification is authorized.
Remaining: legacy BIOS disk bootstrap, GPT hybrid layout, same hybrid image optical/disk cross-mode acceptance, Guppy multi-extent reader verification, POSIX/macOS portability, Unicode independent extraction, malformed inputs, permanent regression consolidation and command help. ISO-10 remains open.
No claim of real-hardware boot, Secure Boot, or complete mkisofs compatibility.

## ISO-10 cross-mode acceptance
Process 102588: exit 0, 21.82 seconds. Same hybrid image booted as optical media; SHA-256 unchanged. Existing output, duplicate, missing source, invalid name, DOS device and valid retry regression passed.

ISO-10B: Guppy VFS multi-extent reader reports one 5368709120-byte file; internal SHA256 and certutil extracted-file SHA256 match original. Process 116876 exit 0, 2089.99 seconds. Bulk-read optimization follows; malformed and noncontiguous chains remain to test.
ISO-10C: Bulk reader passed 5 GiB internal and independent extraction SHA256. Process 113788 exit 0, 715.00 seconds versus 2089.99 seconds baseline; 2.92x speedup.
ISO-10D: Process 112524 exit 0, 14.74 seconds. Noncontiguous extent payload, malformed identifier rejection, 81-file VFS round trip and failure regression passed.
ISO-10E: Permanent generated tests integrated into tests/Makefile; PID 6264 exit 0, 7.50 seconds, no X drive. Full suite and POSIX execution not yet verified.
