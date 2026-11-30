# SVFS version 1 ? proposed shared disk contract

Status: draft, requires agreement by Guppy and Blackjack PDP-11.
SVFS is a project-specific Unix-inspired filesystem, not binary-compatible
with historical System V or V7 filesystems.

## Encoding
All integers are unsigned little-endian, including 32-bit values (low
16-bit word first). No native C structure may be written directly to disk.
Block size is 512 bytes. Block numbers and inode numbers are 16-bit.
Zero block pointer means absent. Inode zero means unused directory entry.

## Layout
Block 0: reserved bootstrap, never modified by mkfs.
Block 1: superblock.
Blocks 2 through 33: inode table (default 32 blocks).
Blocks 34 onward: data area, including allocation bitmaps.
RK05 default: 4872 blocks. Maximum volume: 65535 blocks.
Inode size: 64 bytes, 256 inode slots by default.
Inode numbers are one-based; inode 1 reserved, inode 2 root.

## Superblock offsets
Offset | Size | Meaning
---|---|---
0 | 4 | ASCII SVFS
4 | 2 | version = 1
6 | 2 | block size = 512
8 | 2 | total blocks
10 | 2 | inode table start = 2
12 | 2 | inode table blocks
14 | 2 | inode count
16 | 2 | block bitmap start
18 | 2 | block bitmap length in blocks
20 | 2 | inode bitmap start
22 | 2 | inode bitmap length in blocks
24 | 2 | first allocatable data block
26 | 2 | root inode = 2
28 | 2 | free block count
30 | 2 | free inode count
32 | 480 | reserved, zero

## Allocation
Bitmaps use least significant bit first within each byte. Set means
allocated or unavailable. Block bitmap indexes absolute volume blocks;
inode bitmap indexes inode number minus one. Bits outside the volume
or inode table are set. Metadata and bootstrap blocks are allocated.
For RK05: block bitmap 34?35, inode bitmap 36, root directory block 37.
First allocatable data block is 37; root consumes that block.
Initial free blocks: 4834; initial free inodes: 254.

## Inode offsets
Offset | Size | Meaning
---|---|---
0 | 2 | Unix mode including file type
2 | 2 | link count
4 | 2 | uid
6 | 2 | gid
8 | 4 | byte size
12 | 4 | atime (Unix seconds)
16 | 4 | mtime (Unix seconds)
20 | 4 | ctime (Unix seconds)
24 | 24 | twelve direct 16-bit block pointers
48 | 2 | single indirect block pointer
50 | 2 | double indirect block pointer
52 | 12 | reserved, zero

Indirect blocks contain 256 little-endian 16-bit pointers.
Regular file mode type 0100000; directory 0040000.
Root mode 040755, uid/gid zero, links 2, size 32, direct[0] = 37
for default RK05. Unused inodes are zero. Reserved inode 1 has no content.
Timestamps may be zero for reproducible formatting.

## Directories
Fixed 16-byte entries: 16-bit inode number followed by 14 name bytes.
Names are case-sensitive, zero padded, no slash or embedded NUL.
A full 14-byte name has no terminator. Root starts with "." and "..",
both pointing to inode 2. Unused entries have inode zero.
Directory sizes are multiples of 16.

## Validation and formatter requirements
Reject unknown versions, inconsistent geometry, out-of-range pointers,
and overlapping metadata. Reject mounted or read-only targets.
Initialize all metadata and root directory; preserve block zero.
Free data blocks need not be zeroed. Flush before reporting success.
No journaling in v1. Future incompatible changes require a new version.
