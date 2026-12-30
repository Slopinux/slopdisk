# slopdisk

An installation by hand, as root:

```
slopdisk check TEMPLATE vda
slopdisk write TEMPLATE vda
mount -t ext4 /dev/vda2 /mnt
slopdisk grow /mnt
```

The exit status is 0 for success, 1 if something was refused or failed, 2 for wrong usage, and 3 if `write` failed
after the disk may have been changed. A failure is one line on standard error. There are no options, environment variables or configuration files.

## DISK

The kernel's name of a whole disk, such as `vda`: a small letter, then small letters and digits, at most
31 characters. slopdisk never chooses a disk. The disk must

- be in `/sys/block`, so a partition such as `vda1` is refused, and `/dev/DISK` must be that device and
  no symbolic link;
- not be in use: it is opened with `O_EXCL`, which the kernel refuses if the disk or a partition of
  it is mounted;
- have sectors of 512 bytes and not be read-only;
- be at least as large as the template, and at most 2199023255040 bytes (one sector less than 2 TiB). A
  larger disk is refused, because its partition table could not describe all of it;
- be empty: every byte is read and must be zero. On a terminal the progress is shown on standard error.

## TEMPLATE

The start of a disk, as a regular file and no symbolic link: whole sectors of 512 bytes, more than 4096
bytes, at most 4 GiB. It has an MBR with exactly two partitions. Partition 2 comes after partition 1, is of
type `0x83` and ends where the file ends. slopdisk does not look into the partitions.

## Commands

`check` prints `vda is empty: 8589934592 bytes (8192 MiB)`.

`write` does all checks again and keeps the disk open until the end, so the checked disk is the written one:

1. It writes everything but the first 4096 bytes, calls `fsync`, drops the kernel's cache, reads the bytes
   back from the disk and compares them.
2. It does the same with the first 4096 bytes. They have the partition table, in which partition 2 now ends
   where the disk ends. The disk identifier in it (bytes 440 to 443) is random and not the one of the template, so
   that Linux can tell two such disks apart by `PARTUUID`. slopdisk changes nothing in the partitions: whoever
   names the disk in a boot entry has to read the identifier from the disk.
3. The kernel reads the partition table.

Then it prints `vda is written and compared: 8589934592 bytes (8192 MiB)`. If it is interrupted or fails
in step 1, the disk has no partition table. Every failure of `write` ends with one of these:

- `; the disk was not changed`
- `; the disk may have been changed`: the disk is not usable. It is also not empty any more, so slopdisk
  refuses it until somebody has erased it with another tool.
- `; the disk was written completely`: only the message on standard output failed.

`grow` prints nothing. DIR must be where an ext4 with blocks of 4096 bytes is mounted, not a directory in it
or a symbolic link.
The kernel does the work and may be using the file system meanwhile. If the size is right already, nothing
happens. It never shrinks a file system.

`flush` prints nothing. It refuses a disk in use: the data of a mounted file system would stay in memory.
Use it after `umount`, before the disk is mounted again to check it.

## Limits

- Only an MBR, no GPT, so no disk of 2 TiB or more, and only 512-byte sectors.
- The identifiers of the file systems are those of the template, the same on every disk.
- Between `check` and `write` somebody else may change the disk. `write` notices that.
