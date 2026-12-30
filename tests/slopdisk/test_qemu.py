#!/usr/bin/env python3
"""slopdisk with virtio disks in QEMU. The disks are files in WORK. boot.sl runs in the machine, and
this looks at the disks before and after, without the program or a kernel.

usage: test_qemu.py SDK WORK PROGRAM      with KERNEL, TIMEOUT and the like for run-qemu.sh
"""
import hashlib
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys

MIB = 1 << 20
SECTOR = 512
FAT_START, FAT_SIZE, EXT4_SIZE = 1 * MIB, 1 * MIB, 24 * MIB
EXT4_START = FAT_START + FAT_SIZE
TEMPLATE_SIZE = EXT4_START + EXT4_SIZE
LARGE_SIZE = 3 * 1024 * MIB + 5 * SECTOR    # not a whole number of file system blocks
FAT_TEXT = b"the file in the FAT\n"


def check(ok, what):
    if not ok:
        sys.exit(f"slopdisk-qemu-test: FAIL: {what}")


def run(*command):
    result = subprocess.run(command, capture_output=True, text=True,
                            env={**os.environ, "LC_ALL": "C"})
    check(result.returncode == 0, f"{' '.join(map(str, command))}: status {result.returncode}: "
          f"{result.stdout}{result.stderr}")
    return result.stdout


def fat12():
    """A FAT12 of 1 MiB with one file, HELLO.TXT. CI has no mkfs.fat."""
    total, fat_sectors, root_entries = FAT_SIZE // SECTOR, 6, 512
    boot = bytearray(SECTOR)
    boot[0:3], boot[3:11] = b"\xeb\xfe\x90", b"SLOPINUX"
    # Bytes in a sector, sectors in a cluster, reserved sectors, FATs, entries of the root
    # directory, sectors, medium, sectors of a FAT, sectors of a track, heads, hidden sectors.
    struct.pack_into("<HBHBHHBHHHII", boot, 11, SECTOR, 1, 1, 2, root_entries, total, 0xF8,
                     fat_sectors, 32, 64, FAT_START // SECTOR, 0)
    struct.pack_into("<BBBI11s8s", boot, 36, 0x80, 0, 0x29, 0x12345678, b"NO NAME    ", b"FAT12   ")
    boot[510:] = b"\x55\xaa"
    # The first two entries are fixed, and the file ends with its first cluster, number 2.
    table = b"\xf8\xff\xff\xff\x0f\x00".ljust(fat_sectors * SECTOR, b"\0")
    root = struct.pack("<11sB10xHHHI", b"HELLO   TXT", 0x20, 0, 0x21, 2, len(FAT_TEXT))
    return b"".join((boot, table, table, root.ljust(root_entries * 32, b"\0"),
                     FAT_TEXT)).ljust(FAT_SIZE, b"\0")


def make_template(path):
    ext4 = path.with_suffix(".ext4")
    with ext4.open("wb") as file:
        file.truncate(EXT4_SIZE)
    run("mke2fs", "-q", "-F", "-t", "ext4", "-b", "4096", "-I", "256", "-O", "has_journal",
        "-J", "size=4", "-e", "remount-ro", "-E", "root_owner=0:0", ext4)
    mbr = bytearray(SECTOR)
    for number, (kind, start, size) in enumerate(((0xEF, FAT_START, FAT_SIZE),
                                                  (0x83, EXT4_START, EXT4_SIZE))):
        struct.pack_into("<B3sB3sII", mbr, 446 + 16 * number, 0, b"\xfe\xff\xff", kind,
                         b"\xfe\xff\xff", start // SECTOR, size // SECTOR)
    mbr[510:] = b"\x55\xaa"
    path.write_bytes(mbr.ljust(FAT_START, b"\0") + fat12() + ext4.read_bytes())
    ext4.unlink()


def digest(path):
    """The size of a file and a hash of what is not zero in it. The disks have large holes."""
    result = hashlib.sha256()
    with path.open("rb", buffering=0) as file:
        size, position = file.seek(0, os.SEEK_END), 0
        while position < size:
            try:
                position = file.seek(position, os.SEEK_DATA)
            except OSError:             # only a hole is left
                break
            end = file.seek(position, os.SEEK_HOLE)
            while position < end:
                step = min(MIB - position % MIB, end - position)
                file.seek(position)
                block = file.read(step)
                if block.strip(b"\0"):
                    # Independent of where the holes are.
                    for start in range(0, len(block), SECTOR):
                        sector = block[start:start + SECTOR]
                        if sector.strip(b"\0"):
                            result.update(b"%d:" % (position + start) + sector)
                position += len(block)
    return size, result.hexdigest()


def part(path, start, size):
    with path.open("rb") as file:
        file.seek(start)
        return file.read(size)


def from_cpio(data, wanted):
    """A file of a cpio archive in the format newc."""
    position = 0
    while True:
        numbers = [int(data[at:at + 8], 16) for at in range(position + 6, position + 110, 8)]
        size, name_size = numbers[6], numbers[11]
        name = data[position + 110:position + 109 + name_size].decode()
        start = (position + 110 + name_size + 3) & ~3
        check(name != "TRAILER!!!", f"no {wanted} in the SDK's image")
        if name == wanted:
            return data[start:start + size]
        position = (start + size + 3) & ~3


def look_at(path, size, template, program):
    """A disk that was installed: the bytes of the template and a sound, full file system."""
    sectors = (size - EXT4_START) // SECTOR
    head = bytearray(template[:EXT4_START])
    struct.pack_into("<I", head, 446 + 16 + 12, sectors)
    identifier = head[440:444] = part(path, 440, 4)
    check(part(path, 0, EXT4_START) == head, f"{path}: the partition table or partition 1 differs")
    if shutil.which("fsck.fat"):
        fat = path.with_suffix(".fat")
        fat.write_bytes(part(path, FAT_START, FAT_SIZE))
        run("fsck.fat", "-n", fat)
    ext4 = f"{path}?offset={EXT4_START}"
    print(run("e2fsck", "-fn", ext4).splitlines()[-1])
    superblock = part(path, EXT4_START + 1024, 1024)
    blocks = struct.unpack_from("<I", superblock, 4)[0] + \
        (struct.unpack_from("<I", superblock, 0x150)[0] << 32)
    check(blocks == sectors // 8, f"{path}: the ext4 has {blocks} blocks, not {sectors // 8}")
    copy = path.with_suffix(".program")
    copy.unlink(missing_ok=True)
    run("debugfs", "-R", f"dump /program {copy}", ext4)
    check(copy.read_bytes() == program, f"{path}: /program differs")
    return identifier


def main():
    sdk, work, program = map(Path, sys.argv[1:])
    shutil.rmtree(work, ignore_errors=True)
    tree = work / "tree"
    (tree / "bin").mkdir(parents=True)
    (tree / "bad").mkdir()
    make_template(tree / "template")
    template = (tree / "template").read_bytes()
    kind = bytearray(template[:64 * 1024])
    kind[446 + 16 + 4] = 0x0C
    (tree / "bad/type").write_bytes(kind)
    (tree / "bad/short").write_bytes(template[:64 * 1024])
    shutil.copy(program, tree / "bin/slopdisk")

    disks = {}

    def disk(name, size, position=None, options="", errors=None):
        path = work / f"{name}.img"
        with path.open("wb") as file:
            file.truncate(size)
            if position is not None:
                file.seek(position)
                file.write(b"\1")
        disks[name] = (path, size, options, errors)

    disk("empty", TEMPLATE_SIZE)
    disk("large", LARGE_SIZE)
    disk("first", TEMPLATE_SIZE, 0)
    disk("last", TEMPLATE_SIZE + MIB, TEMPLATE_SIZE + MIB - 1)
    disk("small", TEMPLATE_SIZE - SECTOR)
    disk("huge", 2**32 * SECTOR)
    disk("readonly", TEMPLATE_SIZE)
    disk("sectors", TEMPLATE_SIZE, options=",logical_block_size=4096,physical_block_size=4096")
    # QEMU gives an error for each read of this sector, or each write to it.
    disk("unreadable", TEMPLATE_SIZE, errors=("read_aio", MIB // SECTOR))
    disk("unwritable", TEMPLATE_SIZE, errors=("write_aio", MIB // SECTOR))
    arguments, lines = ["-nic", "none"], [f"template_size={TEMPLATE_SIZE}"]
    for letter, (name, (path, size, options, errors)) in zip("abcdefghijklmnop", disks.items()):
        file = os.path.relpath(path, sdk.resolve().parent)
        if errors:
            rules = work / f"{name}.conf"
            rules.write_text(f'[inject-error]\nevent = "{errors[0]}"\nsector = "{errors[1]}"\n'
                             'errno = "5"\n')
            file = f"blkdebug:{os.path.relpath(rules, sdk.resolve().parent)}:{file}"
        read_only = ",readonly=on" if name == "readonly" else ""
        arguments += ["-drive", f"if=none,id={name},format=raw,file={file},werror=report,"
                      f"rerror=report{read_only}",
                      "-device", f"virtio-blk-pci,drive={name}{options}"]
        lines += [f"{name}=vd{letter}", f"{name}_size={size}"]
    script = (Path(__file__).parent / "boot.sl").read_text()
    (tree / "test").write_text("\n".join(lines) + "\n" + script)
    for path in (tree, *tree.rglob("*")):
        path.chmod(0o755)
    run(sys.executable, sdk / "mkcpio.py", tree, work / "tree.cpio")
    initramfs = work / "initramfs"
    initramfs.write_bytes((sdk / "image/base.cpio").read_bytes() +
                          (work / "tree.cpio").read_bytes())

    before = {name: digest(values[0]) for name, values in disks.items()}
    result = subprocess.run([sdk / "run-qemu.sh", "test"], env={
        "QEMU_MEM": "512", **os.environ, "INITRAMFS": str(initramfs.resolve()),
        "LABEL": "slopdisk-qemu-test", "BANNER_PREFIX": "", "BANNER": "[result] boot-test: PASS",
        "BANNER_WHOLE": "1", "EXPECT": "poweroff", "QEMU_NET": " ".join(arguments)})
    if result.returncode:
        logs = Path(os.environ["BUILD"], "logs").glob("qemu-test-*.log")
        text = max(logs, key=lambda path: path.stat().st_mtime).read_text(errors="replace")
        sys.exit("\n".join(line for line in text.splitlines() if line.startswith("[")))
    program = from_cpio((sdk / "image/base.cpio").read_bytes(), "bin/slopsh")
    identifiers = set()
    for name, (path, size, _, _) in disks.items():
        if name in ("empty", "large"):
            identifiers.add(look_at(path, size, template, program))
        elif name == "unwritable":
            check(part(path, 0, 4096) == bytes(4096), "a partition table after a failed write")
        else:
            check(digest(path) == before[name], f"the disk {name} was changed")
    check(len(identifiers) == 2 and not any(name[0] == 0 for name in identifiers),
          f"the identifiers of the disks: {identifiers}")
    print(f"slopdisk-qemu-test: PASS ({len(disks)} disks)")


if __name__ == "__main__":
    main()
