/* Messages, and reads and writes that are complete or fail. */
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>

#include "slopdisk.h"

static const char *note = "";
int fail_status = 1;

void fail_note(const char *text, int status)
{
    note = text;
    fail_status = status;
}

int fail(const char *format, ...)
{
    va_list values;

    (void)fprintf(stderr, "slopdisk: ");
    va_start(values, format);
    (void)vfprintf(stderr, format, values);
    va_end(values);
    (void)fprintf(stderr, "%s\n", note);
    return -1;
}

int read_at(int fd, void *buffer, size_t size, unsigned long position)
{
    unsigned char *next = buffer;

    while (size > 0) {
        ssize_t done = pread(fd, next, size, (off_t)position);
        if (done < 0 && errno == EINTR)
            continue;
        if (done == 0)
            errno = EIO;
        if (done <= 0)
            return -1;
        next += done;
        size -= (size_t)done;
        position += (size_t)done;
    }
    return 0;
}

int write_at(int fd, const void *buffer, size_t size, unsigned long position)
{
    const unsigned char *next = buffer;

    while (size > 0) {
        ssize_t done = pwrite(fd, next, size, (off_t)position);
        if (done < 0 && errno == EINTR)
            continue;
        if (done == 0)
            errno = EIO;
        if (done <= 0)
            return -1;
        next += done;
        size -= (size_t)done;
        position += (size_t)done;
    }
    return 0;
}

int read_text(const char *path, char *text, size_t size)
{
    ssize_t done;
    int fd = open(path, O_RDONLY);

    if (fd < 0)
        return -1;
    /* A file of sysfs gives everything at once. */
    do
        done = pread(fd, text, size - 1, 0);
    while (done < 0 && errno == EINTR);
    int error = errno;
    (void)close(fd);
    errno = error;
    if (done < 0)
        return -1;
    text[done] = '\0';
    return 0;
}

int parse_number(const char **text, char end, unsigned long *number)
{
    const char *next = *text;
    unsigned long value = 0;

    if (*next < '0' || *next > '9')
        return -1;
    for (; *next >= '0' && *next <= '9'; ++next) {
        if (value > (~0UL - 9) / 10)
            return -1;
        value = value * 10 + (unsigned long)(*next - '0');
    }
    if (*next != end)
        return -1;
    *text = next + 1;
    *number = value;
    return 0;
}
