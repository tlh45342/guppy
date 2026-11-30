# UNIX V5 RK05 reference image inspection

Source: J:\pdp11\unix_v5_rk.dsk (read-only inspection).
SHA256: e7e5e5834590ca55907098bcfb63e0877e06e1a9f3a3b7303ff7a9b701e8e646

## Observed geometry
Physical image 2494464 bytes, 4872 sectors of 512 bytes.
Block 0 contains bootstrap code. Block 1 contains the superblock.
Superblock words at offsets 0 and 2 are 80 and 4000 respectively.
Inode table occupies blocks 2 through 81, 1280 slots of 32 bytes.
Data region is blocks 82 through 3999; remaining physical sectors
are outside the declared filesystem.

## Superblock decoding
Offsets 0: inode table block count (16 bits); 2: filesystem block count;
4: free-block stack count (2 observed); 6: 100 16-bit free-block slots.
Offset 206: free-inode cache count (75 observed); 208: 100 inode slots.
The active free-block stack was traversed by popping entries and
refilling from the popped block when empty. 401 distinct free blocks
were found, all in range, ending at a zero sentinel.
The inode cache contains repeated entries in this image; it is not
a reliable authoritative count of free inodes. 547 inode slots have
the allocation bit set. Further consistency checking is warranted.

## Inode decoding
32 bytes: mode at 0 (16 bits), link count at 2, uid at 3, gid at 4,
high size byte at 5, low size word at 6, eight 16-bit addresses at 8,
two 32-bit timestamps at 24 and 28 (observed high word first).
Mode 0100000 is the allocation bit; 0040000 directory;
0010000 large-file flag. Small files use direct addresses.
Inode 4 has mode 0110755, size 7308, first address 100.
Block 100 contains pointers 85 through 99, confirming indirect mapping.
Exact large-file boundary and double-indirect rules require source review.

## Root directory
Root inode 1: mode 0140755, links 11, uid 3, gid 1, size 192,
first direct block 3557. Directory entries are 16 bytes: 16-bit
inode and 14-byte name. Both dot entries point to inode 1.
Other observed entries: bin, dev, etc, lib, mnt, tmp, usr, unix,
home, h2, home32. One nonzero entry beyond logical directory size
was observed in the raw block scan; readers must honor inode size.

## Comparison and recommendation
The proposed custom SVFS v1 is not V5 compatible: it uses a magic,
64-byte inodes, root inode 2, bitmaps and low-word-first timestamps.
Do not silently change that draft or claim historical compatibility.
Consider a distinct unixv5 driver if historical image interoperability
is desired, or explicitly choose V5 as the new target before coding.
Research original V5 kernel and mkfs sources for exact mode flags,
free-list initialization, timestamp encoding, large-file addressing,
special devices and superblock tail fields before a compatible writer.
