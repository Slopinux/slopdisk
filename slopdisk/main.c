/* slopdisk: prepares an empty disk for Slopinux (docs/slopdisk/README.md). */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "slopdisk.h"

/* The result is one line. If nobody can get it, that is a failure too. */
static int report(const struct disk *disk, const char *what)
{
    if (printf("%s is %s: %lu bytes (%lu MiB)\n", disk->name, what, disk->size,
               disk->size >> 20) < 0 || fflush(stdout))
        return fail("cannot write to standard output: %s", strerror(errno));
    return 0;
}

static int prepare(const char *path, const char *name, int write)
{
    static struct template template;
    struct disk disk;

    if (write)
        fail_note("; the disk was not changed", 1);
    if (template_open(&template, path) || disk_open(&disk, name, write ? O_RDWR : O_RDONLY) ||
        disk_check(&disk, &template) || (write && disk_write(&disk, &template)) ||
        disk_close(&disk))
        return -1;
    if (close(template.fd))
        return fail("cannot close the template %s: %s", path, strerror(errno));
    if (write)
        fail_note("; the disk was written completely", CHANGED);
    return report(&disk, write ? "written and compared" : "empty");
}

static int flush(const char *name)
{
    struct disk disk;

    return disk_open(&disk, name, O_RDONLY) || disk_flush(&disk) || disk_close(&disk) ? -1 : 0;
}

int main(int argc, char *argv[])
{
    int result;

    if (argc == 4 && strcmp(argv[1], "check") == 0) {
        result = prepare(argv[2], argv[3], 0);
    } else if (argc == 4 && strcmp(argv[1], "write") == 0) {
        result = prepare(argv[2], argv[3], 1);
    } else if (argc == 3 && strcmp(argv[1], "grow") == 0) {
        result = grow(argv[2]);
    } else if (argc == 3 && strcmp(argv[1], "flush") == 0) {
        result = flush(argv[2]);
    } else {
        (void)fprintf(stderr, "usage: slopdisk check TEMPLATE DISK\n"
                              "       slopdisk write TEMPLATE DISK\n"
                              "       slopdisk grow DIR\n"
                              "       slopdisk flush DISK\n");
        return 2;
    }
    return result ? fail_status : 0;
}
