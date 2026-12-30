#ifndef SLOPDISK_H
#define SLOPDISK_H

#include <stddef.h>

enum {
    SECTOR = 512,
    CHANGED = 3,    /* the exit status when the disk may have been changed */
    HEAD = 4096,    /* the start of the disk with the partition table, which is written last */
    CHUNK = 65536   /* bytes of one read or write */
};

struct template {
    const char *path;
    int fd;
    unsigned long size;
    unsigned long last_start;       /* first sector of partition 2 */
    unsigned char head[HEAD];       /* its first bytes, as checked */
};

struct disk {
    const char *name;
    int fd;
    unsigned long size;
};

/* Every function returns 0, or -1 after it has said what is wrong. The *_at functions and
 * read_text only set errno. */

/* io.c. fail() prints one line, which ends with the note, and returns -1. The program then ends with
 * fail_status. */
extern int fail_status;
void fail_note(const char *note, int status);
int fail(const char *format, ...) __attribute__((format(printf, 1, 2)));
int read_at(int fd, void *buffer, size_t size, unsigned long position);
int write_at(int fd, const void *buffer, size_t size, unsigned long position);
int read_text(const char *path, char *text, size_t size);
/* Reads a decimal number that `end` follows, and moves *text behind that. No message. */
int parse_number(const char **text, char end, unsigned long *number);

/* template.c */
int template_open(struct template *template, const char *path);
/* Gives partition 2 in `head` everything up to a disk's end. */
void template_resize(struct template *template, unsigned long sectors);
/* Gives `head` a random disk identifier. */
int template_identify(struct template *template);

/* disk.c. `access` is O_RDONLY or O_RDWR; the disk is always opened exclusively. */
int disk_open(struct disk *disk, const char *name, int access);
int disk_check(struct disk *disk, const struct template *template);
int disk_flush(const struct disk *disk);
int disk_close(const struct disk *disk);

/* write.c. The disk must have passed disk_check. */
int disk_write(const struct disk *disk, struct template *template);

/* grow.c */
int grow(const char *directory);

#endif
