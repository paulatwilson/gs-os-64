#ifndef GS_FCNTL_H
#define GS_FCNTL_H

#define F_GETFD    1
#define F_SETFD    2
#define F_GETFL    3
#define F_SETFL    4
#define FD_CLOEXEC 1
#define O_NONBLOCK 04000
#define O_RDONLY   0
#define O_WRONLY   1
#define O_RDWR     2
#define O_ACCMODE  3
#define O_CREAT    0100
#define O_EXCL     0200
#define O_TRUNC    01000
#define O_APPEND   02000
#define O_SYNC     04010000
#define O_DIRECTORY 0200000

int fcntl(int fd, int cmd, ...);

#define AT_FDCWD            (-100)
#define AT_SYMLINK_NOFOLLOW 0x100
#define AT_REMOVEDIR        0x200

#ifndef O_CREAT
#define O_CREAT    0100
#define O_TRUNC    01000
#define O_EXCL     0200
#define O_APPEND   02000
#endif
int open(const char *path, int flags, ...);   /* a GS/OS file (userland/lib/posix.c) */

#endif
