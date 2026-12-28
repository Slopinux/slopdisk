/* The disk: which one it is, whether it fits the template and whether it is empty. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "slopdisk.h"

/* Requests for block devices, x86_64 Linux. */
#define BLKROGET 0x125eUL
#define BLKFLSBUF 0x1261UL
#define BLKSSZGET 0x1268UL
#define BLKGETSIZE64 0x80081272UL

/* The start and the length of a partition in an MBR are 32-bit numbers of sectors. */
#define LARGEST_DISK (0xffffffffUL * SECTOR)

static int good_name(const char *name)
{
    size_t length = strlen(name);

    if (length > 31 || *name < 'a' || *name > 'z')
        return 0;
    for (; *name; ++name)
        if (!(*name >= 'a' && *name <= 'z') && !(*name >= '0' && *name <= '9'))
            return 0;
    return 1;
}

int disk_open(struct disk *disk, const char *name, int access)
{
    char path[64], text[64];
    const char *next = text;
    unsigned long major, minor;
    struct stat st;

    if (!good_name(name))
        return fail("DISK must be the kernel's name of a disk, such as vda");
    disk->name = name;
    /* Only whole disks are in this directory. */
    (void)snprintf(path, sizeof path, "/sys/block/%s/dev", name);
    if (read_text(path, text, sizeof text)) {
        if (errno == ENOENT)
            return fail("%s is not a whole disk of this computer", name);
        return fail("cannot read %s: %s", path, strerror(errno));
    }
    if (parse_number(&next, ':', &major) || parse_number(&next, '\n', &minor))
        return fail("%s has no device number", path);

    (void)snprintf(path, sizeof path, "/dev/%s", name);
    disk->fd = open(path, access | O_EXCL | O_NOFOLLOW);
    if (disk->fd < 0 && errno == EBUSY)
        return fail("%s is in use, for example because a partition of it is mounted", name);
    if (disk->fd < 0)
        return fail("cannot open %s: %s", path, strerror(errno));
    if (fstat(disk->fd, &st))
        return fail("cannot examine %s: %s", path, strerror(errno));
    if (!S_ISBLK(st.st_mode) || SLOP_DEV_MAJOR(st.st_rdev) != major ||
        SLOP_DEV_MINOR(st.st_rdev) != minor)
        return fail("%s is not the disk %s", path, name);
    return 0;
}

/* Every byte must be zero. */
static int check_empty(const struct disk *disk)
{
    static unsigned long words[CHUNK / sizeof(unsigned long)];
    const unsigned char *bytes = (const unsigned char *)words;
    int terminal = isatty(2), shown = -1;

    for (unsigned long position = 0; position < disk->size; position += CHUNK) {
        unsigned long left = disk->size - position, any = 0;
        size_t size = left < CHUNK ? left : CHUNK;
        int percent = (int)(position * 100 / disk->size);

        if (terminal && percent != shown) {
            shown = percent;
            (void)fprintf(stderr, "\r%s: %d %% checked", disk->name, percent);
        }
        if (read_at(disk->fd, words, size, position)) {
            int error = errno;
            if (terminal)
                (void)fprintf(stderr, "\n");
            return fail("cannot read %s in the %d bytes after byte %lu: %s", disk->name, CHUNK,
                        position, strerror(error));
        }
        /* The words after a short last part are still zero from the part before. */
        for (size_t i = 0; i < CHUNK / sizeof *words; ++i)
            any |= words[i];
        if (any) {
            size_t i = 0;
            while (!bytes[i])
                ++i;
            if (terminal)
                (void)fprintf(stderr, "\n");
            return fail("%s is not empty: byte %lu is not zero", disk->name, position + i);
        }
    }
    if (terminal)
        (void)fprintf(stderr, "\r%s: 100 %% checked\n", disk->name);
    return 0;
}

int disk_check(struct disk *disk, const struct template *template)
{
    int sector, read_only;

    if (ioctl(disk->fd, BLKSSZGET, &sector) || ioctl(disk->fd, BLKROGET, &read_only) ||
        ioctl(disk->fd, BLKGETSIZE64, &disk->size))
        return fail("cannot examine %s: %s", disk->name, strerror(errno));
    if (sector != SECTOR)
        return fail("%s has sectors of %d bytes, only %d is supported", disk->name, sector,
                    SECTOR);
    if (read_only)
        return fail("%s is read-only", disk->name);
    if (disk->size < template->size)
        return fail("%s is too small: it has %lu bytes, the template needs %lu", disk->name,
                    disk->size, template->size);
    if (disk->size > LARGEST_DISK)
        return fail("%s is too large: it has %lu bytes, a partition table of this kind can "
                    "describe %lu", disk->name, disk->size, LARGEST_DISK);
    return check_empty(disk);
}

int disk_flush(const struct disk *disk)
{
    if (ioctl(disk->fd, BLKFLSBUF, NULL))
        return fail("cannot drop the cached data of %s: %s", disk->name, strerror(errno));
    return 0;
}

int disk_close(const struct disk *disk)
{
    if (close(disk->fd))
        return fail("cannot close %s: %s", disk->name, strerror(errno));
    return 0;
}
