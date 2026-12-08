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

#endif
