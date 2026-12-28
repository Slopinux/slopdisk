# slopdisk

Prepares a disk for the installation of [Slopinux](https://github.com/Slopinux/slopinux): it writes a
prepared template to an empty disk, compares it, and gives the last partition the rest of the disk. The
kernel then grows the file system. It is written from scratch in C and needs only the Linux kernel.

```
slopdisk check TEMPLATE DISK    is DISK empty and usable for TEMPLATE? changes nothing
slopdisk write TEMPLATE DISK    check again, write, compare, give the last partition the rest
slopdisk grow DIR               grow the ext4 mounted at DIR to its partition
slopdisk flush DISK             drop what the kernel has cached of DISK
```

It only writes to a disk on which every byte is zero, and has no option to change that. It asks no
question: the installer does that before `slopdisk write`.
[docs/slopdisk/README.md](docs/slopdisk/README.md) describes the commands, the template and the limits,
[docs/slopdisk/STATUS.md](docs/slopdisk/STATUS.md) the state, and
[docs/slopdisk/TESTING.md](docs/slopdisk/TESTING.md) the tests. Never try it on a real computer whose
disks matter.

[CONTRIBUTING.md](CONTRIBUTING.md) says how to build, test and release it.
