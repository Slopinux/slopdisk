# slopdisk tests

Shared rules, deadlines and quality gates: [TESTING.md](https://github.com/Slopinux/slopinux/blob/main/docs/TESTING.md).

- `make slopdisk-test` (part of `make check`): the program writes to disks and may never do that on the
  build host. So this runs its sources with every function that reaches a file or the system
  replaced (`tests/slopdisk/replace.h`, `steps.c`). The disk is memory, with a cache in front of it as in
  the kernel. Before it starts, the object files must not use any other function of the C library than a
  short list of harmless ones, nor call the kernel themselves. It runs twice, the second time with UBSan
  traps. The cases: good disks of four sizes, with the exact order of all steps and every byte of the
  result; every refusal, after which the disk must be as before; every call failing once, and every
  read and write also doing nothing, only a part, or being interrupted, with the exact message; bytes that
  change after they have reached the disk; `grow`; wrong usage.
- `make slopdisk-qemu-test` (part of `make run-tests`): the program in a booted Slopinux with ten virtio
  disks. Two are installed, one with the size of the template and one of 3 GiB: write, mount, grow,
  copy files, unmount, flush, mount again and read. The others are used in the first or last byte, too
  small, too large, read-only, have large sectors, or give read or write errors. Partitions, mounted
  disks and bad templates are refused too. Afterwards the refused disks must be as before. In the installed
  ones partition 1 is compared with the template and partition 2 is checked with `e2fsck -fn` and must
  fill its partition. `fsck.fat` checks the FAT if the host has it. It needs `mke2fs`, `e2fsck` and `debugfs`
  (e2fsprogs) and a kernel with ext4 and virtio-blk built in, which Arch's kernels have.

## Tried by hand

Not part of any target, because it takes too long or needs what CI lacks. All on 2026-12-28 in QEMU with KVM:

- The largest disk that is accepted, 2199023255040 bytes in a file with holes: write, mount, grow, copy a
  file. `e2fsck -fn` found nothing, and the ext4 had 536870399 blocks. Nearly all of the 9 minutes was the
  check that the disk is empty.
- `slopdisk-qemu-test` with the program built by `slopcc` 0.1.2, with Slopinux's kernel 7.4, and without KVM.
- 67 changes of the source, each of which breaks one check or step. `slopdisk-test` noticed all of them.

## Not tested

- Real disks, and other virtual ones than virtio.
- A power cut. The host test shows that the disk has no partition table before the last step.
- The installer and the real template, which do not exist yet.
