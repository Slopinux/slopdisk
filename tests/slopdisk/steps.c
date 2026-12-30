/*
 * slopdisk without a disk, for test_steps.py: the program's own sources are compiled with
 * replace.h, so that what they do to files and disks ends here. The template comes from standard
 * input. The disk vda is memory: `cache` is what the kernel would answer, `medium` what the disk
 * really has. fsync copies the first to the second, and BLKFLSBUF the second to the first.
 *
 * usage: slopdisk-steps [NAME=VALUE...] -- ARGUMENTS OF SLOPDISK
 *   fail=N, zero=N, short=N, interrupt=N   the call number N, from 1, fails, does nothing, does
 *                                          only a part, or is interrupted once
 *   errno=N        what fail=N gives, else EIO
 *   dirty=N        byte N of the disk is not zero
 *   corrupt=N      byte N changes when it has reached the disk
 *   others         see `settings`
 *
 * It prints one line for each step, `calls` with the name of each call, `medium` and then the
 * bytes of the disk.
 */
#define STEPS
#include <string.h>

#include "replace.h"

enum { TEMPLATE = 100, DISK, SYSFS_DEV, SYSFS_SIZE, DIRECTORY, MEMORY = 1 << 20, CALLS = 400 };

static unsigned char template[MEMORY], cache[MEMORY], medium[MEMORY];
static size_t template_size;
static int open_for, cached;
static size_t written_from = MEMORY, written_to;
static const char *names[CALLS];
static unsigned long calls;
/* The step that is not printed yet, because the next one may continue it. */
static const char *step;
static unsigned long step_from, step_to;

enum { FAIL, ZERO, SHORT, INTERRUPT, ERRNO, DIRTY, CORRUPT, SIZE, SECTOR, READONLY, TYPE,
       TEMPLATE_TYPE, TEMPLATE_SIZE, MAJOR, MINOR, SYSFS, TERMINAL, MAGIC, BLOCK, BLOCKS, MOUNTED,
       ROOT, SECTORS, SETTINGS };
static struct {
    const char *name;
    unsigned long value;
} settings[SETTINGS] = {
    [FAIL] = {"fail", 0}, [ZERO] = {"zero", 0}, [SHORT] = {"short", 0},
    [INTERRUPT] = {"interrupt", 0}, [ERRNO] = {"errno", EIO}, [DIRTY] = {"dirty", ~0UL},
    [CORRUPT] = {"corrupt", ~0UL}, [SIZE] = {"size", 0}, [SECTOR] = {"sector", 512},
    [READONLY] = {"readonly", 0}, [TYPE] = {"type", S_IFBLK},
    [TEMPLATE_TYPE] = {"template-type", S_IFREG}, [TEMPLATE_SIZE] = {"template-size", 0},
    /* The device of /dev/vda and of the mounted file system. */
    [MAJOR] = {"major", 300}, [MINOR] = {"minor", 517},
    /* 1: the file in /sys is empty, 2: it has no number, 3: its number is too large, 4: no line end,
     * 5: only a line end */
    [SYSFS] = {"sysfs", 0}, [TERMINAL] = {"terminal", 0},
    [MAGIC] = {"magic", 0xef53}, [BLOCK] = {"block", 4096}, [BLOCKS] = {"blocks", 100},
    [MOUNTED] = {"mounted", 1}, [ROOT] = {"root", 0}, [SECTORS] = {"sectors", 8007},
};
#define SET(name) (settings[name].value)

static void broken(const char *what)
{
    (void)printf("broken: %s\n", what);
    (void)fflush(stdout);
    _exit(99);
}

static void end_step(void)
{
    if (step && printf("%s %lu %lu\n", step, step_from, step_to) < 0)
        _exit(99);
    step = NULL;
}

static void say(const char *what)
{
    end_step();
    if (printf("%s\n", what) < 0)
        _exit(99);
}

static void part(const char *what, size_t from, size_t size)
{
    if (!step || strcmp(step, what) || step_to != from) {
        end_step();
        step = what;
        step_from = from;
    }
    step_to = from + size;
}

/* Counts a call. 1 if it must fail; errno is then set. */
static int fails(const char *name)
{
    if (calls == CALLS)
        broken("too many calls");
    if (strcmp(name, "read-disk") && strcmp(name, "read-template") && strcmp(name, "write"))
        end_step();
    names[calls++] = name;
    if (calls == SET(INTERRUPT))
        errno = EINTR;
    else if (calls == SET(FAIL))
        errno = (int)SET(ERRNO);
    else
        return 0;
    return 1;
}

int test_open(const char *path, int flags)
{
    int fd = -1;

    if (strcmp(path, "template") == 0 && flags == (O_RDONLY | O_NOFOLLOW | O_NONBLOCK)) {
        fd = TEMPLATE;
    } else if (strcmp(path, "/dev/vda") == 0 &&
               (flags & ~O_ACCMODE) == (O_EXCL | O_NOFOLLOW)) {
        fd = DISK;
        open_for = flags & O_ACCMODE;
        say(open_for == O_RDWR ? "open disk to write" : "open disk to read");
    } else if (strcmp(path, "/sys/block/vda/dev") == 0 && flags == O_RDONLY) {
        fd = SYSFS_DEV;
    } else if (strcmp(path, "/sys/dev/block/300:517/size") == 0 && flags == O_RDONLY) {
        fd = SYSFS_SIZE;
    } else if (strcmp(path, "/mnt") == 0 && flags == (O_RDONLY | O_DIRECTORY | O_NOFOLLOW)) {
        fd = DIRECTORY;
    } else {
        broken(path);
    }
    return fails(fd == TEMPLATE ? "open-template" : fd == DISK ? "open-disk" :
                 fd == DIRECTORY ? "open-directory" : "open-sysfs") ? -1 : fd;
}

int test_close(int fd)
{
    return fails(fd == TEMPLATE ? "close-template" : fd == DISK ? "close-disk" :
                 fd == DIRECTORY ? "close-directory" : "close-sysfs") ? -1 : 0;
}

int test_fstat(int fd, struct stat *st)
{
    memset(st, 0, sizeof *st);
    if (fd == TEMPLATE) {
        st->st_mode = (mode_t)SET(TEMPLATE_TYPE) | 0644;
        st->st_size = SET(TEMPLATE_SIZE) ? (off_t)SET(TEMPLATE_SIZE) : (off_t)template_size;
    } else if (fd == DISK) {
        st->st_mode = (mode_t)SET(TYPE) | 0600;
        st->st_rdev = makedev(SET(MAJOR), SET(MINOR));
    } else if (fd == DIRECTORY) {
        st->st_dev = makedev(SET(MAJOR), SET(MINOR));
        st->st_ino = 2;
    } else {
        broken("fstat");
    }
    return fails("fstat") ? -1 : 0;
}

int test_fstatat(int fd, const char *path, struct stat *st, int flags)
{
    if (fd != DIRECTORY || strcmp(path, "..") || flags)
        broken("fstatat");
    memset(st, 0, sizeof *st);
    st->st_dev = SET(MOUNTED) && !SET(ROOT) ? 1 : makedev(SET(MAJOR), SET(MINOR));
    st->st_ino = SET(ROOT) ? 2 : 77;
    return fails("fstatat") ? -1 : 0;
}

int test_fstatfs(int fd, struct statfs *fs)
{
    if (fd != DIRECTORY)
        broken("fstatfs");
    memset(fs, 0, sizeof *fs);
    fs->f_type = (long)SET(MAGIC);
    fs->f_bsize = (long)SET(BLOCK);
    fs->f_blocks = SET(BLOCKS);
    return fails("fstatfs") ? -1 : 0;
}

int test_ioctl(int fd, unsigned long request, void *argument)
{
    if (fd == DIRECTORY && request == 0x40086610) {     /* EXT4_IOC_RESIZE_FS */
        end_step();
        if (printf("grow to %lu\n", *(unsigned long *)argument) < 0)
            _exit(99);
        return fails("grow") ? -1 : 0;
    }
    if (fd != DISK)
        broken("ioctl of something else");
    if (request == 0x1268) {                            /* BLKSSZGET */
        *(int *)argument = (int)SET(SECTOR);
        return fails("sector") ? -1 : 0;
    }
    if (request == 0x125e) {                            /* BLKROGET */
        *(int *)argument = (int)SET(READONLY);
        return fails("readonly") ? -1 : 0;
    }
    if (request == 0x80081272) {                        /* BLKGETSIZE64 */
        *(unsigned long *)argument = SET(SIZE);
        return fails("size") ? -1 : 0;
    }
    if (request == 0x1261) {                            /* BLKFLSBUF */
        say("flush");
        if (fails("flush"))
            return -1;
        memcpy(cache, medium, sizeof cache);
        cached = 0;
        return 0;
    }
    if (request != 0x125f || open_for != O_RDWR)          /* BLKRRPART */
        broken("ioctl");
    say("read partition table");
    return fails("table") ? -1 : 0;
}

/* How much of a read or write is done, or -1. */
static ssize_t amount(const char *name, size_t size)
{
    if (fails(name))
        return -1;
    return calls == SET(ZERO) ? 0 : calls == SET(SHORT) ? (ssize_t)(size / 2) : (ssize_t)size;
}

ssize_t test_pread(int fd, void *buffer, size_t size, off_t position)
{
    size_t from = (size_t)position;

    if (fd == SYSFS_DEV || fd == SYSFS_SIZE) {
        static const char *const bad[] = {"", "x\n", "99999999999999999999\n", "8", "\n"};
        char text[32];
        int length = SET(SYSFS) ? snprintf(text, sizeof text, "%s", bad[SET(SYSFS) - 1]) :
                     fd == SYSFS_DEV ? snprintf(text, sizeof text, "300:517\n") :
                     snprintf(text, sizeof text, "%lu\n", SET(SECTORS));
        if (position || length < 0 || (size_t)length > size)
            broken("read of sysfs");
        memcpy(buffer, text, (size_t)length);
        return fails("read-sysfs") ? -1 : length;
    }
    if (fd == TEMPLATE) {
        if (from > template_size || size > template_size - from)
            broken("read behind the template");
        ssize_t done = amount("read-template", size);
        if (done > 0)
            memcpy(buffer, template + from, (size_t)done);
        return done;
    }
    if (fd != DISK || from > SET(SIZE) || size > SET(SIZE) - from ||
        from + size > sizeof cache)
        broken("read");
    ssize_t done = amount("read-disk", size);
    if (done > 0) {
        memcpy(buffer, cache + from, (size_t)done);
        part(cached ? "read from memory" : "read", from, (size_t)done);
    }
    return done;
}

ssize_t test_pwrite(int fd, const void *buffer, size_t size, off_t position)
{
    size_t from = (size_t)position;

    if (fd != DISK || open_for != O_RDWR || from > SET(SIZE) || size > SET(SIZE) - from)
        broken("write");
    ssize_t done = amount("write", size);
    if (done > 0) {
        size_t to = from + (size_t)done;
        memcpy(cache + from, buffer, (size_t)done);
        part("write", from, (size_t)done);
        written_from = from < written_from ? from : written_from;
        written_to = to > written_to ? to : written_to;
        cached = 1;
    }
    return done;
}

int test_fsync(int fd)
{
    if (fd != DISK)
        broken("fsync");
    say("fsync");
    if (fails("fsync"))
        return -1;
    memcpy(medium, cache, sizeof medium);
    if (SET(CORRUPT) >= written_from && SET(CORRUPT) < written_to)
        medium[SET(CORRUPT)] ^= 0x10;
    written_from = MEMORY;
    written_to = 0;
    return 0;
}

int test_isatty(int fd)
{
    if (fd != 2)
        broken("isatty");
    return SET(TERMINAL) != 0;
}

int test_fflush(FILE *stream)
{
    int result = fflush(stream);
    return fails("fflush") ? -1 : result;
}

ssize_t test_getrandom(void *buffer, size_t size, unsigned int flags)
{
    if (size != 4 || flags)
        broken("getrandom");
    memcpy(buffer, "\x04\x03\x02\x01", size);
    return fails("random") ? -1 : (ssize_t)size;
}

static int set(const char *text)
{
    for (int i = 0; i < SETTINGS; ++i) {
        size_t length = strlen(settings[i].name);
        if (strncmp(text, settings[i].name, length) || text[length] != '=')
            continue;
        settings[i].value = 0;
        for (const char *digit = text + length + 1; *digit; ++digit) {
            if (*digit < '0' || *digit > '9')
                return -1;
            settings[i].value = settings[i].value * 10 + (unsigned long)(*digit - '0');
        }
        return 0;
    }
    return -1;
}

int main(int argc, char *argv[])
{
    int first = 1;
    ssize_t got;

    for (; first < argc && strcmp(argv[first], "--"); ++first)
        if (set(argv[first]))
            broken(argv[first]);
    if (first == argc)
        broken("no --");
    while (template_size < sizeof template &&
           (got = read(0, template + template_size, sizeof template - template_size)) > 0)
        template_size += (size_t)got;
    if (SET(DIRTY) < sizeof cache)
        cache[SET(DIRTY)] = medium[SET(DIRTY)] = 0x40;

    int result = slopdisk_main(argc - first, argv + first);

    say("calls");
    for (unsigned long i = 0; i < calls; ++i)
        say(names[i]);
    say("medium");
    size_t size = SET(SIZE) < sizeof medium ? SET(SIZE) : sizeof medium;
    if (fwrite(medium, 1, size, stdout) != size || fflush(stdout))
        _exit(99);
    return result;
}
