#!/usr/bin/env python3
"""What slopdisk refuses, what it does in which order, and what it says when a step fails.

The program writes to disks and never runs here. slopdisk-steps is its sources with every
function that reaches a file or the system replaced (replace.h, steps.c). Before it runs, its
object files must not use any other function than those below, nor call the kernel themselves.

usage: test_steps.py CC STEPS OBJECT...
"""
import os
import re
import shlex
import struct
import subprocess
import sys
import tempfile

# What the objects may call in the C library: nothing that opens or changes a file.
HARMLESS = {"__errno_location", "_exit", "fflush", "fprintf", "fwrite", "memcmp", "memcpy", "memset",
            "printf", "read", "snprintf", "stderr", "stdout", "strcmp", "strerror", "strlen",
            "strncmp", "vfprintf"}
# The instructions that call the kernel, as objdump writes them.
KERNEL = re.compile(r"\b(?:syscall|sysenter)\b|\bint +\$0x80")
HEAD, CHUNK, SECTOR = 4096, 65536, 512
SECTORS = 330                   # of the template: a head and more than two chunks
SIZE = SECTORS * SECTOR
DISK = SIZE + 77 * SECTOR
MAX_DISK = (2**32 - 1) * SECTOR
UNCHANGED = "; the disk was not changed"
CHANGED = "; the disk may have been changed"
checks = 0


def check(ok, what):
    global checks
    checks += 1
    if not ok:
        sys.exit(f"slopdisk-test: FAIL: {what}")


def reaches(paths):
    """What object files have that could reach the host: functions of the C library that are not
    harmless, and instructions that call the kernel without one."""
    def output(*command):
        return subprocess.run([*command, *paths], capture_output=True, text=True, check=True,
                              env={"LC_ALL": "C", "PATH": "/usr/bin:/bin"}).stdout

    symbols = [words for words in map(str.split, output("readelf", "-sW").splitlines())
               if len(words) == 8]
    used = {words[7] for words in symbols if words[6] == "UND"}
    own = {words[7] for words in symbols if words[4] == "GLOBAL" and words[6] != "UND"}
    return sorted(used - own - HARMLESS) + sorted(set(KERNEL.findall(output("objdump", "-d"))))


def test_reaches():
    """Programs that must be refused. They are only compiled, never linked or started."""
    with tempfile.TemporaryDirectory() as directory:
        source, compiled = (os.path.join(directory, name) for name in ("bad.c", "bad.o"))
        for body, found in (
                ('__asm__("syscall");', "syscall"), ('__asm__("sysenter");', "sysenter"),
                ('__asm__("int $0x80");', "int    $0x80"),
                ("int unlink(const char *); unlink(\"/x\");", "unlink"),
                ("long pwrite(int, const void *, unsigned long, long); pwrite(3, argv, 1, 0);",
                 "pwrite"),
                ("int strcmp(const char *, const char *); value = strcmp(argv[0], argv[1]);", None)):
            with open(source, "w") as file:
                file.write(f"int value;\nint main(int argc, char *argv[]);\n"
                           f"int main(int argc, char *argv[]) {{ {body} return argc; }}\n")
            subprocess.run([*shlex.split(CC), "-ffreestanding", "-c", "-o", compiled, source],
                           check=True)
            check(reaches([compiled]) == ([found] if found else []),
                  f"{body} is found as {reaches([compiled])}")


def entry(kind, start, length, status=0):
    return struct.pack("<B3sB3sII", status, b"\xfe\xff\xff", kind, b"\xfe\xff\xff", start, length)


def template(first=(0xEF, 1, 139), last=(0x83, 140, SECTORS - 140), more=bytes(32),
             signature=b"\x55\xaa"):
    data = bytearray((i * 7 + i // 251) % 256 for i in range(SIZE))
    data[446:512] = entry(*first) + entry(*last) + more + signature
    return bytes(data)


GOOD = template()


def installed(size=DISK):
    data = bytearray(GOOD + bytes(size - SIZE))
    data[440:444] = b"\5\3\2\1"  # the random identifier of steps.c, never 0
    data[446 + 16 + 12:446 + 32] = struct.pack("<I", size // SECTOR - 140)
    return bytes(data)


def run(arguments, data=GOOD, **settings):
    """The status, the steps, the messages, the names of the calls and the disk's bytes."""
    settings.setdefault("size", DISK)
    words = [f"{name.replace('_', '-')}={value}" for name, value in settings.items()]
    result = subprocess.run([STEPS, *words, "--", *arguments], input=data, capture_output=True,
                            timeout=60)
    head, _, medium = result.stdout.partition(b"\nmedium\n")
    steps, _, calls = f"\n{head.decode()}".partition("\ncalls")
    check(result.returncode in (0, 1, 2, 3), f"{arguments} {settings}: {result}"[:2000])
    return (result.returncode, steps.split("\n")[1:], result.stderr.decode(), calls.split(),
            medium)


def line(text):
    return f"slopdisk: {text}\n"


CHECK, WRITE = ["check", "template", "vda"], ["write", "template", "vda"]
GROW, FLUSH = ["grow", "/mnt"], ["flush", "vda"]


def test_good():
    for size in (SIZE, SIZE + 1 * SECTOR, DISK, 6 * CHUNK):
        amount = f"{size} bytes ({size >> 20} MiB)"
        found = run(CHECK, size=size)
        check((*found[:3], found[4]) ==
              (0, ["open disk to read", f"read 0 {size}", f"vda is empty: {amount}"], "",
               bytes(size)), f"check {size}: {found[:4]}")
        found = run(WRITE, size=size)
        check(found[:3] == (0, [
            "open disk to write", f"read 0 {size}",
            f"write {HEAD} {SIZE}", "fsync", "flush", f"read {HEAD} {SIZE}",
            f"write 0 {HEAD}", "fsync", "flush", f"read 0 {HEAD}",
            "read partition table", f"vda is written and compared: {amount}"], ""),
            f"write {size}: {found[:4]}")
        check(found[4] == installed(size), f"write {size}: the disk has other bytes")
    found = run(CHECK, terminal=1)
    check(found[0] == 0 and found[2].startswith("\rvda: 0 % checked\r")
          and found[2].endswith("\rvda: 100 % checked\n"), f"progress: {found[:3]}")
    found = run(CHECK, terminal=1, dirty=DISK - 1)
    check(found[0] == 1 and found[2].endswith(
        "% checked\n" + line(f"vda is not empty: byte {DISK - 1} is not zero")),
        f"progress of a used disk: {found[:3]}")


def refused(what, message, *, data=GOOD, read=None, **settings):
    """check and write both refuse it with the message, and the disk stays as it was."""
    for arguments, note in ((CHECK, ""), (WRITE, UNCHANGED)):
        found = run(arguments, data, **settings)
        check(found[0] == 1 and found[2] == line(message + note)
              and not any(name in ("write", "fsync", "flush", "table") for name in found[3])
              and not any(step.startswith("vda") for step in found[1]),
              f"{what}: {found[:4]}, not {message}")
        before = bytearray(len(found[4]))
        if settings.get("dirty", len(before)) < len(before):
            before[settings["dirty"]] = 0x40
        check(found[4] == before, f"{what}: the disk was changed")


def test_templates():
    cannot = "the template template cannot be used: "
    entries = cannot + "its MBR does not have exactly partitions 1 and 2"
    order = cannot + "its partitions overlap or are not in order"
    end = cannot + "its partition 2 does not end where the file ends"
    rest = SECTORS - 140
    for what, message, data in (
            ("no signature", cannot + "it has no MBR signature", template(signature=b"\0\0")),
            ("half a signature", cannot + "it has no MBR signature", template(signature=b"\x55\0")),
            ("other half", cannot + "it has no MBR signature", template(signature=b"\0\xaa")),
            ("no partition 1", entries, template(first=(0, 0, 0))),
            ("partition 1 without a type", entries, template(first=(0, 1, 139))),
            ("partition 1 without a length", entries, template(first=(0xEF, 1, 0))),
            ("no partition 2", entries, template(last=(0, 0, 0))),
            ("partition 2 without a type", entries, template(last=(0, 140, rest))),
            ("partition 2 without a length", entries, template(last=(0x83, SECTORS, 0))),
            ("a partition 3", entries, template(more=entry(0x83, 100, 1) + bytes(16))),
            ("a partition 4", entries, template(more=bytes(16) + entry(0x83, 100, 1))),
            ("something in entry 4", entries, template(more=bytes(31) + b"\1")),
            ("another type", cannot + "its partition 2 is not of type 0x83",
             template(last=(0x0C, 140, rest))),
            ("partition 1 at the MBR", order, template(first=(0xEF, 0, 139))),
            ("an overlap", order, template(first=(0xEF, 1, 140))),
            ("another order", order, template(first=(0xEF, 200, 10))),
            ("a wrapped end", order, template(first=(0xEF, 100, 2**32 - 50))),
            ("a short partition 2", end, template(last=(0x83, 140, rest - 1))),
            ("a long partition 2", end, template(last=(0x83, 140, rest + 1))),
            ("a partition 2 behind the end", end, template(last=(0x83, 2**32 - 10, rest))),
            ("a wrapped partition 2", end, template(last=(0x83, 140, 2**32 - 1)))):
        refused(what, message, data=data)
    whole = ("the template template has {} bytes; it must be whole sectors of 512 bytes, more than "
             "4096 bytes and at most 4294967296").format
    for size in (SIZE - 1, HEAD, 2**32 + SECTOR):
        refused(f"a template of {size} bytes", whole(size), template_size=size)
    refused("an empty template", whole(0), data=b"")
    refused("a template of 4 GiB", "vda is too small: it has 208384 bytes, the template needs "
            "4294967296", template_size=2**32,
            data=template(last=(0x83, 140, 2**32 // SECTOR - 140)))
    for kind in (0o040000, 0o010000, 0o060000, 0o020000):
        refused(f"a template of type {kind:o}", "the template template is not a regular file",
                template_type=kind)


def test_disks():
    for name in ("", "vda/", "/dev/vda", "../vda", "Vda", "1vda", "vd-a", "vda ", "vda\n", "a" * 32):
        for arguments, note in ((["check", "template", name], ""),
                                (["write", "template", name], UNCHANGED), (["flush", name], "")):
            found = run(arguments)
            check(found[:2] == (1, []) and "open-disk" not in found[3] and found[2] == line(
                f"DISK must be the kernel's name of a disk, such as vda{note}"),
                f"name {name!r}: {found[:4]}")
    refused("sectors of 4096", "vda has sectors of 4096 bytes, only 512 is supported", sector=4096)
    refused("sectors of 256", "vda has sectors of 256 bytes, only 512 is supported", sector=256)
    refused("a read-only disk", "vda is read-only", readonly=1)
    small = "vda is too small: it has {} bytes, the template needs {}".format
    for size in (0, SIZE - SECTOR, SIZE - 1):
        refused(f"{size} bytes", small(size, SIZE), size=size)
    refused("a large disk", f"vda is too large: it has {MAX_DISK + SECTOR} bytes, a partition table "
            f"of this kind can describe {MAX_DISK}", size=MAX_DISK + SECTOR)
    # The largest one is not refused for its size.
    refused("the largest disk", "vda is not empty: byte 5 is not zero", size=MAX_DISK, dirty=5)
    for byte in (0, 7, 8, 511, HEAD, CHUNK - 1, CHUNK, SIZE - 1, SIZE, DISK - SECTOR, DISK - 1):
        refused(f"byte {byte}", f"vda is not empty: byte {byte} is not zero", dirty=byte)
    # The last part that is read can be as short as one sector.
    size = (SIZE // CHUNK + 1) * CHUNK + SECTOR
    for byte in (size - SECTOR, size - 1):
        refused(f"byte {byte} of {size}", f"vda is not empty: byte {byte} is not zero", size=size,
                dirty=byte)
    for settings in ({"type": 0o100000}, {"type": 0o020000}, {"major": 301}, {"minor": 518},
                     {"minor": 5}):
        refused(f"another device {settings}", "/dev/vda is not the disk vda", **settings)
        found = run(FLUSH, **settings)
        check(found[0] == 1 and "flush" not in found[3], f"flush {settings}: {found[:4]}")
    for number in range(1, 6):
        refused(f"file {number} in /sys", "/sys/block/vda/dev has no device number", sysfs=number)


def test_calls():
    """Every call that the program must make, so that test_failures lets each one fail."""
    disk = ["open-sysfs", "read-sysfs", "close-sysfs", "open-disk", "fstat"]
    start = ["open-template", "fstat", "read-template", *disk, "sector", "readonly", "size",
             *["read-disk"] * 4]
    end = ["close-disk", "close-template", "fflush"]
    compare = ["fsync", "flush"]
    for arguments, calls in (
            (CHECK, start + end),
            (WRITE, start + ["random"] + ["read-template", "write"] * 3 + compare +
             ["read-template", "read-disk"] * 3 + ["write", *compare, "read-disk", "table"] + end),
            (FLUSH, [*disk, "flush", "close-disk"]),
            (GROW, ["open-directory", "fstat", "fstatat", "fstatfs", "open-sysfs", "read-sysfs",
                    "close-sysfs", "grow", "close-directory"])):
        found = run(arguments)[3]
        check(found == calls, f"{arguments[0]} calls {found}, not {calls}")


def test_failures():
    """Each call fails once, does nothing, does a part, or is interrupted."""
    unknown = "Input/output error"
    cannot = {
        "open-template": "cannot open the template template: {}",
        "read-template": "cannot read the template template: {}",
        "close-template": "cannot close the template template: {}",
        "open-sysfs": "cannot read /sys/block/vda/dev: {}",
        "read-sysfs": "cannot read /sys/block/vda/dev: {}",
        "open-disk": "cannot open /dev/vda: {}",
        "sector": "cannot examine vda: {}", "readonly": "cannot examine vda: {}",
        "size": "cannot examine vda: {}",
        "random": "cannot make an identifier for the disk: {}",
        "write": "cannot write to vda: {}", "fsync": "cannot write to vda: {}",
        "flush": "cannot drop the cached data of vda: {}",
        "table": "the kernel does not read the new partition table of vda: {}",
        "close-disk": "cannot close vda: {}",
        "fflush": "cannot write to standard output: {}"}
    for arguments in (CHECK, WRITE, FLUSH):
        writes = arguments is WRITE
        status, steps, errors, calls, good = run(arguments)
        check((status, errors) == (0, ""), f"{arguments}: {status} {errors}")
        first = calls.index("write") if writes else len(calls)
        scans = -(-DISK // CHUNK)
        for number, name in enumerate(calls, 1):
            what = f"{arguments[0]}: call {number}, {name}, "
            if name in ("read-disk", "read-template", "write"):
                for kind in ("short", "interrupt"):
                    found = run(arguments, **{kind: number})
                    check(found[:3] == (status, steps, errors) and found[4] == good,
                          f"{what}{kind}: {found[:4]}")
            if name == "read-sysfs":
                found = run(arguments, interrupt=number)
                check(found[:3] == (status, steps, errors), f"{what}interrupt: {found[:4]}")
            for kind in ("fail", "zero"):
                if kind == "zero" and name not in ("read-disk", "read-template", "write"):
                    continue
                found = run(arguments, **{kind: number})
                if name == "close-sysfs":       # nothing depends on it
                    check(found[:3] == (status, steps, errors), f"{what}{kind}: {found[:4]}")
                    continue
                if name == "fstat":
                    message = "cannot examine " + (
                        "/dev/vda" if "open-disk" in calls[:number] else "the template template")
                    message += ": {}"
                elif name == "read-disk":
                    before = calls[:number - 1].count(name)
                    message = "cannot read vda back: {}" if before >= scans else (
                        f"cannot read vda in the 65536 bytes after byte {before * CHUNK}: {{}}")
                else:
                    message = cannot[name]
                note = "" if not writes else UNCHANGED if number <= first else \
                    "; the disk was written completely" if name == "fflush" else CHANGED
                check(found[0] == (1 if note in ("", UNCHANGED) else 3)
                      and found[2] == line(message.format(unknown) + note),
                      f"{what}{kind}: {found[:4]}, not {message}")
                # The same steps up to there; the last may be only a part.
                done = len(found[1])
                check(found[1][:-1] == steps[:max(done - 1, 0)] and
                      (not done or found[1][-1].split()[0] == steps[done - 1].split()[0]) and
                      (name == "fflush" or not any(s.startswith("vda") for s in found[1])),
                      f"{what}{kind}: other steps {found[1]}")
                if number <= first:
                    check(found[4] == bytes(DISK), f"{what}{kind}: the disk was changed")
                # Without everything else there may be no partition table.
                check(found[4][:HEAD] == bytes(HEAD) or found[4] == good,
                      f"{what}{kind}: a partition table on an unfinished disk")
    for arguments, note in ((CHECK, ""), (WRITE, UNCHANGED), (FLUSH, "")):
        calls = run(arguments)[3]
        for name, error, message in (
                ("open-sysfs", 2, "vda is not a whole disk of this computer"),
                ("open-disk", 16, "vda is in use, for example because a partition of it is mounted"),
                ("open-disk", 40, "cannot open /dev/vda: Too many levels of symbolic links")):
            found = run(arguments, fail=calls.index(name) + 1, errno=error)
            check((found[0], found[2]) == (1, line(message + note)),
                  f"{arguments[0]}: {name} gives {error}: {found[:4]}")
    found = run(FLUSH)
    check(found[:2] == (0, ["open disk to read", "flush"]), f"flush: {found[:4]}")


def test_comparison():
    for byte in (0, 100, 511, HEAD - 1, HEAD, CHUNK, CHUNK + HEAD, SIZE - 1):
        found = run(WRITE, corrupt=byte)
        check((found[0], found[2]) == (3, line(f"vda does not have what was written to it{CHANGED}"))
              and "table" not in found[3], f"byte {byte} changed: {found[:4]}")
        check(byte < HEAD or found[4][:HEAD] == bytes(HEAD),
              f"byte {byte} changed: there is a partition table")


def test_grow():
    for settings in ({}, {"root": 1}, {"blocks": 1000}, {"blocks": 1}):
        found = run(GROW, **settings)
        check(found[:3] == (0, ["grow to 1000"], ""), f"grow {settings}: {found[:4]}")
    for settings, message in (
            ({"mounted": 0}, "nothing is mounted at /mnt"),
            ({"magic": 0x4D44}, "the file system at /mnt is not an ext4"),
            ({"block": 1024}, "the ext4 at /mnt has blocks of 1024 bytes, only 4096 is supported"),
            ({"blocks": 1001}, "the ext4 at /mnt is larger than its partition"),
            ({"sectors": 0}, "the ext4 at /mnt is larger than its partition"),
            *(({"sysfs": number}, "/sys/dev/block/300:517/size has no size")
              for number in range(1, 6))):
        found = run(GROW, **settings)
        check(found[:3] == (1, [], line(message)), f"grow {settings}: {found[:4]}")
    status, steps, _, calls, _ = run(GROW)
    sysfs = "cannot read /sys/dev/block/300:517/size"
    for number, name in enumerate(calls, 1):
        found = run(GROW, fail=number)
        message = {"open-directory": "cannot open the directory /mnt", "open-sysfs": sysfs,
                   "read-sysfs": sysfs, "grow": "cannot grow the ext4 at /mnt to 1000 blocks",
                   "close-directory": "cannot close /mnt"}.get(name, "cannot examine /mnt")
        check((found[0], found[2]) == ((0, "") if name == "close-sysfs" else
                                       (1, line(f"{message}: Input/output error"))),
              f"grow: {name} fails: {found[:4]}")


def test_usage():
    for arguments in ([], ["help"], ["check"], ["check", "template"], ["write", "template"],
                      [*WRITE, "x"], [*CHECK, "x"], ["grow"], [*GROW, "x"], ["flush"], [*FLUSH, "x"],
                      ["Write", "template", "vda"], ["--force", "template", "vda"]):
        found = run(arguments)
        check(found[:2] == (2, []) and found[2].startswith("usage: slopdisk check TEMPLATE DISK\n")
              and not found[3], f"usage {arguments}: {found[:4]}")


def main():
    test_reaches()
    found = reaches(OBJECTS)
    check(not found, f"replace.h does not replace {found}")
    test_good()
    test_templates()
    test_disks()
    test_calls()
    test_failures()
    test_comparison()
    test_grow()
    test_usage()
    print(f"slopdisk-test: {os.path.basename(STEPS)}: PASS ({checks} checks)")


if __name__ == "__main__":
    CC, STEPS, *OBJECTS = sys.argv[1:]
    main()
