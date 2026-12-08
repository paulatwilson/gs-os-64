/* libgs: the standard sockets calls, through netserver
 * (docs/network-spec.md; the layout is userland/include/gs_netproto.h).
 *
 * The first time a program uses the network it makes a share (its
 * area: a little state, then a receive and a send ring for each
 * socket), gives it to netserver and says hello. After that:
 *
 *   - Requests (socket, connect, listen, close, names, ping) are letters
 *     to netserver, one at a time; the answer comes in the area and our
 *     bell (GS_NET_CLIENT_BELL) rings.
 *   - Data goes straight into and out of the rings. After changing one
 *     we "kick" netserver, so it looks.
 *   - Waiting (recv with nothing there, poll) waits on the same bell.
 *
 * A socket's descriptor is GS_SOCKET_FD + its number in the area, so it
 * never clashes with a file's; read, write and close send each to the
 * right place. */

#include "gs.h"
#include "gs_net.h"
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <sys/select.h>

#define GS_SOCKET_FD   64
#define REQUEST_WAIT   10000           /* ms: netserver is gone if it takes longer */
#define WAIT_FOREVER   (~0ull)

static struct gs_net_area *area;
static int area_share = -1;
static u32 seq;
static bool nonblocking[GS_NET_SOCKETS];
static bool in_use[GS_NET_SOCKETS];    /* ours: handed out and not yet closed */
static u8 kinds[GS_NET_SOCKETS];       /* GS_NETS_..., for recvfrom and sendto */

const struct in6_addr in6addr_any = IN6ADDR_ANY_INIT;

static int fail(int e)
{
    errno = e;
    return -1;
}

/* ---- Talking to netserver ---- */

static void forget_area(void)
{
    if (area_share >= 0)
        gs_share_drop(area_share);
    area = NULL;
    area_share = -1;
    memset(in_use, 0, sizeof(in_use));
}

static int post(const struct gs_net_request *r)
{
    for (int tries = 0; tries < 200; tries++) {
        int e = gs_box_post(GS_NETSERVER_BOX, r, sizeof(*r));
        if (e != GS_ERR_BOX_FULL)
            return e;
        gs_sleep(5);                   /* its letterbox is full: it's busy */
    }
    return GS_ERR_BOX_FULL;
}

/* Wait for our bell until ready(arg) or `ms` pass. */
static bool wait_until(bool (*ready)(void *), void *arg, u64 ms)
{
    u64 start = gs_uptime();
    for (;;) {
        if (ready(arg))
            return true;
        u64 gone = gs_uptime() - start;
        if (ms != WAIT_FOREVER && gone >= ms)
            return false;
        u64 nap = ms == WAIT_FOREVER ? 1000 : ms - gone;
        if (nap > 1000)
            nap = 1000;                /* look again now and then anyway */
        gs_bell_wait(GS_BELL(GS_NET_CLIENT_BELL), nap);
    }
}

static bool answered(void *arg)
{
    return __atomic_load_n(&area->done, __ATOMIC_ACQUIRE) == *(u32 *)arg;
}

/* Send a request and wait for its answer: >= 0, or -errno. */
static int ask(struct gs_net_request *r)
{
    r->seq = ++seq;
    if (!r->seq)
        r->seq = ++seq;
    if (post(r) < 0)
        return -ENETDOWN;
    if (!wait_until(answered, &r->seq, REQUEST_WAIT)) {
        forget_area();                 /* netserver has gone (or restarted): start again next time */
        return -ENETDOWN;
    }
    return area->result;
}

/* Make sure we've said hello. 0, or -errno. */
static int ensure(void)
{
    if (area)
        return 0;
    int netserver = gs_box_owner(GS_NETSERVER_BOX);
    if (netserver < 0)
        return -ENETDOWN;
    struct gs_share_info info;
    int share = gs_share_make(GS_NET_AREA_BYTES, &info);
    if (share < 0)
        return -ENOMEM;
    if (gs_share_give(share, netserver, 0) < 0) {
        gs_share_drop(share);
        return -ENETDOWN;
    }
    area = (struct gs_net_area *)info.address;
    area_share = share;
    memset(area, 0, sizeof(*area));
    area->magic = GS_NET_MAGIC;
    area->version = 1;
    struct gs_net_request r;
    memset(&r, 0, sizeof(r));
    r.op = GS_NETP_HELLO;
    r.arg = (u32)share;
    int e = ask(&r);
    if (e < 0) {
        forget_area();
        return e;
    }
    return 0;
}

static int request(u32 op, int socket, u32 arg, const struct gs_net_addr *addr)
{
    int e = ensure();
    if (e < 0)
        return e;
    struct gs_net_request r;
    memset(&r, 0, sizeof(r));
    r.op = op;
    r.socket = socket;
    r.arg = arg;
    if (addr)
        r.addr = *addr;
    return ask(&r);
}

static void kick(void)
{
    if (area && !__atomic_exchange_n(&area->kick, 1, __ATOMIC_ACQ_REL)) {
        struct gs_net_request r;
        memset(&r, 0, sizeof(r));
        r.op = GS_NETP_KICK;
        gs_box_post(GS_NETSERVER_BOX, &r, sizeof(r));   /* if it's full, netserver sees the flag anyway */
    }
}

/* ---- Descriptors ---- */

static struct gs_net_socket *sock(int fd)
{
    int i = fd - GS_SOCKET_FD;
    if (!area || i < 0 || i >= GS_NET_SOCKETS || !in_use[i])
        return NULL;
    return &area->sockets[i];
}

static bool is_socket(int fd)
{
    return fd >= GS_SOCKET_FD && fd < GS_SOCKET_FD + GS_NET_SOCKETS;
}

static u32 state_of(struct gs_net_socket *s)
{
    return __atomic_load_n(&s->state, __ATOMIC_ACQUIRE);
}

static u32 rx_waiting(struct gs_net_socket *s)
{
    return __atomic_load_n(&s->rx.head, __ATOMIC_ACQUIRE) - s->rx.tail;
}

static u32 tx_room(struct gs_net_socket *s)
{
    return GS_NET_TX_BYTES - (s->tx.head - __atomic_load_n(&s->tx.tail, __ATOMIC_ACQUIRE));
}

static u8 *rx_ring(int i) { return (u8 *)area + GS_NET_RX_AT(i); }
static u8 *tx_ring(int i) { return (u8 *)area + GS_NET_TX_AT(i); }

static void rx_copy(int i, u32 from, void *to, u32 n)
{
    u32 at = from % GS_NET_RX_BYTES;
    u32 first = GS_NET_RX_BYTES - at < n ? GS_NET_RX_BYTES - at : n;
    memcpy(to, rx_ring(i) + at, first);
    memcpy((u8 *)to + first, rx_ring(i), n - first);
}

static void tx_copy(int i, u32 to_at, const void *from, u32 n)
{
    u32 at = to_at % GS_NET_TX_BYTES;
    u32 first = GS_NET_TX_BYTES - at < n ? GS_NET_TX_BYTES - at : n;
    memcpy(tx_ring(i) + at, from, first);
    memcpy(tx_ring(i), (const u8 *)from + first, n - first);
}

/* ---- Addresses ---- */

static int from_sockaddr(const struct sockaddr *sa, socklen_t len, struct gs_net_addr *a)
{
    memset(a, 0, sizeof(*a));
    if (!sa)
        return -EFAULT;
    if (sa->sa_family == AF_INET && len >= sizeof(struct sockaddr_in)) {
        const struct sockaddr_in *in = (const struct sockaddr_in *)sa;
        a->family = 4;
        a->port = ntohs(in->sin_port);
        memcpy(a->addr, &in->sin_addr, 4);
        return 0;
    }
    if (sa->sa_family == AF_INET6 && len >= sizeof(struct sockaddr_in6)) {
        const struct sockaddr_in6 *in6 = (const struct sockaddr_in6 *)sa;
        a->family = 6;
        a->port = ntohs(in6->sin6_port);
        a->scope = in6->sin6_scope_id;
        memcpy(a->addr, &in6->sin6_addr, 16);
        return 0;
    }
    return -EAFNOSUPPORT;
}

static void to_sockaddr(const struct gs_net_addr *a, struct sockaddr *sa, socklen_t *len)
{
    if (!sa || !len)
        return;
    struct sockaddr_storage st;
    memset(&st, 0, sizeof(st));
    socklen_t n;
    if (a->family == 6) {
        struct sockaddr_in6 *in6 = (struct sockaddr_in6 *)&st;
        in6->sin6_family = AF_INET6;
        in6->sin6_port = htons(a->port);
        in6->sin6_scope_id = a->scope;
        memcpy(&in6->sin6_addr, a->addr, 16);
        n = sizeof(*in6);
    } else {
        struct sockaddr_in *in = (struct sockaddr_in *)&st;
        in->sin_family = AF_INET;
        in->sin_port = htons(a->port);
        memcpy(&in->sin_addr, a->addr, 4);
        n = sizeof(*in);
    }
    memcpy(sa, &st, *len < n ? *len : n);
    *len = n;
}

void gs_net_addr_text(const struct gs_net_addr *a, char *out, usize max)
{
    if (a->family == 6)
        inet_ntop(AF_INET6, a->addr, out, (socklen_t)max);
    else if (a->family == 4)
        inet_ntop(AF_INET, a->addr, out, (socklen_t)max);
    else
        strlcpy(out, "none", max);
}

/* ---- The calls ---- */

int socket(int family, int type, int protocol)
{
    (void)protocol;
    bool nb = type & SOCK_NONBLOCK;
    type &= ~(SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (family != AF_INET && family != AF_INET6)
        return fail(EAFNOSUPPORT);
    if (type != SOCK_STREAM && type != SOCK_DGRAM)
        return fail(EPROTONOSUPPORT);
    int e = ensure();
    if (e < 0)
        return fail(-e);
    struct gs_net_request r;
    memset(&r, 0, sizeof(r));
    r.op = GS_NETP_SOCKET;
    r.arg = type == SOCK_STREAM ? GS_NETS_STREAM : GS_NETS_DGRAM;
    r.family = family == AF_INET6 ? 6 : 4;
    int i = ask(&r);
    if (i < 0)
        return fail(-i);
    if (i >= GS_NET_SOCKETS)
        return fail(EPROTO);
    in_use[i] = true;
    nonblocking[i] = nb;
    kinds[i] = (u8)r.arg;
    return GS_SOCKET_FD + i;
}

int bind(int fd, const struct sockaddr *addr, socklen_t len)
{
    if (!sock(fd))
        return fail(EBADF);
    struct gs_net_addr a;
    int e = from_sockaddr(addr, len, &a);
    if (!e)
        e = request(GS_NETP_BIND, fd - GS_SOCKET_FD, 0, &a);
    return e < 0 ? fail(-e) : 0;
}

static bool not_connecting(void *arg)
{
    return state_of(arg) != GS_SOCK_CONNECTING;
}

int connect(int fd, const struct sockaddr *addr, socklen_t len)
{
    struct gs_net_socket *s = sock(fd);
    if (!s)
        return fail(EBADF);
    if (state_of(s) == GS_SOCK_CONNECTING)
        return fail(EALREADY);
    if (state_of(s) == GS_SOCK_CONNECTED && kinds[fd - GS_SOCKET_FD] == GS_NETS_STREAM)
        return fail(EISCONN);
    struct gs_net_addr a;
    int e = from_sockaddr(addr, len, &a);
    if (!e)
        e = request(GS_NETP_CONNECT, fd - GS_SOCKET_FD, 0, &a);
    if (e < 0)
        return fail(-e);
    if (kinds[fd - GS_SOCKET_FD] == GS_NETS_DGRAM)
        return 0;
    if (nonblocking[fd - GS_SOCKET_FD] && state_of(s) == GS_SOCK_CONNECTING)
        return fail(EINPROGRESS);
    wait_until(not_connecting, s, WAIT_FOREVER);
    if (state_of(s) == GS_SOCK_CONNECTED)
        return 0;
    return fail(s->error ? s->error : ECONNREFUSED);
}

int listen(int fd, int backlog)
{
    if (!sock(fd))
        return fail(EBADF);
    int e = request(GS_NETP_LISTEN, fd - GS_SOCKET_FD, backlog > 0 ? (u32)backlog : 0, NULL);
    return e < 0 ? fail(-e) : 0;
}

static bool can_accept(void *arg)
{
    struct gs_net_socket *s = arg;
    return __atomic_load_n(&s->accept_head, __ATOMIC_ACQUIRE) != s->accept_tail ||
           state_of(s) != GS_SOCK_LISTENING;
}

int accept(int fd, struct sockaddr *addr, socklen_t *len)
{
    struct gs_net_socket *s = sock(fd);
    if (!s)
        return fail(EBADF);
    if (state_of(s) != GS_SOCK_LISTENING)
        return fail(EINVAL);
    if (!can_accept(s)) {
        if (nonblocking[fd - GS_SOCKET_FD])
            return fail(EAGAIN);
        wait_until(can_accept, s, WAIT_FOREVER);
    }
    if (state_of(s) != GS_SOCK_LISTENING)
        return fail(ECONNABORTED);
    int i = s->accept[s->accept_tail % GS_NET_BACKLOG];
    __atomic_store_n(&s->accept_tail, s->accept_tail + 1, __ATOMIC_RELEASE);
    if (i < 0 || i >= GS_NET_SOCKETS)
        return fail(EPROTO);
    in_use[i] = true;
    nonblocking[i] = false;
    kinds[i] = GS_NETS_STREAM;
    to_sockaddr(&area->sockets[i].remote, addr, len);
    return GS_SOCKET_FD + i;
}

static bool readable(void *arg)
{
    struct gs_net_socket *s = arg;
    return rx_waiting(s) || s->rx_done || state_of(s) == GS_SOCK_CLOSED;
}

static bool writable(void *arg)
{
    struct gs_net_socket *s = arg;
    u32 st = state_of(s);
    return (tx_room(s) && st != GS_SOCK_CONNECTING) || st == GS_SOCK_CLOSED;
}

ssize_t recvfrom(int fd, void *buf, size_t len, int flags, struct sockaddr *from, socklen_t *fromlen)
{
    struct gs_net_socket *s = sock(fd);
    if (!s)
        return fail(is_socket(fd) ? EBADF : ENOTSOCK);
    int i = fd - GS_SOCKET_FD;
    bool wait = !nonblocking[i] && !(flags & MSG_DONTWAIT);
    for (;;) {
        u32 waiting = rx_waiting(s);
        if (kinds[i] == GS_NETS_DGRAM && waiting >= sizeof(struct gs_net_datagram)) {
            struct gs_net_datagram d;
            rx_copy(i, s->rx.tail, &d, sizeof(d));
            u32 n = d.bytes < len ? d.bytes : (u32)len;
            rx_copy(i, s->rx.tail + sizeof(d), buf, n);
            to_sockaddr(&d.addr, from, fromlen);
            if (!(flags & MSG_PEEK)) {
                __atomic_store_n(&s->rx.tail, s->rx.tail + (u32)sizeof(d) + ((d.bytes + 3u) & ~3u),
                                 __ATOMIC_RELEASE);
                kick();
            }
            return n;
        }
        if (kinds[i] == GS_NETS_STREAM && waiting) {
            u32 n = waiting < len ? waiting : (u32)len;
            rx_copy(i, s->rx.tail, buf, n);
            if (!(flags & MSG_PEEK)) {
                __atomic_store_n(&s->rx.tail, s->rx.tail + n, __ATOMIC_RELEASE);
                kick();
            }
            if (from)
                to_sockaddr(&s->remote, from, fromlen);
            if ((flags & MSG_WAITALL) && n < len && wait) {
                ssize_t more = recvfrom(fd, (u8 *)buf + n, len - n, flags, NULL, NULL);
                return more > 0 ? (ssize_t)n + more : (ssize_t)n;
            }
            return n;
        }
        if (s->rx_done)
            return 0;                  /* the other end has finished */
        if (state_of(s) == GS_SOCK_CLOSED)
            return s->error ? fail(s->error) : 0;
        if (kinds[i] == GS_NETS_STREAM && state_of(s) == GS_SOCK_OPEN)
            return fail(ENOTCONN);
        if (!wait)
            return fail(EAGAIN);
        wait_until(readable, s, WAIT_FOREVER);
    }
}

ssize_t recv(int fd, void *buf, size_t len, int flags)
{
    return recvfrom(fd, buf, len, flags, NULL, NULL);
}

ssize_t sendto(int fd, const void *buf, size_t len, int flags, const struct sockaddr *to, socklen_t tolen)
{
    struct gs_net_socket *s = sock(fd);
    if (!s)
        return fail(is_socket(fd) ? EBADF : ENOTSOCK);
    int i = fd - GS_SOCKET_FD;
    bool wait = !nonblocking[i] && !(flags & MSG_DONTWAIT);

    if (kinds[i] == GS_NETS_DGRAM) {
        struct gs_net_datagram d;
        memset(&d, 0, sizeof(d));
        if (to) {
            int e = from_sockaddr(to, tolen, &d.addr);
            if (e < 0)
                return fail(-e);
        } else if (state_of(s) == GS_SOCK_CONNECTED) {
            d.addr = s->remote;
        } else {
            return fail(EDESTADDRREQ);
        }
        if (len > 65000)
            return fail(EMSGSIZE);
        d.bytes = (u32)len;
        u32 whole = (u32)sizeof(d) + (((u32)len + 3u) & ~3u);
        while (tx_room(s) < whole) {
            if (!wait)
                return fail(EAGAIN);
            wait_until(writable, s, WAIT_FOREVER);
        }
        u32 head = s->tx.head;
        tx_copy(i, head, &d, sizeof(d));
        tx_copy(i, head + sizeof(d), buf, (u32)len);
        __atomic_store_n(&s->tx.head, head + whole, __ATOMIC_RELEASE);
        kick();
        return (ssize_t)len;
    }

    size_t sent = 0;
    while (sent < len) {
        u32 st = state_of(s);
        if (st == GS_SOCK_CLOSED)
            return sent ? (ssize_t)sent : fail(s->error ? s->error : EPIPE);
        if (st != GS_SOCK_CONNECTED && st != GS_SOCK_CONNECTING)
            return fail(ENOTCONN);
        u32 room = st == GS_SOCK_CONNECTED ? tx_room(s) : 0;
        if (!room) {
            if (!wait)
                return sent ? (ssize_t)sent : fail(EAGAIN);
            wait_until(writable, s, WAIT_FOREVER);
            continue;
        }
        u32 n = len - sent < room ? (u32)(len - sent) : room;
        tx_copy(i, s->tx.head, (const u8 *)buf + sent, n);
        __atomic_store_n(&s->tx.head, s->tx.head + n, __ATOMIC_RELEASE);
        sent += n;
        kick();
    }
    return (ssize_t)sent;
}

ssize_t send(int fd, const void *buf, size_t len, int flags)
{
    return sendto(fd, buf, len, flags, NULL, 0);
}

static bool sent_all(void *arg)
{
    struct gs_net_socket *s = arg;
    return __atomic_load_n(&s->tx.tail, __ATOMIC_ACQUIRE) == s->tx.head || state_of(s) == GS_SOCK_CLOSED;
}

int shutdown(int fd, int how)
{
    struct gs_net_socket *s = sock(fd);
    if (!s)
        return fail(EBADF);
    if (how == SHUT_RD)
        return 0;
    wait_until(sent_all, s, 5000);
    int e = request(GS_NETP_SHUTDOWN, fd - GS_SOCKET_FD, 1, NULL);
    return e < 0 ? fail(-e) : 0;
}

static int close_socket(int fd)
{
    struct gs_net_socket *s = sock(fd);
    if (!s)
        return fail(EBADF);
    int i = fd - GS_SOCKET_FD;
    if (kinds[i] == GS_NETS_STREAM && state_of(s) == GS_SOCK_CONNECTED)
        wait_until(sent_all, s, 5000);   /* netserver has it all before it closes */
    in_use[i] = false;
    int e = request(GS_NETP_CLOSE, i, 0, NULL);
    return e < 0 ? fail(-e) : 0;
}

int getsockopt(int fd, int level, int name, void *value, socklen_t *len)
{
    struct gs_net_socket *s = sock(fd);
    if (!s)
        return fail(EBADF);
    if (!value || !len || *len < sizeof(int))
        return fail(EINVAL);
    int v = 0;
    if (level == SOL_SOCKET && name == SO_ERROR)
        v = state_of(s) == GS_SOCK_CLOSED ? s->error : 0;
    else if (level == SOL_SOCKET && name == SO_TYPE)
        v = kinds[fd - GS_SOCKET_FD] == GS_NETS_STREAM ? SOCK_STREAM : SOCK_DGRAM;
    else if (level == SOL_SOCKET && name == SO_RCVBUF)
        v = GS_NET_RX_BYTES;
    else if (level == SOL_SOCKET && name == SO_SNDBUF)
        v = GS_NET_TX_BYTES;
    memcpy(value, &v, sizeof(int));
    *len = sizeof(int);
    return 0;
}

int setsockopt(int fd, int level, int name, const void *value, socklen_t len)
{
    if (!sock(fd))
        return fail(EBADF);
    int v = value && len >= sizeof(int) ? *(const int *)value : 0;
    u32 option = 0;
    if (level == IPPROTO_TCP && name == TCP_NODELAY)
        option = GS_NETO_NODELAY;
    else if (level == SOL_SOCKET && name == SO_KEEPALIVE)
        option = GS_NETO_KEEPALIVE;
    else if ((level == IPPROTO_IP && (name == IP_ADD_MEMBERSHIP || name == IP_DROP_MEMBERSHIP)) ||
             (level == IPPROTO_IPV6 && (name == IPV6_JOIN_GROUP || name == IPV6_LEAVE_GROUP)))
        return fail(ENOPROTOOPT);      /* netserver can't join groups yet */
    if (!option)
        return 0;                      /* the rest are fine as they are */
    struct gs_net_addr a;
    memset(&a, 0, sizeof(a));
    a.port = v ? 1 : 0;
    int e = request(GS_NETP_OPTION, fd - GS_SOCKET_FD, option, &a);
    return e < 0 ? fail(-e) : 0;
}

int getsockname(int fd, struct sockaddr *addr, socklen_t *len)
{
    struct gs_net_socket *s = sock(fd);
    if (!s)
        return fail(EBADF);
    to_sockaddr(&s->local, addr, len);
    return 0;
}

int getpeername(int fd, struct sockaddr *addr, socklen_t *len)
{
    struct gs_net_socket *s = sock(fd);
    if (!s)
        return fail(EBADF);
    if (state_of(s) != GS_SOCK_CONNECTED)
        return fail(ENOTCONN);
    to_sockaddr(&s->remote, addr, len);
    return 0;
}

int fcntl(int fd, int cmd, ...)
{
    va_list ap;
    va_start(ap, cmd);
    long arg = va_arg(ap, long);
    va_end(ap);
    if (!is_socket(fd))
        return cmd == F_GETFL || cmd == F_GETFD ? 0 : 0;
    if (!sock(fd))
        return fail(EBADF);
    int i = fd - GS_SOCKET_FD;
    if (cmd == F_GETFL)
        return nonblocking[i] ? O_NONBLOCK : 0;
    if (cmd == F_SETFL) {
        nonblocking[i] = (arg & O_NONBLOCK) != 0;
        return 0;
    }
    return 0;
}

/* ---- Descriptors in general ---- */

ssize_t read(int fd, void *buf, size_t len)
{
    if (is_socket(fd))
        return recv(fd, buf, len, 0);
    i64 n = gs_read(fd, buf, len);
    return n < 0 ? fail(EIO) : n;
}

ssize_t write(int fd, const void *buf, size_t len)
{
    if (is_socket(fd))
        return send(fd, buf, len, 0);
    i64 n = gs_write(fd, buf, len);
    return n < 0 ? fail(EIO) : n;
}

int close(int fd)
{
    if (is_socket(fd))
        return close_socket(fd);
    return gs_close(fd) < 0 ? fail(EBADF) : 0;
}

ssize_t writev(int fd, const struct iovec *iov, int count)
{
    ssize_t total = 0;
    for (int k = 0; k < count; k++) {
        if (!iov[k].iov_len)
            continue;
        ssize_t n = write(fd, iov[k].iov_base, iov[k].iov_len);
        if (n < 0)
            return total ? total : -1;
        total += n;
        if ((size_t)n < iov[k].iov_len)
            break;                     /* no more room just now */
    }
    return total;
}

ssize_t readv(int fd, const struct iovec *iov, int count)
{
    ssize_t total = 0;
    for (int k = 0; k < count; k++) {
        if (!iov[k].iov_len)
            continue;
        int keep = 0;
        if (total && is_socket(fd) && sock(fd)) {   /* only the first piece may wait */
            keep = nonblocking[fd - GS_SOCKET_FD];
            nonblocking[fd - GS_SOCKET_FD] = true;
        }
        ssize_t n = read(fd, iov[k].iov_base, iov[k].iov_len);
        if (total && is_socket(fd) && sock(fd))
            nonblocking[fd - GS_SOCKET_FD] = keep;
        if (n < 0)
            return total ? total : -1;
        total += n;
        if ((size_t)n < iov[k].iov_len)
            break;
    }
    return total;
}

/* ---- Waiting for several ---- */

static short events_of(int fd, short want)
{
    if (!is_socket(fd))
        return want & (POLLIN | POLLOUT);   /* files and the console: always ready */
    struct gs_net_socket *s = sock(fd);
    if (!s)
        return POLLNVAL;
    short got = 0;
    u32 st = state_of(s);
    if (st == GS_SOCK_LISTENING) {
        if (s->accept_head != s->accept_tail)
            got |= POLLIN;
    } else {
        if (rx_waiting(s) || s->rx_done)
            got |= POLLIN;
        if ((st == GS_SOCK_CONNECTED || (st == GS_SOCK_OPEN && kinds[fd - GS_SOCKET_FD] == GS_NETS_DGRAM))
            && tx_room(s))
            got |= POLLOUT;
    }
    if (st == GS_SOCK_CLOSED) {
        got |= POLLHUP | POLLIN;
        if (s->error)
            got |= POLLERR;
    }
    return got & (want | POLLERR | POLLHUP | POLLNVAL);
}

struct poll_args { struct pollfd *fds; nfds_t count; int ready; };

static bool any_ready(void *arg)
{
    struct poll_args *p = arg;
    p->ready = 0;
    for (nfds_t k = 0; k < p->count; k++) {
        p->fds[k].revents = p->fds[k].fd < 0 ? 0 : events_of(p->fds[k].fd, p->fds[k].events);
        if (p->fds[k].revents)
            p->ready++;
    }
    return p->ready > 0;
}

int poll(struct pollfd *fds, nfds_t count, int timeout)
{
    struct poll_args p = { fds, count, 0 };
    wait_until(any_ready, &p, timeout < 0 ? WAIT_FOREVER : (u64)timeout);
    any_ready(&p);
    return p.ready;
}

int select(int count, fd_set *rd, fd_set *wr, fd_set *ex, struct timeval *timeout)
{
    struct pollfd fds[FD_SETSIZE];
    int n = 0;
    for (int fd = 0; fd < count && fd < FD_SETSIZE; fd++) {
        short ev = (rd && FD_ISSET(fd, rd) ? POLLIN : 0) | (wr && FD_ISSET(fd, wr) ? POLLOUT : 0);
        if (ev || (ex && FD_ISSET(fd, ex)))
            fds[n++] = (struct pollfd){ fd, ev, 0 };
    }
    int ms = timeout ? (int)(timeout->tv_sec * 1000 + timeout->tv_usec / 1000) : -1;
    int r = poll(fds, (nfds_t)n, ms);
    if (r < 0)
        return r;
    if (rd) FD_ZERO(rd);
    if (wr) FD_ZERO(wr);
    if (ex) FD_ZERO(ex);
    int total = 0;
    for (int k = 0; k < n; k++) {
        if (rd && (fds[k].revents & (POLLIN | POLLHUP))) { FD_SET(fds[k].fd, rd); total++; }
        if (wr && (fds[k].revents & POLLOUT)) { FD_SET(fds[k].fd, wr); total++; }
        if (ex && (fds[k].revents & (POLLERR | POLLNVAL))) { FD_SET(fds[k].fd, ex); total++; }
    }
    return total;
}

/* ---- Address text ---- */

int inet_pton(int family, const char *text, void *out)
{
    if (family == AF_INET) {
        u8 b[4];
        const char *p = text;
        for (int k = 0; k < 4; k++) {
            if (*p < '0' || *p > '9')
                return 0;
            unsigned v = 0;
            int digits = 0;
            while (*p >= '0' && *p <= '9' && digits < 4) {
                v = v * 10 + (unsigned)(*p++ - '0');
                digits++;
            }
            if (v > 255 || (k < 3 && *p++ != '.'))
                return 0;
            b[k] = (u8)v;
        }
        if (*p)
            return 0;
        memcpy(out, b, 4);
        return 1;
    }
    if (family == AF_INET6) {
        u16 words[8] = { 0 };
        int n = 0, gap = -1;
        const char *p = text;
        if (p[0] == ':' && p[1] == ':') {
            gap = 0;
            p += 2;
        }
        while (*p && n < 8) {
            /* An IPv4 tail: ::ffff:1.2.3.4 */
            const char *dot = p;
            while (*dot && *dot != ':' && *dot != '.')
                dot++;
            if (*dot == '.') {
                u8 v4[4];
                if (n > 6 || inet_pton(AF_INET, p, v4) != 1)
                    return 0;
                words[n++] = (u16)(v4[0] << 8 | v4[1]);
                words[n++] = (u16)(v4[2] << 8 | v4[3]);
                p += strlen(p);
                break;
            }
            unsigned v = 0;
            int digits = 0;
            for (; digits < 4; digits++, p++) {
                int d = *p >= '0' && *p <= '9' ? *p - '0' : *p >= 'a' && *p <= 'f' ? *p - 'a' + 10
                      : *p >= 'A' && *p <= 'F' ? *p - 'A' + 10 : -1;
                if (d < 0)
                    break;
                v = v * 16 + (unsigned)d;
            }
            if (!digits)
                return 0;
            words[n++] = (u16)v;
            if (*p == ':') {
                p++;
                if (*p == ':') {
                    if (gap >= 0)
                        return 0;
                    gap = n;
                    p++;
                } else if (!*p) {
                    return 0;
                }
            } else if (*p) {
                return 0;
            }
        }
        if (*p)
            return 0;
        if (gap >= 0) {
            int tail = n - gap;
            if (n == 8)
                return 0;
            for (int k = 0; k < tail; k++)
                words[7 - k] = words[n - 1 - k];
            for (int k = gap; k < 8 - tail; k++)
                words[k] = 0;
        } else if (n != 8) {
            return 0;
        }
        u8 *o = out;
        for (int k = 0; k < 8; k++) {
            o[2 * k] = (u8)(words[k] >> 8);
            o[2 * k + 1] = (u8)words[k];
        }
        return 1;
    }
    errno = EAFNOSUPPORT;
    return -1;
}

const char *inet_ntop(int family, const void *addr, char *out, socklen_t size)
{
    const u8 *a = addr;
    char text[48];
    if (family == AF_INET) {
        snprintf(text, sizeof(text), "%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
    } else if (family == AF_INET6) {
        u16 w[8];
        for (int k = 0; k < 8; k++)
            w[k] = (u16)(a[2 * k] << 8 | a[2 * k + 1]);
        /* The longest run of zeros (two or more) becomes "::". */
        int best = -1, best_len = 0;
        for (int k = 0; k < 8;) {
            if (w[k]) { k++; continue; }
            int j = k;
            while (j < 8 && !w[j])
                j++;
            if (j - k > best_len && j - k >= 2) { best = k; best_len = j - k; }
            k = j;
        }
        usize n = 0;
        text[0] = 0;
        for (int k = 0; k < 8; k++) {
            if (k == best) {
                n += (usize)snprintf(text + n, sizeof(text) - n, "::");
                k += best_len - 1;
                continue;
            }
            n += (usize)snprintf(text + n, sizeof(text) - n, "%s%x",
                                 n && text[n - 1] != ':' ? ":" : "", w[k]);
        }
    } else {
        errno = EAFNOSUPPORT;
        return NULL;
    }
    if (strlen(text) + 1 > size) {
        errno = ENOSPC;
        return NULL;
    }
    strlcpy(out, text, size);
    return out;
}

int inet_aton(const char *text, struct in_addr *out)
{
    return inet_pton(AF_INET, text, out) == 1;
}

in_addr_t inet_addr(const char *text)
{
    struct in_addr a;
    return inet_aton(text, &a) ? a.s_addr : INADDR_NONE;
}

char *inet_ntoa(struct in_addr addr)
{
    static char text[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &addr, text, sizeof(text));
    return text;
}

/* ---- Names ---- */

static const struct { const char *name; u16 port; } services[] = {
    { "ftp", 21 }, { "ssh", 22 }, { "telnet", 23 }, { "smtp", 25 }, { "domain", 53 },
    { "http", 80 }, { "pop3", 110 }, { "ntp", 123 }, { "imap", 143 }, { "https", 443 },
    { "microsoft-ds", 445 }, { "smb", 445 },
};

int getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **res)
{
    int family = hints ? hints->ai_family : AF_UNSPEC;
    int socktype = hints ? hints->ai_socktype : 0;
    int flags = hints ? hints->ai_flags : 0;
    if (family != AF_UNSPEC && family != AF_INET && family != AF_INET6)
        return EAI_FAMILY;
    if (!socktype)
        socktype = SOCK_STREAM;
    u16 port = 0;
    if (service && *service) {
        char *end;
        unsigned long v = strtoul(service, &end, 10);
        if (!*end && v < 65536) {
            port = (u16)v;
        } else {
            if (flags & AI_NUMERICSERV)
                return EAI_SERVICE;
            bool found = false;
            for (usize k = 0; k < sizeof(services) / sizeof(services[0]); k++)
                if (!strcmp(service, services[k].name)) {
                    port = services[k].port;
                    found = true;
                }
            if (!found)
                return EAI_SERVICE;
        }
    }

    struct gs_net_addr found[GS_NET_RESOLVED];
    int count = 0;
    memset(found, 0, sizeof(found));
    if (!node) {
        /* Any address (passive) or this computer's own. */
        found[0].family = family == AF_INET6 ? 6 : 4;
        if (!(flags & AI_PASSIVE)) {
            if (found[0].family == 4) { found[0].addr[0] = 127; found[0].addr[3] = 1; }
            else found[0].addr[15] = 1;
        }
        count = 1;
    } else if (family != AF_INET6 && inet_pton(AF_INET, node, found[0].addr) == 1) {
        found[0].family = 4;
        count = 1;
    } else if (family != AF_INET && inet_pton(AF_INET6, node, found[0].addr) == 1) {
        found[0].family = 6;
        count = 1;
    } else {
        if (flags & AI_NUMERICHOST)
            return EAI_NONAME;
        int e = ensure();
        if (e < 0)
            return EAI_AGAIN;
        struct gs_net_request r;
        memset(&r, 0, sizeof(r));
        r.op = GS_NETP_RESOLVE;
        r.arg = family == AF_INET ? 4 : family == AF_INET6 ? 6 : 0;
        strlcpy(r.name, node, sizeof(r.name));
        int n = ask(&r);
        if (n == -ENETDOWN)
            return EAI_AGAIN;
        if (n <= 0)
            return EAI_NONAME;
        if (n > GS_NET_RESOLVED)
            n = GS_NET_RESOLVED;
        memcpy(found, area->resolved, sizeof(found[0]) * (usize)n);
        count = n;
    }

    struct addrinfo *first = NULL, **link = &first;
    for (int k = 0; k < count; k++) {
        struct addrinfo *ai = calloc(1, sizeof(*ai) + sizeof(struct sockaddr_storage));
        if (!ai) {
            freeaddrinfo(first);
            return EAI_MEMORY;
        }
        ai->ai_family = found[k].family == 6 ? AF_INET6 : AF_INET;
        ai->ai_socktype = socktype;
        ai->ai_protocol = socktype == SOCK_STREAM ? IPPROTO_TCP : IPPROTO_UDP;
        ai->ai_addr = (struct sockaddr *)(ai + 1);
        ai->ai_addrlen = sizeof(struct sockaddr_storage);
        found[k].port = port;
        to_sockaddr(&found[k], ai->ai_addr, &ai->ai_addrlen);
        *link = ai;
        link = &ai->ai_next;
    }
    *res = first;
    return 0;
}

void freeaddrinfo(struct addrinfo *res)
{
    while (res) {
        struct addrinfo *next = res->ai_next;
        free(res->ai_canonname);
        free(res);
        res = next;
    }
}

const char *gai_strerror(int err)
{
    switch (err) {
    case EAI_NONAME:  return "name not found";
    case EAI_AGAIN:   return "the network isn't running (netserver)";
    case EAI_SERVICE: return "unknown service";
    case EAI_FAMILY:  return "address family not supported";
    case EAI_MEMORY:  return "out of memory";
    default:          return "can't look up the name";
    }
}

int getnameinfo(const struct sockaddr *addr, socklen_t len, char *host, socklen_t hostlen,
                char *serv, socklen_t servlen, int flags)
{
    (void)flags;
    struct gs_net_addr a;
    if (from_sockaddr(addr, len, &a) < 0)
        return EAI_FAMILY;
    if (host && hostlen)
        gs_net_addr_text(&a, host, hostlen);
    if (serv && servlen)
        snprintf(serv, servlen, "%u", a.port);
    return 0;
}

/* ---- GS/OS's own ---- */

int gs_net_status(struct gs_net_status *out)
{
    int e = request(GS_NETP_STATUS, 0, 0, NULL);
    if (e < 0)
        return e;
    *out = area->status;
    return 0;
}

struct ping_wait { u32 seq; };

static bool ping_back(void *arg)
{
    return __atomic_load_n(&area->ping_done, __ATOMIC_ACQUIRE) == ((struct ping_wait *)arg)->seq;
}

int gs_ping(const struct sockaddr *to, u64 wait_ms)
{
    struct gs_net_addr a;
    int e = from_sockaddr(to, to && to->sa_family == AF_INET6 ? sizeof(struct sockaddr_in6)
                                                               : sizeof(struct sockaddr_in), &a);
    if (e < 0)
        return e;
    e = ensure();
    if (e < 0)
        return e;
    struct gs_net_request r;
    memset(&r, 0, sizeof(r));
    r.op = GS_NETP_PING;
    r.addr = a;
    r.arg = (u32)wait_ms;
    e = ask(&r);                       /* sent (its seq is r.seq) */
    if (e < 0)
        return e;
    struct ping_wait w = { r.seq };
    if (!wait_until(ping_back, &w, wait_ms))
        return -ETIMEDOUT;
    return area->ping_result;
}

/* ---- Bits of unistd.h ---- */

int gethostname(char *name, size_t len)
{
    struct gs_net_status st;
    if (gs_net_status(&st) == 0 && st.hostname[0])
        strlcpy(name, st.hostname, len);
    else
        strlcpy(name, "gsos64", len);
    return 0;
}
