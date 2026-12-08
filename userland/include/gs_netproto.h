/* How programs talk to netserver (docs/network-spec.md). Only libgs
 * (userland/lib/net.c) and netserver use this: programs use the
 * standard sockets calls (sys/socket.h).
 *
 *   - Each program that uses the network makes one share (struct
 *     gs_net_area and its rings), gives it to netserver and says HELLO.
 *   - Requests go to netserver's letterbox, one at a time: netserver
 *     puts the answer in area->result, sets area->done to the request's
 *     number, and rings the program's GS_NET_BELL.
 *   - Data goes through rings in the share, one each way per socket:
 *     no copying through letterboxes. After adding to a send ring or
 *     taking from a receive ring, the program sets `kick` and, if it
 *     wasn't set already, posts GS_NETP_KICK.
 *   - Everything else in the share is netserver's to write: the program
 *     only reads it. netserver never trusts what the program writes (it
 *     keeps the rings' places itself, and checks the program's).
 *
 * A ring's head and tail count bytes for ever (they wrap round at 4 GB);
 * head - tail bytes are waiting. The producer writes head, the consumer
 * tail. Sizes are powers of two. */
#ifndef GS_NETPROTO_H
#define GS_NETPROTO_H

#include "types.h"

#define GS_NETSERVER_BOX   "netserver"
#define GS_NET_CLIENT_BELL 30         /* libgs's bell for netserver's news */
#define GS_NET_MAGIC       0x4e455431  /* "NET1" */

#define GS_NET_SOCKETS     16          /* per program */
#define GS_NET_RX_BYTES    (64 * 1024)
#define GS_NET_TX_BYTES    (32 * 1024)
#define GS_NET_BACKLOG     8           /* connections waiting to be accepted, per listener */
#define GS_NET_RESOLVED    4
#define GS_NET_DATA        4096        /* where the rings start */
#define GS_NET_AREA_BYTES  (GS_NET_DATA + GS_NET_SOCKETS * (GS_NET_RX_BYTES + GS_NET_TX_BYTES))
#define GS_NET_RX_AT(i)    (GS_NET_DATA + (i) * (GS_NET_RX_BYTES + GS_NET_TX_BYTES))
#define GS_NET_TX_AT(i)    (GS_NET_RX_AT(i) + GS_NET_RX_BYTES)

/* Requests (struct gs_net_request's op). */
#define GS_NETP_HELLO      1    /* arg: the share's number */
#define GS_NETP_SOCKET     2    /* arg: GS_NETS_STREAM or _DGRAM, family: 4 or 6 -> socket number */
#define GS_NETP_BIND       3    /* socket, addr */
#define GS_NETP_CONNECT    4    /* socket, addr -> 0 (state goes CONNECTING, then CONNECTED or CLOSED) */
#define GS_NETP_LISTEN     5    /* socket, arg: backlog */
#define GS_NETP_CLOSE      6    /* socket */
#define GS_NETP_SHUTDOWN   7    /* socket, arg: 1 no more sending (sends FIN) */
#define GS_NETP_KICK       8    /* look at my rings (no answer) */
#define GS_NETP_RESOLVE    9    /* name, arg: 0 any, 4 IPv4 only, 6 IPv6 only -> how many (in area->resolved) */
#define GS_NETP_PING       10   /* addr, arg: wait ms -> ms there and back (answer may come later: see ping_done) */
#define GS_NETP_STATUS     11   /* -> 0, area->status filled in */
#define GS_NETP_OPTION     12   /* socket, arg: GS_NETO_..., value in addr.port */

#define GS_NETS_STREAM     1    /* TCP */
#define GS_NETS_DGRAM      2    /* UDP */

#define GS_NETO_NODELAY    1
#define GS_NETO_KEEPALIVE  2

/* A socket's state (netserver's). */
#define GS_SOCK_FREE       0
#define GS_SOCK_OPEN       1    /* made; not connected */
#define GS_SOCK_CONNECTING 2
#define GS_SOCK_CONNECTED  3
#define GS_SOCK_LISTENING  4
#define GS_SOCK_CLOSED     5    /* ended: see error (0: the other end finished) */

/* Errors are errno numbers (errno.h). */

struct gs_net_addr {
    u16  family;                /* 4 or 6; 0 none */
    u16  port;                  /* as a number, not network order */
    u32  scope;                 /* IPv6 link-local: the interface (always 1) */
    u8   addr[16];              /* IPv4 in the first 4 */
};

struct gs_net_request {
    u32  op;
    u32  seq;                   /* the program's count: the answer says which request it was */
    i32  socket;
    u32  arg;
    u32  family;
    struct gs_net_addr addr;
    char name[192];             /* RESOLVE */
};

struct gs_net_ring {
    volatile u32 head;          /* written by the producer */
    volatile u32 tail;          /* written by the consumer */
};

/* A datagram in a UDP ring: this, then the data, then 0 to 3 bytes to the
 * next 4. */
struct gs_net_datagram {
    u32  bytes;
    u32  reserved;
    struct gs_net_addr addr;    /* from (receive) or to (send) */
};

struct gs_net_socket {
    volatile u32 state;         /* GS_SOCK_... */
    volatile i32 error;         /* why it closed, or 0 */
    volatile u32 rx_done;       /* the other end has finished sending: once rx is empty, that's all */
    u32  type;                  /* GS_NETS_... */
    u32  family;
    u32  reserved;
    struct gs_net_addr local, remote;
    struct gs_net_ring rx;      /* netserver to program */
    struct gs_net_ring tx;      /* program to netserver */
    volatile u32 accept_head;   /* new connections, by socket number: netserver adds */
    volatile u32 accept_tail;   /* the program takes */
    u8   accept[GS_NET_BACKLOG];
};

struct gs_net_status {
    u32  up;                    /* 1 once there's an address */
    u32  reserved;
    u8   mac[6];
    u16  mtu;
    struct gs_net_addr ipv4, netmask, router;
    struct gs_net_addr ipv6[3];
    struct gs_net_addr dns[2];
    char hostname[32];
};

struct gs_net_area {
    u32  magic;                 /* GS_NET_MAGIC, from the program */
    u32  version;               /* 1 */
    volatile u32 kick;          /* program: "look at my rings"; netserver clears it */
    volatile u32 done;          /* the last request answered (its seq) */
    volatile i32 result;        /* its answer: >= 0, or -errno */
    volatile u32 ping_done;     /* PING's seq, when its answer is in ping_result */
    volatile i32 ping_result;   /* ms, or -errno */
    u32  resolved_count;
    struct gs_net_addr resolved[GS_NET_RESOLVED];
    struct gs_net_status status;
    struct gs_net_socket sockets[GS_NET_SOCKETS];
};

_Static_assert(sizeof(struct gs_net_area) <= GS_NET_DATA, "the area must fit before the rings");
_Static_assert(sizeof(struct gs_net_request) <= 256, "a request must fit in a letter");

#endif
