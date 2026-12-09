/* File kinds, under the usual names, for outside code we borrow. GS/OS's
 * own file calls are in gs.h; there is no stat() here (yet). */
#ifndef GS_SYS_STAT_H
#define GS_SYS_STAT_H

#include <sys/types.h>

#define S_IFMT   0170000
#define S_IFDIR  0040000
#define S_IFREG  0100000
#define S_IFLNK  0120000
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#define S_ISLNK(m) (((m) & S_IFMT) == S_IFLNK)

struct stat {
    mode_t st_mode;
    off_t  st_size;
    time_t st_atime, st_mtime, st_ctime;
};
int stat(const char *path, struct stat *st);
int fstat(int fd, struct stat *st);

#define S_IRWXU 0700
#define S_IRUSR 0400
#define S_IWUSR 0200
#define S_IXUSR 0100
#define S_IRWXG 0070
#define S_IRWXO 0007
int mkdir(const char *path, mode_t mode);
int fstatat(int dirfd, const char *name, struct stat *st, int flags);

#endif
