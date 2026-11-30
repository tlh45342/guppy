# SVFS ? UNIX V5 compatibility contract

Supersedes the custom bitmap draft. Gold standard:
J:\pdp11\unix_v5_rk.dsk; see UNIX-V5-RK05.md for hash and observations.
No custom magic, bitmap, version field or reserved inode 1.
All reference-image access must be read-only.

## Confirmed read-side format
512-byte blocks; boot block 0; superblock 1; inode table starts at 2.
Superblock offsets (16-bit little endian): 0 inode-table block count,
2 filesystem size, 4 free stack count, 6 array of 100 block numbers,
206 inode cache count, 208 array of 100 inode numbers.
Offsets 408 onward are not required by the initial reader.
Require positive inode-table size, data start < filesystem size,
filesystem size <= attached device size, and cache counts <= 100.
No automatic positive identification from magic; explicit mount type
and root inode/directory structural validation required.
Reference geometry: 80 inode blocks, 4000 filesystem blocks, 4872
physical blocks. Never treat the extra 872 blocks as filesystem space.

Inode n (1-based): block 2+(n-1)/16, offset ((n-1)%16)*32.
Offsets: mode word 0; link count byte 2; uid 3; gid 4; size high byte
5; size low word 6; eight address words at 8; timestamps at 24 and 28.
Timestamp words appear high-word-first; source confirmation pending.
Mode allocation bit 0100000; type mask 060000; directory 040000;
large-file flag 010000. Small files use eight direct block pointers.
Reference inode 4 confirms first-level indirect mapping for large files.
Root inode 1. Directory records: little-endian inode word and 14 name
bytes; zero inode means unused. Honor logical directory size, not slack.
Reject pointers outside data region; zero denotes absent block.
Do not interpret device inode addresses as data blocks.

## Pending authoritative V5 source verification
Related V6 source is supplementary, not normative:
https://www.tuhs.org/cgi-bin/utree.pl?file=V6%2Fusr%2Fsys%2Fken%2Falloc.c
https://www.tuhs.org/cgi-bin/utree.pl?file=V6%2Fusr%2Fsource%2Fs2%2Fmkfs.c
Exact V5 large-file double-indirect boundary, sparse semantics, device
encoding, timestamp encoding, superblock tail and allocator behavior
must be verified before enabling writes. Free inode cache is advisory;
validate candidate inode allocation state, and do not infer total free
inodes from cache count. No formatter or allocation until cleared.

## Acceptance gates
Read-only decoder: reproduce root inode 1, size 192 and first block
3557; list exactly the logical directory entries; read small and large
files; reject malformed geometry and pointers. Compare image SHA256
before and after. VFS mount must reject writes even if rw requested.
Writer: disposable images only, preserve boot block and filesystem
bounds; validate free lists and independently mount under original V5.
Default formatter uses full device capacity; optional --blocks 4000 reserves the historical RK05 swap tail. Default RK05 inode table: 80 blocks.



## V5 addressing source confirmation
Research-V5 usr/sys/ken/subr.c, bmap():
https://raw.githubusercontent.com/dspinellis/unix-history-repo/Research-V5/usr/sys/ken/subr.c
V5 uses eight single-indirect slots in large files, with 256 addresses
per slot. Logical blocks 0..2047 are valid, for a maximum 1 MiB file.
There is no double indirect addressing in V5. The previous pending
double-indirect question is resolved; do not use the V6 algorithm.
