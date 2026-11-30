# Guppy Command Reference

Version 0.0.48, build 55 documentation checkpoint.

All 63 registered command names, including aliases. Syntax follows the command registry, not an exhaustive option specification. Run help for the installed build.

## Safety and namespaces

**May write** identifies commands that can modify host files, guest files or images. Work on copies of valuable images. Host and guest paths are distinct; local: explicitly selects host paths where supported. Explicit -o rw enables experimental SVFS file creation, writing, truncation and mkdir on a clean filesystem with exclusive mounted access.

## Alphabetical index

[`ar`](#ar), [`blkcat`](#blkcat), [`blkstat`](#blkstat), [`bread`](#bread), [`cat`](#cat), [`cd`](#cd), [`chmod`](#chmod), [`cp`](#cp), [`create`](#create), [`date`](#date), [`dd`](#dd), [`debug`](#debug), [`diskq`](#diskq), [`do`](#do), [`dpkg-deb`](#dpkg-deb), [`echo`](#echo), [`exit`](#exit), [`format`](#format), [`fsck.ext2`](#fsckext2), [`fsck.svfs`](#fscksvfs), [`gpt`](#gpt), [`help`](#help), [`hexdump`](#hexdump), [`icat`](#icat), [`icheck`](#icheck), [`istat`](#istat), [`lcat`](#lcat), [`lcd`](#lcd), [`lcp`](#lcp), [`lget`](#lget), [`lls`](#lls), [`ln`](#ln), [`logfile`](#logfile), [`lpwd`](#lpwd), [`ls`](#ls), [`mbr`](#mbr), [`mkdir`](#mkdir), [`mkfs.ext2`](#mkfsext2), [`mkfs.fat`](#mkfsfat), [`mkfs.ntfs`](#mkfsntfs), [`mkfs.svfs`](#mkfssvfs), [`mkfs_vfat`](#mkfs_vfat), [`mknod`](#mknod), [`mount`](#mount), [`ncheck`](#ncheck), [`part`](#part), [`parted`](#parted), [`partscan`](#partscan), [`passwd`](#passwd), [`pkg`](#pkg), [`pwd`](#pwd), [`quit`](#quit), [`readlink`](#readlink), [`rm`](#rm), [`sha256`](#sha256), [`stat`](#stat), [`tar`](#tar), [`umount`](#umount), [`use`](#use), [`useradd`](#useradd), [`version`](#version), [`write`](#write), [`xz`](#xz)

## Session and scripting

### help

```text
help
```

list commands

### version

```text
displays version information
```

### do

```text
do <scriptfile>
```

run commands from file

### echo

```text
echo [-n] words... [ >|>> /path ]
```

**May write.**

### date

```text
date
```

print host local date/time

### exit

```text
exit
```

quit REPL

### quit

```text
quit
```

quit REPL

Alias for exit.

## Disk images and devices

### create

```text
create [-f raw|vdi] <img> <size> [--mbr] [--sparse]
```

**May write.**

### use

```text
use -i <image> <dev> | use
```

map/list devices (/dev/a, /dev/b, ...)

### diskq

```text
diskq <image>
```

read-only container/partition sanity report

## Raw block operations

### bread

```text
bread <device> <lba> [count]
```

hex dump logical block(s)

### dd

```text
dd if=PATH of=PATH [bs=N] [count=N] [skip=N] [seek=N] [conv=sync,notrunc]
```

**May write.**

Bounded host/device transfers; ordinary VFS files unsupported. Mounted backing devices protected.

### write

```text
write <dev> <local-file> [offset]
```

**May write.**

raw host file -> device/partition

## Partitions

### gpt

```text
gpt <init|add|print> <img|/dev/X> ...
```

**May write.**

### mbr

```text
mbr install <device> <boot-file>
```

**May write.**

install <=446-byte bootstrap; preserve partition table

### part

```text
part add <img|/dev/X> --index N --type 0x0C --start 1MiB --size 32MiB
```

**May write.**

### parted

```text
parted -l <img|/dev/X>
```

print partition table (MBR/GPT)

### partscan

```text
Scan GPT and register /dev/<base>N vblks
```

## Filesystems

### format

```text
format <img|/dev/X> --fat32 --label NAME
```

**May write.**

### mkfs.ext2

```text
mkfs.ext2 <dev> [--label NAME]
```

**May write.**

### mkfs.fat

```text
Format /dev/* as FAT12/16/32
```

**May write.**

### mkfs_vfat

```text
Format /dev/* as FAT (VFAT defaults)
```

**May write.**

### mkfs.ntfs

```text
Write minimal NTFS boot sector (probe-only)
```

**May write.**

Experimental formatter seeds boot sectors and core MFT metadata; mounting not implemented.

### mkfs.svfs

```text
mkfs.svfs <dev> [--blocks N]
```

**May write.**

Historical V5 layout; default uses device capacity. --blocks 4000 preserves the trailing area of a 4872-block RK05 image.

### mount

```text
mount [-t fstype] [-o opts] <dev> <mp>
```

SVFS requires explicit -t svfs; defaults to read-only, with experimental -o rw on clean filesystems. ISO9660 is read-only. NTFS and FAT mounting are incomplete.

### umount

```text
umount <mountpoint>
```

## Verification

### fsck.ext2

```text
fsck.ext2 <dev>
```

read-only geometry/bitmap check

Read-only geometry and bitmap checks. No repair.

### fsck.svfs

```text
fsck.svfs [-n] [-v] <device>
```

Read-only even without -n; -v adds detail. No repair.

## Forensics (SVFS)

### istat

```text
istat <device> <inode-number> (SVFS)
```

Inspect inode metadata and block pointers.

### blkstat

```text
blkstat <device> <block>
```

Inspect block allocation and ownership.

### icheck

```text
icheck <device> <block>
```

Find inodes referencing a block.

### blkcat

```text
blkcat [-x] <device> <block>
```

Extract block contents; -x selects hex.

### icat

```text
icat [-x] <device> <inode-number>
```

Extract inode contents; -x selects hex.

### ncheck

```text
ncheck <device> [inode-number]
```

Find reachable pathnames; corruption can make traversal incomplete.

## Guest files

### cd

```text
cd [path]  (cd / if omitted; supports .., ., and cd -)
```

### pwd

```text
pwd
```

print current directory and backing mount

### ls

```text
ls [-l] [-a] [path]
```

list files or mounts at '/'

### cat

```text
cat <path> [path...]
```

### cp

```text
cp <src> <dst>
```

**May write.**

copy VFS file

### mkdir

```text
mkdir <path>
```

**May write.**

### rm

```text
rm <path> [path...]
```

**May write.**

remove VFS regular file(s)

### ln

```text
ln -s <target> <link>
```

**May write.**

create VFS symbolic link

### readlink

```text
readlink <path>
```

print VFS symbolic-link target

### mknod

```text
mknod <path> <c|b> <major> <minor>
```

**May write.**

create VFS device node

Creates guest device nodes on supported writable filesystems.

## Metadata

### chmod

```text
chmod <octal-mode> <path>
```

**May write.**

change VFS permission bits

### stat

```text
stat file/device
```

### sha256

```text
sha256 <path> [path...]
```

SHA-256 of VFS file(s)

### hexdump

```text
hexdump [-n bytes] [-s offset] <path>
```

## Host files

### lcd

```text
lcd <directory>
```

change host working directory

Changes host cwd independently of guest cd.

### lpwd

```text
lpwd
```

print host working directory

Reports host cwd.

### lls

```text
local listing
```

List host files.

### lcat

```text
local cat
```

Print host file contents.

### lcp

```text
lcp <local-src> <vfs-dst>
```

**May write.**

copy host/local file into mounted VFS

### lget

```text
lget <vfs-src> <local-dst>
```

**May write.**

copy mounted VFS file to host/local

## Archives

### ar

```text
ar -q ARCHIVE.a FILE [FILE ...]
```

**May write.**

create host ar archive

### tar

```text
tar -cf ARCHIVE.tar DIRECTORY
```

**May write.**

create host TAR archive

### xz

```text
xz INPUT OUTPUT.xz
```

**May write.**

compress host file

## Packages and accounts

### dpkg-deb

```text
dpkg-deb --build STAGING OUTPUT.deb [--xz]
```

**May write.**

### pkg

```text
pkg repo|lookup|plan|status|install
```

**May write.**

Debian package tools

Offline package operations; maintainer scripts are not executed.

### useradd

```text
useradd -R <root> [options] <name>
```

**May write.**

offline account creation

### passwd

```text
passwd -R <root> <name> <password> | --hash <crypt-hash>
```

**May write.**

## Diagnostics

### debug

```text
debug [iso|vfs|all] [on|off|toggle]
```

### logfile

```text
logfile [off|-a <file>|<file>]
```

**May write.**

session/test log

## Examples

Read-only SVFS inspection on a working copy:

```text
use -i rk05.dsk /dev/a
fsck.svfs -n -v /dev/a
istat /dev/a 1
mount -t svfs -o ro /dev/a /
ls -la /
umount /
```

Install a boot block on a disposable unmounted image (writes data):

```text
use -i rk05.dsk /dev/a
dd if=local:boot.bin of=/dev/a bs=512 count=1 conv=sync
```

## Related documentation

- [Filesystems](FILESYSTEMS.md)
- [Virtual disks](VDISK.md)
- [Offline system construction](OFFLINE-SYSTEM.md)
- [SVFS](SVFS.md)
- [Forensic case study](UNIX-V5-RK05-FORENSICS.md)
