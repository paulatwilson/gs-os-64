#ifndef GS_SYS_SELECT_H
#define GS_SYS_SELECT_H

#include <sys/time.h>

#define FD_SETSIZE 128
typedef struct { unsigned long bits[FD_SETSIZE / 64]; } fd_set;
#define FD_ZERO(s)     __builtin_memset((s), 0, sizeof(fd_set))
#define FD_SET(fd, s)  ((s)->bits[(fd) / 64] |= 1ul << ((fd) % 64))
#define FD_CLR(fd, s)  ((s)->bits[(fd) / 64] &= ~(1ul << ((fd) % 64)))
#define FD_ISSET(fd, s) (((s)->bits[(fd) / 64] >> ((fd) % 64)) & 1)

int select(int count, fd_set *readable, fd_set *writable, fd_set *failed, struct timeval *timeout);

#endif
