# slopdisk decisions

Decisions that apply only to slopdisk. Whole-system decisions are in
[DECISIONS.md](https://github.com/Slopinux/slopinux/blob/main/docs/DECISIONS.md) of the main repository.

## slopdisk-001: a template that the kernel grows, no mkfs

- **Date:** 2026-12-28. **Status:** the owner (ZBager) decided that it has its own repository; the rest is
  proposed for review ([slopinux#580](https://github.com/Slopinux/slopinux/issues/580), D-284 there).
- **Problem:** the installer could only fill a disk of exactly 321 MiB. Slopinux has no program that makes a
  partition table, a FAT or an ext4.
- **Choice:** a program of its own writes a prepared template with a small ext4 in the last partition. That
  partition gets the rest of the disk, and the kernel grows the mounted ext4 with `EXT4_IOC_RESIZE_FS`.
- **Why:** the kernel owns the format of ext4 and does the difficult part. An own `mkfs.ext4` would be much
  more code, and a mistake in it could lose data much later.

## slopdisk-002: the partition table is written after everything else was compared

- **Date:** 2026-12-28. **Status:** implemented.
- **Problem:** a disk on which `slopdisk write` was interrupted must not look like a finished one.
- **Choice:** the first 4096 bytes are written only when the rest has been written, synced, read back and
  compared. Then they are read back too. 4096 bytes are one page, so the second write does not touch the
  rest.
- **Why:** a partition table on the disk then means that everything behind it was right.
- **Limit:** this covers only `slopdisk write`. The installer puts the packages on the disk after that. If it is
  stopped there, the disk has a valid partition table and a boot loader, but no programs.

## slopdisk-003: a disk that an MBR cannot describe is refused

- **Date:** 2026-12-28. **Status:** implemented.
- **Options:** use only the first 2 TiB, or refuse.
- **Choice:** refuse, with both sizes in the message.
- **Why:** a silently unused part of a disk would be a surprise. GPT is the real solution and can come later.

## slopdisk-004: every disk gets a random identifier

- **Date:** 2026-12-30. **Status:** proposed for review.
- **Problem:** Linux finds a root file system without an initramfs by `PARTUUID`, which for an MBR comes from four
  bytes of it. All disks from one template had the same, so a computer with two of them could start the wrong one.
- **Choice:** `write` puts four random bytes there. The first one is never 0, because 0 means that there is none. The boot
  entry is a file in partition 1, and slopdisk still does not look into the partitions. So `slopinstall` reads the
  identifier from the disk and writes the entry.
- **Also:** status 3 says that the disk may have been changed. The installer has to know that without reading the
  message, and then it needs no `check` before `write`, which would read the whole disk twice.
