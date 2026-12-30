/* Read before each source of slopdisk in the host test: every function that reaches a file or
 * the system is one of steps.c. */
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <unistd.h>

int slopdisk_main(int argc, char *argv[]);
int test_open(const char *path, int flags);
int test_close(int fd);
int test_fstat(int fd, struct stat *st);
int test_fstatat(int fd, const char *path, struct stat *st, int flags);
int test_fstatfs(int fd, struct statfs *fs);
int test_ioctl(int fd, unsigned long request, void *argument);
ssize_t test_pread(int fd, void *buffer, size_t size, off_t position);
ssize_t test_pwrite(int fd, const void *buffer, size_t size, off_t position);
int test_fsync(int fd);
int test_isatty(int fd);
int test_fflush(FILE *stream);
ssize_t test_getrandom(void *buffer, size_t size, unsigned int flags);

#ifndef STEPS
#define main slopdisk_main
#define open test_open
#define close test_close
#define fstat test_fstat
#define fstatat test_fstatat
#define fstatfs test_fstatfs
#define ioctl test_ioctl
#define pread test_pread
#define pwrite test_pwrite
#define fsync test_fsync
#define isatty test_isatty
#define fflush test_fflush
#define getrandom test_getrandom
#endif
