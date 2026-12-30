/* Writes the template and compares it with what the disk then really has. */
#include <errno.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "slopdisk.h"

#define BLKRRPART 0x125fUL

static unsigned char wanted[CHUNK], found[CHUNK];

/* Reads the next part of what the disk must have up to `end` into `wanted`: its size, or 0. */
static size_t next_part(const struct template *template, unsigned long position,
                        unsigned long end)
{
    size_t size = end - position < CHUNK ? end - position : CHUNK;

    if (position < HEAD) {
        memcpy(wanted, template->head, size);
    } else if (read_at(template->fd, wanted, size, position)) {
        (void)fail("cannot read the template %s: %s", template->path, strerror(errno));
        return 0;
    }
    return size;
}

/* Writes the bytes from `start` to `end`, and reads them back from the disk itself. */
static int put(const struct disk *disk, const struct template *template, unsigned long start,
               unsigned long end)
{
    size_t size;

    for (unsigned long position = start; position < end; position += size) {
        size = next_part(template, position, end);
        if (!size)
            return -1;
        fail_note("; the disk may have been changed", CHANGED);
        if (write_at(disk->fd, wanted, size, position))
            return fail("cannot write to %s: %s", disk->name, strerror(errno));
    }
    if (fsync(disk->fd))
        return fail("cannot write to %s: %s", disk->name, strerror(errno));
    if (disk_flush(disk))
        return -1;
    for (unsigned long position = start; position < end; position += size) {
        size = next_part(template, position, end);
        if (!size)
            return -1;
        if (read_at(disk->fd, found, size, position))
            return fail("cannot read %s back: %s", disk->name, strerror(errno));
        if (memcmp(found, wanted, size))
            return fail("%s does not have what was written to it", disk->name);
    }
    return 0;
}

int disk_write(const struct disk *disk, struct template *template)
{
    template_resize(template, disk->size / SECTOR);
    if (template_identify(template))
        return -1;
    /* The partition table comes last: before it, the disk has none. */
    if (put(disk, template, HEAD, template->size) || put(disk, template, 0, HEAD))
        return -1;
    if (ioctl(disk->fd, BLKRRPART, NULL))
        return fail("the kernel does not read the new partition table of %s: %s", disk->name,
                    strerror(errno));
    return 0;
}
