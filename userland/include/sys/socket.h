/* Sockets: the standard calls, for GS/OS's own programs and for code we
 * borrow (docs/network-spec.md). They talk to netserver; numbers are
 * Linux's. A socket's descriptor is 64 and up, apart from files'. */
#ifndef GS_SYS_SOCKET_H
#define GS_SYS_SOCKET_H

#include <sys/types.h>
#include <sys/uio.h>

typedef unsigned int   socklen_t;
typedef unsigned short sa_family_t;

#define AF_UNSPEC   0
#define AF_INET     2
#define AF_INET6    10
#define PF_UNSPEC   AF_UNSPEC
#define PF_INET     AF_INET
#define PF_INET6    AF_INET6

#define SOCK_STREAM 1
#define SOCK_DGRAM  2
#define SOCK_NONBLOCK 04000
#define SOCK_CLOEXEC  02000000

#define SOL_SOCKET   1
#define SOL_TCP      6      /* the same as IPPROTO_TCP, as on Linux */
#define SO_REUSEADDR 2
#define SO_TYPE      3
#define SO_ERROR     4
#define SO_BROADCAST 6
#define SO_SNDBUF    7
#define SO_RCVBUF    8
#define SO_KEEPALIVE 9
#define SO_LINGER    13
#define SO_REUSEPORT 15
#define SO_RCVTIMEO  20
#define SO_SNDTIMEO  21

#define MSG_PEEK     0x02
#define MSG_DONTWAIT 0x40
#define MSG_WAITALL  0x100
#define MSG_NOSIGNAL 0x4000

#define SHUT_RD   0
#define SHUT_WR   1
#define SHUT_RDWR 2

#define SOMAXCONN 8

struct sockaddr {
    sa_family_t sa_family;
    char        sa_data[14];
};

struct sockaddr_storage {
    sa_family_t ss_family;
    char        ss_data[126];
} __attribute__((aligned(8)));

struct linger {
    int l_onoff;
    int l_linger;
};

struct msghdr {
    void         *msg_name;
    socklen_t     msg_namelen;
    struct iovec *msg_iov;
    size_t        msg_iovlen;
    void         *msg_control;
    size_t        msg_controllen;
    int           msg_flags;
};

int     socket(int family, int type, int protocol);
int     bind(int fd, const struct sockaddr *addr, socklen_t len);
int     connect(int fd, const struct sockaddr *addr, socklen_t len);
int     listen(int fd, int backlog);
int     accept(int fd, struct sockaddr *addr, socklen_t *len);
ssize_t send(int fd, const void *buf, size_t len, int flags);
ssize_t recv(int fd, void *buf, size_t len, int flags);
ssize_t sendto(int fd, const void *buf, size_t len, int flags, const struct sockaddr *to, socklen_t tolen);
ssize_t recvfrom(int fd, void *buf, size_t len, int flags, struct sockaddr *from, socklen_t *fromlen);
int     shutdown(int fd, int how);
int     getsockopt(int fd, int level, int name, void *value, socklen_t *len);
int     setsockopt(int fd, int level, int name, const void *value, socklen_t len);
int     getsockname(int fd, struct sockaddr *addr, socklen_t *len);
int     getpeername(int fd, struct sockaddr *addr, socklen_t *len);

#endif
