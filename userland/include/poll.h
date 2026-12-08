#ifndef GS_POLL_H
#define GS_POLL_H

struct pollfd {
    int   fd;
    short events;
    short revents;
};
typedef unsigned long nfds_t;

#define POLLIN   0x001
#define POLLPRI  0x002
#define POLLOUT  0x004
#define POLLERR  0x008
#define POLLHUP  0x010
#define POLLNVAL 0x020

/* timeout in ms; -1 waits as long as it takes. */
int poll(struct pollfd *fds, nfds_t count, int timeout);

#endif
