# Boot test of slopdisk with real (virtual) disks. test_qemu.py starts it as root in the SDK's test
# image, sets the variables with the disks' names before the first line, and looks at the disks
# afterwards.
set -eu

fail() {
    echo "boot.sl: $*"
    exit 1
}

# gives TEXT ARGUMENT...: slopdisk succeeds and says exactly TEXT.
gives() {
    want=$1
    shift
    said=$(slopdisk "$@" 2>&1) || fail "slopdisk $* fails: $said"
    [ "$said" = "$want" ] || fail "slopdisk $* says '$said', not '$want'"
}

# refuses TEXT ARGUMENT...: slopdisk ends with status 1, or 3 if it may have changed the disk, and says exactly TEXT.
refuses() {
    want="slopdisk: $1"
    case $1 in *"; the disk may have been changed") code=3 ;; *) code=1 ;; esac
    shift
    status=0
    said=$(slopdisk "$@" 2>&1) || status=$?
    [ "$status" -eq "$code" ] || fail "slopdisk $*: status $status, not $code: $said"
    [ "$said" = "$want" ] || fail "slopdisk $* says '$said', not '$want'"
}

# unusable TEXT TEMPLATE DISK: check and write both refuse it.
unusable() {
    refuses "$1" check "$2" "$3"
    refuses "$1; the disk was not changed" write "$2" "$3"
}

# blocks DIR: the size of the file system there, as df gives it.
blocks() {
    df "$1" | tail -n 1 | { read -r device size rest; echo "$size"; }
}

mkdir /mnt

# install DISK SIZE: the way of the installer.
install() {
    mib=$(($2 / 1048576))
    gives "$1 is empty: $2 bytes ($mib MiB)" check /template "$1"
    gives "$1 is written and compared: $2 bytes ($mib MiB)" write /template "$1"
    mount -t ext4 "/dev/${1}2" /mnt
    before=$(blocks /mnt)
    gives "" grow /mnt
    after=$(blocks /mnt)
    echo "$1: df gives $before before and $after after it has grown"
    gives "" grow /mnt
    [ "$(blocks /mnt)" = "$after" ] || fail "$1: the second grow changed the size"
    echo "written on $1" >/mnt/text
    cp /bin/slopsh /mnt/program
    # In use.
    busy="$1 is in use, for example because a partition of it is mounted"
    unusable "$busy" /template "$1"
    refuses "$busy" flush "$1"
    umount /mnt
    gives "" flush "$1"
    mount -t ext4 -o ro "/dev/${1}2" /mnt
    [ "$(cat /mnt/text)" = "written on $1" ] || fail "$1: the file has other bytes"
    refuses "cannot grow the ext4 at /mnt to $(($(cat "/sys/block/$1/${1}2/size") / 8)) blocks: Read-only file system" grow /mnt
    umount /mnt
    # Never again.
    unusable "$1 is not empty: byte 440 is not zero" /template "$1"
}

# The refusals first: the disks are named after what is wrong with them.
unusable "$first is not empty: byte 0 is not zero" /template "$first"
unusable "$last is not empty: byte $((last_size - 1)) is not zero" /template "$last"
unusable "$small is too small: it has $small_size bytes, the template needs $template_size" \
    /template "$small"
unusable "$huge is too large: it has $huge_size bytes, a partition table of this kind can describe 2199023255040" \
    /template "$huge"
unusable "$readonly is read-only" /template "$readonly"
unusable "$sectors has sectors of 4096 bytes, only 512 is supported" /template "$sectors"
for name in ram null console "${empty}1"; do
    unusable "$name is not a whole disk of this computer" /template "$name"
done
unusable "the template /bad/type cannot be used: its partition 2 is not of type 0x83" /bad/type "$empty"
unusable "the template /bad/short cannot be used: its partition 2 does not end where the file ends" \
    /bad/short "$empty"
ln -s /template /bad/link
unusable "cannot open the template /bad/link: Too many levels of symbolic links" /bad/link "$empty"
unusable "the template /dev/$empty is not a regular file" "/dev/$empty" "$empty"
unusable "the template /bad is not a regular file" /bad "$empty"
refuses "nothing is mounted at /mnt" grow /mnt
refuses "the file system at /proc is not an ext4" grow /proc
status=0
slopdisk write /template 2>/dev/null || status=$?
[ "$status" -eq 2 ] || fail "wrong usage gives status $status"

# Disks that fail.
refuses "cannot read $unreadable in the 65536 bytes after byte 1048576: Input/output error" \
    check /template "$unreadable"
refuses "cannot write to $unwritable: Input/output error; the disk may have been changed" \
    write /template "$unwritable"
[ ! -e "/dev/${unwritable}1" ] || fail "$unwritable has a partition"

install "$empty" "$template_size"
install "$large" "$large_size"
# A partition is not a disk.
unusable "${empty}1 is not a whole disk of this computer" /template "${empty}1"
refuses "${empty}2 is not a whole disk of this computer" flush "${empty}2"
