/* Lets the kernel grow a mounted ext4 to the size of its partition. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <unistd.h>

#include "slopdisk.h"

enum { EXT4_MAGIC = 0xef53, BLOCK = 4096 };
/* _IOW('f', 16, __u64): the new number of blocks (kernel documentation of ext4). */
#define EXT4_IOC_RESIZE_FS 0x40086610UL

int grow(const char *directory)
{
    char path[64], text[64];
    const char *next = text;
    struct stat st, parent;
    struct statfs fs;
    unsigned long sectors;
    int fd = open(directory, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);

    if (fd < 0)
        return fail("cannot open the directory %s: %s", directory, strerror(errno));
    if (fstat(fd, &st) || fstatat(fd, "..", &parent, 0) || fstatfs(fd, &fs))
        return fail("cannot examine %s: %s", directory, strerror(errno));
    /* The parent of / is / itself. */
    if (st.st_dev == parent.st_dev && st.st_ino != parent.st_ino)
        return fail("nothing is mounted at %s", directory);
    if (fs.f_type != EXT4_MAGIC)
        return fail("the file system at %s is not an ext4", directory);
    if (fs.f_bsize != BLOCK)
        return fail("the ext4 at %s has blocks of %ld bytes, only %d is supported", directory,
                    fs.f_bsize, BLOCK);

    (void)snprintf(path, sizeof path, "/sys/dev/block/%u:%u/size", SLOP_DEV_MAJOR(st.st_dev),
                   SLOP_DEV_MINOR(st.st_dev));
    if (read_text(path, text, sizeof text))
        return fail("cannot read %s: %s", path, strerror(errno));
    if (parse_number(&next, '\n', &sectors))
        return fail("%s has no size", path);
    unsigned long blocks = sectors / (BLOCK / SECTOR);
    /* f_blocks is without the file system's own data. The kernel compares the exact sizes: it
     * refuses to shrink, and does nothing if the size is right already. */
    if (blocks < fs.f_blocks)
        return fail("the ext4 at %s is larger than its partition", directory);
    if (ioctl(fd, EXT4_IOC_RESIZE_FS, &blocks))
        return fail("cannot grow the ext4 at %s to %lu blocks: %s", directory, blocks,
                    strerror(errno));
    if (close(fd))
        return fail("cannot close %s: %s", directory, strerror(errno));
    return 0;
}
