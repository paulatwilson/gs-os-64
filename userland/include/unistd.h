/* The standard calls on descriptors, for code we borrow. A socket's
 * descriptor (64 and up) goes to the sockets code; others are files. */
#ifndef GS_UNISTD_H
#define GS_UNISTD_H

#include <sys/types.h>

#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif

ssize_t read(int fd, void *buf, size_t len);
ssize_t write(int fd, const void *buf, size_t len);
int     close(int fd);
unsigned sleep(unsigned seconds);
int     usleep(unsigned long us);
int     gethostname(char *name, size_t len);
pid_t   getpid(void);
int     getlogin_r(char *name, size_t len);

/* Files and folders by path (userland/lib/posix.c). */
#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4
int     access(const char *path, int mode);   /* is it there? (GS/OS checks rights on use) */
int     unlink(const char *path);
int     rmdir(const char *path);
int     unlinkat(int dirfd, const char *name, int flags);

#define _POSIX_TIMERS 200809L          /* clock_gettime (time.h) */
#define _POSIX_MONOTONIC_CLOCK 200809L

#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif
off_t   lseek(int fd, off_t offset, int whence);   /* GS/OS files don't seek: -1, ESPIPE */

#endif
