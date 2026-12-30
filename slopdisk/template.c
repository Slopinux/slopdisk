/* The template: the start of a disk with an MBR, a partition 1 and a last partition 2. */
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/random.h>
#include <sys/stat.h>

#include "slopdisk.h"

enum {
    IDENTIFIER = 440,   /* four bytes, from which Linux makes PARTUUID */
    TABLE = 446,        /* the four entries of the MBR, 16 bytes each */
    ENTRY = 16,
    TYPE_LINUX = 0x83
};
#define LARGEST_TEMPLATE (4UL << 30)

static unsigned long number(const unsigned char *bytes)
{
    return bytes[0] | (unsigned long)bytes[1] << 8 | (unsigned long)bytes[2] << 16 |
           (unsigned long)bytes[3] << 24;
}

/* What is wrong with the partition table, or NULL. */
static const char *check_table(struct template *template)
{
    static const unsigned char unused[2 * ENTRY];
    const unsigned char *first = template->head + TABLE, *last = first + ENTRY;
    unsigned long first_start = number(first + 8), first_length = number(first + 12);
    unsigned long last_start = number(last + 8), last_length = number(last + 12);

    if (template->head[510] != 0x55 || template->head[511] != 0xaa)
        return "it has no MBR signature";
    if (!first[4] || !first_length || !last[4] || !last_length ||
        memcmp(last + ENTRY, unused, sizeof unused))
        return "its MBR does not have exactly partitions 1 and 2";
    if (last[4] != TYPE_LINUX)
        return "its partition 2 is not of type 0x83";
    if (first_start == 0 || first_start + first_length > last_start)
        return "its partitions overlap or are not in order";
    if (last_start + last_length != template->size / SECTOR)
        return "its partition 2 does not end where the file ends";
    template->last_start = last_start;
    return NULL;
}

int template_open(struct template *template, const char *path)
{
    struct stat st;

    template->path = path;
    /* O_NONBLOCK: a FIFO is refused, not waited for. */
    template->fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (template->fd < 0)
        return fail("cannot open the template %s: %s", path, strerror(errno));
    if (fstat(template->fd, &st))
        return fail("cannot examine the template %s: %s", path, strerror(errno));
    if (!S_ISREG(st.st_mode))
        return fail("the template %s is not a regular file", path);
    template->size = (unsigned long)st.st_size;
    if (template->size <= HEAD || template->size > LARGEST_TEMPLATE || template->size % SECTOR)
        return fail("the template %s has %lu bytes; it must be whole sectors of %d bytes, "
                    "more than %d bytes and at most %lu", path, template->size, SECTOR, HEAD,
                    LARGEST_TEMPLATE);
    if (read_at(template->fd, template->head, HEAD, 0))
        return fail("cannot read the template %s: %s", path, strerror(errno));
    const char *problem = check_table(template);
    if (problem)
        return fail("the template %s cannot be used: %s", path, problem);
    return 0;
}

void template_resize(struct template *template, unsigned long sectors)
{
    unsigned long length = sectors - template->last_start;
    unsigned char *field = template->head + TABLE + ENTRY + 12;

    for (int i = 0; i < 4; ++i)
        field[i] = (unsigned char)(length >> 8 * i);
}

int template_identify(struct template *template)
{
    /* So few bytes are never given in parts. */
    if (getrandom(template->head + IDENTIFIER, 4, 0) != 4)
        return fail("cannot make an identifier for the disk: %s", strerror(errno));
    template->head[IDENTIFIER] |= 1;    /* 0 means that there is none */
    return 0;
}
