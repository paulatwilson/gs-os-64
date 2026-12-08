/* netserver: the programs using the network, and their sockets.
 *
 * Each program (a "client") gives us a share: struct gs_net_area, then
 * a receive ring and a send ring for each of its sockets
 * (userland/include/gs_netproto.h). Its requests come to our letterbox.
 *
 * TCP, the receive side: lwIP hands us pieces as they come (recv). We
 * copy what fits into the program's receive ring and hold the rest
 * until the program makes room. Only when the program has read data do
 * we tell lwIP (tcp_recved), which opens the window again; the window
 * is no bigger than the ring (lwipopts.h), so what's held always fits
 * in the end.
 *
 * TCP, the send side: whatever the program has put in its send ring is
 * handed to lwIP (tcp_write) as far as lwIP has room; more goes each time
 * lwIP says some was delivered (sent).
 *
 * UDP: whole datagrams, each with its address, in the same rings.
 *
 * The program's share is never trusted: we keep the rings' places
 * ourselves and only read the program's head (send) and tail (receive),
 * which we check. */

#include "gs.h"
#include "gs_netproto.h"
#include "netserver.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"
#include "lwip/raw.h"
#include "lwip/dns.h"
#include "lwip/icmp.h"
#include "lwip/icmp6.h"
#include "lwip/inet_chksum.h"
#include "lwip/prot/ip4.h"

#define MAX_CLIENTS 48

/* lwIP's errno numbers (LWIP_PROVIDE_ERRNO) are the ones libgs uses. */
#define E_BADF        9
#define E_AGAIN       11
#define E_NOMEM       12
#define E_INVAL       22
#define E_MFILE       24
#define E_PROTO       71
#define E_ADDRINUSE   98
#define E_NETUNREACH  101
#define E_CONNRESET   104
#define E_ISCONN      106
#define E_NOTCONN     107
#define E_TIMEDOUT    110
#define E_CONNREFUSED 111
#define E_HOSTUNREACH 113
#define E_NOENT       2

struct client;

static i32 err_to_errno(err_t err)
{
    switch (err) {
    case ERR_MEM:  return E_NOMEM;
    case ERR_RTE:  return E_HOSTUNREACH;
    case ERR_TIMEOUT: return E_TIMEDOUT;
    case ERR_USE:  return E_ADDRINUSE;
    case ERR_ISCONN: return E_ISCONN;
    case ERR_CONN: return E_NOTCONN;
    case ERR_RST:
    case ERR_ABRT: return E_CONNRESET;
    default:       return E_INVAL;
    }
}

struct sock {
    bool used;
    u8 type;                           /* GS_NETS_... */
    struct client *c;
    int index;
    struct tcp_pcb *tcp;
    struct udp_pcb *udp;
    struct pbuf *held;                 /* TCP: what hasn't fitted in the ring yet */
    bool fin;                          /* the other end finished: say so once held is gone */
    u32 rx_head, tx_tail;              /* our own places in the rings */
    u32 rx_read;                       /* the program's tail, as last told to lwIP */
};

struct client {
    bool used;
    int task;
    int share;
    struct gs_net_area *area;
    u8 *base;                          /* the same address, for the rings */
    bool ring;                         /* tell it: something changed */
    struct sock s[GS_NET_SOCKETS];
    /* PING in flight */
    u32 ping_seq;
    u16 ping_id;
    u64 ping_sent;
};

static struct client clients[MAX_CLIENTS];
static struct netif *the_netif;
static struct raw_pcb *ping4, *ping6;
static u16 next_ping_id = 1;

/* ---- Addresses ---- */

static void to_gs(const ip_addr_t *ip, u16 port, struct gs_net_addr *a)
{
    memset(a, 0, sizeof(*a));
    a->port = port;
    if (IP_IS_V6(ip)) {
        a->family = 6;
        memcpy(a->addr, ip_2_ip6(ip)->addr, 16);
        a->scope = ip6_addr_zone(ip_2_ip6(ip)) ? 1 : 0;
    } else {
        a->family = 4;
        memcpy(a->addr, &ip_2_ip4(ip)->addr, 4);
    }
}

static bool from_gs(const struct gs_net_addr *a, ip_addr_t *ip)
{
    if (a->family == 4) {
        ip_addr_set_zero_ip4(ip);
        memcpy(&ip_2_ip4(ip)->addr, a->addr, 4);
        return true;
    }
    if (a->family == 6) {
        ip_addr_set_zero_ip6(ip);
        memcpy(ip_2_ip6(ip)->addr, a->addr, 16);
        ip6_addr_assign_zone(ip_2_ip6(ip), IP6_UNKNOWN, the_netif);
        return true;
    }
    return false;
}

/* ---- Rings ---- */

static u8 *rx_ring(struct sock *s) { return s->c->base + GS_NET_RX_AT(s->index); }
static u8 *tx_ring(struct sock *s) { return s->c->base + GS_NET_TX_AT(s->index); }
static struct gs_net_socket *shared(struct sock *s) { return &s->c->area->sockets[s->index]; }

/* Room in the receive ring, from the program's tail (checked). */
static u32 rx_room(struct sock *s)
{
    u32 used = s->rx_head - shared(s)->rx.tail;
    if (used > GS_NET_RX_BYTES)
        used = GS_NET_RX_BYTES;        /* a nonsense tail: treat it as full */
    return GS_NET_RX_BYTES - used;
}

/* Bytes waiting in the send ring, from the program's head (checked). */
static u32 tx_waiting(struct sock *s)
{
    u32 n = shared(s)->tx.head - s->tx_tail;
    return n > GS_NET_TX_BYTES ? 0 : n;
}

static void rx_put(struct sock *s, const void *from, u32 n)
{
    u8 *r = rx_ring(s);
    u32 at = s->rx_head % GS_NET_RX_BYTES;
    u32 first = GS_NET_RX_BYTES - at < n ? GS_NET_RX_BYTES - at : n;
    memcpy(r + at, from, first);
    memcpy(r, (const u8 *)from + first, n - first);
    s->rx_head += n;
}

static void rx_publish(struct sock *s)
{
    __atomic_store_n(&shared(s)->rx.head, s->rx_head, __ATOMIC_RELEASE);
    s->c->ring = true;
}

static void tx_get(struct sock *s, void *to, u32 n)
{
    u8 *r = tx_ring(s);
    u32 at = s->tx_tail % GS_NET_TX_BYTES;
    u32 first = GS_NET_TX_BYTES - at < n ? GS_NET_TX_BYTES - at : n;
    memcpy(to, r + at, first);
    memcpy((u8 *)to + first, r, n - first);
    s->tx_tail += n;
}

static void tx_publish(struct sock *s)
{
    __atomic_store_n(&shared(s)->tx.tail, s->tx_tail, __ATOMIC_RELEASE);
    s->c->ring = true;
}

static void set_state(struct sock *s, u32 state, i32 error)
{
    struct gs_net_socket *g = shared(s);
    g->error = error;
    __atomic_store_n(&g->state, state, __ATOMIC_RELEASE);
    s->c->ring = true;
}

/* ---- TCP ---- */

static void tcp_detach(struct sock *s)
{
    if (s->tcp) {
        tcp_arg(s->tcp, NULL);
        tcp_recv(s->tcp, NULL);
        tcp_sent(s->tcp, NULL);
        tcp_err(s->tcp, NULL);
        if (s->tcp->state != LISTEN)
            tcp_poll(s->tcp, NULL, 0);
        else
            tcp_accept(s->tcp, NULL);
    }
}

/* What the program has read since we last looked: tell lwIP, which
 * opens the window by that much. */
static void note_read(struct sock *s)
{
    u32 tail = __atomic_load_n(&shared(s)->rx.tail, __ATOMIC_ACQUIRE);
    u32 n = tail - s->rx_read;
    if (n > s->rx_head - s->rx_read)
        return;                        /* a nonsense tail: ignore it */
    s->rx_read = tail;
    while (n && s->tcp) {
        u16 step = n > 0xffff ? 0xffff : (u16)n;
        tcp_recved(s->tcp, step);
        n -= step;
    }
}

/* Copy what's held into the receive ring, as far as it fits. */
static void push_rx(struct sock *s)
{
    note_read(s);
    while (s->held) {
        u32 room = rx_room(s);
        if (!room)
            break;
        u32 n = s->held->tot_len < room ? s->held->tot_len : room;
        u32 at = s->rx_head % GS_NET_RX_BYTES;
        u32 first = GS_NET_RX_BYTES - at < n ? GS_NET_RX_BYTES - at : n;
        pbuf_copy_partial(s->held, rx_ring(s) + at, (u16_t)first, 0);
        if (n > first)
            pbuf_copy_partial(s->held, rx_ring(s), (u16_t)(n - first), (u16_t)first);
        s->rx_head += n;
        s->held = pbuf_free_header(s->held, (u16_t)n);   /* NULL once it's all gone */
        rx_publish(s);
    }
    if (!s->held && s->fin && !shared(s)->rx_done) {
        shared(s)->rx_done = 1;
        s->c->ring = true;
    }
}

/* Hand lwIP what the program has sent, as far as it has room. */
static void push_tx(struct sock *s)
{
    if (!s->tcp || shared(s)->state != GS_SOCK_CONNECTED)
        return;
    bool any = false;
    for (;;) {
        u32 waiting = tx_waiting(s);
        u32 room = tcp_sndbuf(s->tcp);
        if (!waiting || !room || tcp_sndqueuelen(s->tcp) >= TCP_SND_QUEUELEN - 4)
            break;
        u32 at = s->tx_tail % GS_NET_TX_BYTES;
        u32 n = waiting;
        if (n > GS_NET_TX_BYTES - at)
            n = GS_NET_TX_BYTES - at;  /* up to the end of the ring, then round */
        if (n > room)
            n = room;
        if (n > 0xffff)
            n = 0xffff;
        u8 more = n < waiting ? TCP_WRITE_FLAG_MORE : 0;
        if (tcp_write(s->tcp, tx_ring(s) + at, (u16_t)n, TCP_WRITE_FLAG_COPY | more) != ERR_OK)
            break;
        s->tx_tail += n;
        any = true;
    }
    if (any) {
        tx_publish(s);
        tcp_output(s->tcp);
    }
}

static err_t on_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
    (void)pcb;
    struct sock *s = arg;
    if (!s) {
        if (p)
            pbuf_free(p);
        return ERR_OK;
    }
    if (err != ERR_OK && p) {
        pbuf_free(p);
        return ERR_OK;
    }
    if (!p) {
        s->fin = true;
        push_rx(s);
        return ERR_OK;
    }
    if (s->held)
        pbuf_cat(s->held, p);          /* never more than the window: it fits in a u16 */
    else
        s->held = p;
    push_rx(s);
    return ERR_OK;
}

static err_t on_sent(void *arg, struct tcp_pcb *pcb, u16_t len)
{
    (void)pcb;
    (void)len;
    struct sock *s = arg;
    if (s)
        push_tx(s);
    return ERR_OK;
}

static void on_error(void *arg, err_t err)
{
    struct sock *s = arg;
    if (!s)
        return;
    s->tcp = NULL;                     /* lwIP has freed it */
    i32 e = err == ERR_RST ? E_CONNRESET : err == ERR_ABRT ? E_CONNRESET
          : err == ERR_TIMEOUT ? E_TIMEDOUT : err_to_errno(err);
    if (shared(s)->state == GS_SOCK_CONNECTING && err == ERR_RST)
        e = E_CONNREFUSED;
    set_state(s, GS_SOCK_CLOSED, e);
}

static err_t on_connected(void *arg, struct tcp_pcb *pcb, err_t err)
{
    struct sock *s = arg;
    if (!s)
        return ERR_OK;
    if (err != ERR_OK) {
        set_state(s, GS_SOCK_CLOSED, err_to_errno(err));
        return ERR_OK;
    }
    to_gs(&pcb->local_ip, pcb->local_port, &shared(s)->local);
    set_state(s, GS_SOCK_CONNECTED, 0);
    push_tx(s);
    return ERR_OK;
}

static void tcp_attach(struct sock *s)
{
    tcp_arg(s->tcp, s);
    tcp_recv(s->tcp, on_recv);
    tcp_sent(s->tcp, on_sent);
    tcp_err(s->tcp, on_error);
}

/* A free socket in this client, made ready; -1 if all are in use. */
static int new_socket(struct client *c, u8 type, u32 family)
{
    for (int i = 0; i < GS_NET_SOCKETS; i++) {
        struct sock *s = &c->s[i];
        if (s->used)
            continue;
        memset(s, 0, sizeof(*s));
        s->used = true;
        s->type = type;
        s->c = c;
        s->index = i;
        struct gs_net_socket *g = &c->area->sockets[i];
        memset(g, 0, sizeof(*g));
        g->type = type;
        g->family = family;
        g->state = GS_SOCK_OPEN;
        return i;
    }
    return -1;
}

static err_t on_accept(void *arg, struct tcp_pcb *pcb, err_t err)
{
    struct sock *l = arg;
    if (!l || err != ERR_OK || !pcb)
        return ERR_VAL;
    struct gs_net_socket *lg = shared(l);
    if ((u32)(lg->accept_head - lg->accept_tail) >= GS_NET_BACKLOG)
        return ERR_MEM;                /* the program isn't keeping up: refused */
    int i = new_socket(l->c, GS_NETS_STREAM, IP_IS_V6(&pcb->local_ip) ? 6 : 4);
    if (i < 0)
        return ERR_MEM;
    struct sock *s = &l->c->s[i];
    s->tcp = pcb;
    tcp_attach(s);
    to_gs(&pcb->local_ip, pcb->local_port, &shared(s)->local);
    to_gs(&pcb->remote_ip, pcb->remote_port, &shared(s)->remote);
    set_state(s, GS_SOCK_CONNECTED, 0);
    lg->accept[lg->accept_head % GS_NET_BACKLOG] = (u8)i;
    __atomic_store_n(&lg->accept_head, lg->accept_head + 1, __ATOMIC_RELEASE);
    l->c->ring = true;
    return ERR_OK;
}

/* ---- UDP ---- */

static void on_datagram(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *from, u16_t port)
{
    (void)pcb;
    struct sock *s = arg;
    if (!s) {
        pbuf_free(p);
        return;
    }
    u32 whole = (u32)sizeof(struct gs_net_datagram) + ((p->tot_len + 3u) & ~3u);
    if (whole <= rx_room(s)) {
        struct gs_net_datagram d;
        memset(&d, 0, sizeof(d));
        d.bytes = p->tot_len;
        to_gs(from, port, &d.addr);
        rx_put(s, &d, sizeof(d));
        static u8 data[0x10000];
        pbuf_copy_partial(p, data, p->tot_len, 0);
        u32 padded = (p->tot_len + 3u) & ~3u;
        memset(data + p->tot_len, 0, padded - p->tot_len);
        rx_put(s, data, padded);
        rx_publish(s);
    }                                  /* else dropped, as UDP may be */
    pbuf_free(p);
}

static void push_datagrams(struct sock *s)
{
    bool any = false;
    while (tx_waiting(s) >= sizeof(struct gs_net_datagram)) {
        struct gs_net_datagram d;
        u32 keep = s->tx_tail;
        tx_get(s, &d, sizeof(d));
        u32 padded = (d.bytes + 3u) & ~3u;
        if (d.bytes > 0xffff - 64 || tx_waiting(s) < padded) {
            s->tx_tail = keep;         /* not all there yet (or nonsense): later */
            if (d.bytes > 0xffff - 64)
                s->tx_tail = shared(s)->tx.head;   /* nonsense: throw the lot away */
            break;
        }
        struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, (u16_t)d.bytes, PBUF_RAM);
        if (p) {
            tx_get(s, p->payload, d.bytes);
            s->tx_tail += padded - d.bytes;
            ip_addr_t to;
            if (from_gs(&d.addr, &to))
                udp_sendto(s->udp, p, &to, d.addr.port);
            pbuf_free(p);
        } else {
            s->tx_tail += padded;
        }
        any = true;
    }
    if (any)
        tx_publish(s);
}

/* ---- Ping ---- */

static u8 on_echo(void *arg, struct raw_pcb *pcb, struct pbuf *p, const ip_addr_t *from)
{
    (void)arg;
    (void)pcb;
    (void)from;
    u16 id, seq_lo;
    u8 type;
    u16 skip = (u16)ip_current_header_tot_len();   /* raw packets start at the IP header */
    u8 head[8];
    if (pbuf_copy_partial(p, head, 8, skip) != 8)
        return 0;
    type = head[0];
    if (type != (IP_IS_V6(from) ? ICMP6_TYPE_EREP : ICMP_ER))
        return 0;
    id = (u16)(head[4] << 8 | head[5]);
    seq_lo = (u16)(head[6] << 8 | head[7]);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        struct client *c = &clients[i];
        if (c->used && c->ping_id == id && (u16)c->ping_seq == seq_lo && c->ping_sent) {
            c->area->ping_result = (i32)(gs_uptime() - c->ping_sent);
            __atomic_store_n(&c->area->ping_done, c->ping_seq, __ATOMIC_RELEASE);
            c->ping_sent = 0;
            c->ring = true;
            pbuf_free(p);
            return 1;
        }
    }
    return 0;                          /* not ours: leave it */
}

static i32 send_ping(struct client *c, const struct gs_net_request *r)
{
    ip_addr_t to;
    if (!from_gs(&r->addr, &to))
        return -E_INVAL;
    bool v6 = IP_IS_V6(&to);
    struct raw_pcb *pcb = v6 ? ping6 : ping4;
    if (!pcb)
        return -E_NOMEM;
    struct pbuf *p = pbuf_alloc(PBUF_IP, 8 + 32, PBUF_RAM);
    if (!p)
        return -E_NOMEM;
    u8 *e = p->payload;
    memset(e, 0, p->len);
    c->ping_id = next_ping_id++;
    c->ping_seq = r->seq;
    e[0] = v6 ? ICMP6_TYPE_EREQ : ICMP_ECHO;
    e[4] = (u8)(c->ping_id >> 8);
    e[5] = (u8)c->ping_id;
    e[6] = (u8)(r->seq >> 8);
    e[7] = (u8)r->seq;
    for (int i = 0; i < 32; i++)
        e[8 + i] = (u8)('a' + i % 26);
    if (!v6) {
        u16 sum = inet_chksum(e, p->len);
        e[2] = (u8)sum;                /* already in network order */
        e[3] = (u8)(sum >> 8);
    }
    c->ping_sent = gs_uptime();
    if (!c->ping_sent)
        c->ping_sent = 1;
    err_t err = raw_sendto(pcb, p, &to);
    pbuf_free(p);
    if (err != ERR_OK) {
        c->ping_sent = 0;
        return -E_HOSTUNREACH;
    }
    return 0;
}

/* ---- Names ---- */

struct resolving {
    struct client *c;
    u32 seq;
    int task;                          /* the client could end and be replaced meanwhile */
};

static void found(const char *name, const ip_addr_t *ip, void *arg)
{
    (void)name;
    struct resolving *r = arg;
    struct client *c = r->c;
    if (c->used && c->task == r->task) {
        if (ip) {
            to_gs(ip, 0, &c->area->resolved[0]);
            c->area->resolved_count = 1;
            c->area->result = 1;
        } else {
            c->area->resolved_count = 0;
            c->area->result = -E_NOENT;
        }
        __atomic_store_n(&c->area->done, r->seq, __ATOMIC_RELEASE);
        c->ring = true;
    }
    free(r);
}

static i32 resolve(struct client *c, const struct gs_net_request *r, bool *later)
{
    char name[sizeof(r->name)];
    memcpy(name, r->name, sizeof(name));
    name[sizeof(name) - 1] = 0;
    u8 type = r->arg == 4 ? LWIP_DNS_ADDRTYPE_IPV4 : r->arg == 6 ? LWIP_DNS_ADDRTYPE_IPV6
                                                                 : LWIP_DNS_ADDRTYPE_IPV4_IPV6;
    struct resolving *q = malloc(sizeof(*q));
    if (!q)
        return -E_NOMEM;
    *q = (struct resolving){ c, r->seq, c->task };
    ip_addr_t ip;
    err_t err = dns_gethostbyname_addrtype(name, &ip, found, q, type);
    if (err == ERR_INPROGRESS) {
        *later = true;                 /* found() answers */
        return 0;
    }
    free(q);
    if (err != ERR_OK)
        return -E_NOENT;
    to_gs(&ip, 0, &c->area->resolved[0]);
    c->area->resolved_count = 1;
    return 1;
}

/* ---- Status ---- */

static void fill_status(struct client *c)
{
    struct gs_net_status *st = &c->area->status;
    struct netif *n = the_netif;
    memset(st, 0, sizeof(*st));
    memcpy(st->mac, n->hwaddr, 6);
    st->mtu = n->mtu;
    ip_addr_t a;
    ip_addr_copy_from_ip4(a, *netif_ip4_addr(n));
    to_gs(&a, 0, &st->ipv4);
    ip_addr_copy_from_ip4(a, *netif_ip4_netmask(n));
    to_gs(&a, 0, &st->netmask);
    ip_addr_copy_from_ip4(a, *netif_ip4_gw(n));
    to_gs(&a, 0, &st->router);
    int k = 0;
    for (int i = 0; i < LWIP_IPV6_NUM_ADDRESSES && k < 3; i++)
        if (ip6_addr_isvalid(netif_ip6_addr_state(n, i)))
            to_gs(netif_ip_addr6(n, i), 0, &st->ipv6[k++]);
    for (int i = 0; i < 2; i++) {
        const ip_addr_t *d = dns_getserver((u8_t)i);
        if (d && !ip_addr_isany(d))
            to_gs(d, 0, &st->dns[i]);
    }
    strlcpy(st->hostname, netif_get_hostname(n) ? netif_get_hostname(n) : "", sizeof(st->hostname));
    st->up = !ip4_addr_isany_val(*netif_ip4_addr(n)) || k > 1;
}

/* ---- Requests ---- */

static struct client *client_of(int task)
{
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (clients[i].used && clients[i].task == task)
            return &clients[i];
    return NULL;
}

static struct sock *sock_of(struct client *c, i32 i)
{
    if (i < 0 || i >= GS_NET_SOCKETS || !c->s[i].used)
        return NULL;
    return &c->s[i];
}

static void close_socket(struct sock *s)
{
    if (s->tcp) {
        tcp_detach(s);
        if (tcp_close(s->tcp) != ERR_OK)
            tcp_abort(s->tcp);
        s->tcp = NULL;
    }
    if (s->udp) {
        udp_remove(s->udp);
        s->udp = NULL;
    }
    if (s->held) {
        pbuf_free(s->held);
        s->held = NULL;
    }
    s->used = false;
    s->c->area->sockets[s->index].state = GS_SOCK_FREE;
}

static void drop_client(struct client *c)
{
    for (int i = 0; i < GS_NET_SOCKETS; i++)
        if (c->s[i].used) {
            if (c->s[i].tcp) {
                tcp_detach(&c->s[i]);
                tcp_abort(c->s[i].tcp);   /* nobody's there to finish politely */
                c->s[i].tcp = NULL;
            }
            close_socket(&c->s[i]);
        }
    gs_share_drop(c->share);
    memset(c, 0, sizeof(*c));
}

static i32 hello(int task, u32 share, int ended_bell)
{
    if (client_of(task))
        return -E_ISCONN;
    struct client *c = NULL;
    for (int i = 0; i < MAX_CLIENTS && !c; i++)
        if (!clients[i].used)
            c = &clients[i];
    if (!c)
        return -E_MFILE;
    struct gs_share_info info;
    if (gs_share_open((int)share, &info) < 0)
        return -E_INVAL;
    if (!info.writable || info.bytes < GS_NET_AREA_BYTES) {
        gs_share_drop((int)share);
        return -E_INVAL;
    }
    memset(c, 0, sizeof(*c));
    c->used = true;
    c->task = task;
    c->share = (int)share;
    c->base = (u8 *)info.address;
    c->area = (struct gs_net_area *)info.address;
    if (c->area->magic != GS_NET_MAGIC) {
        drop_client(c);
        return -E_PROTO;
    }
    for (int i = 0; i < GS_NET_SOCKETS; i++)
        c->area->sockets[i].state = GS_SOCK_FREE;
    gs_bell_on_end(task, ended_bell);   /* so we can tidy up after it */
    return 0;
}

static i32 do_socket(struct client *c, const struct gs_net_request *r)
{
    if (r->arg != GS_NETS_STREAM && r->arg != GS_NETS_DGRAM)
        return -E_INVAL;
    u8 iptype = r->family == 6 ? IPADDR_TYPE_V6 : r->family == 4 ? IPADDR_TYPE_V4 : 0xff;
    if (iptype == 0xff)
        return -E_INVAL;
    int i = new_socket(c, (u8)r->arg, r->family);
    if (i < 0)
        return -E_MFILE;
    struct sock *s = &c->s[i];
    if (r->arg == GS_NETS_STREAM) {
        s->tcp = tcp_new_ip_type(iptype);
        if (!s->tcp) {
            close_socket(s);
            return -E_NOMEM;
        }
        tcp_attach(s);
    } else {
        s->udp = udp_new_ip_type(iptype);
        if (!s->udp) {
            close_socket(s);
            return -E_NOMEM;
        }
        udp_recv(s->udp, on_datagram, s);
    }
    return i;
}

static i32 do_bind(struct sock *s, const struct gs_net_request *r)
{
    ip_addr_t ip;
    if (r->addr.family == 0 || r->addr.family == s->c->area->sockets[s->index].family) {
        if (!from_gs(&r->addr, &ip))
            ip = s->c->area->sockets[s->index].family == 6 ? *IP6_ADDR_ANY : *IP4_ADDR_ANY;
    } else {
        return -E_INVAL;
    }
    err_t err = s->tcp ? tcp_bind(s->tcp, &ip, r->addr.port)
              : s->udp ? udp_bind(s->udp, &ip, r->addr.port) : ERR_VAL;
    if (err == ERR_USE)
        return -E_ADDRINUSE;
    if (err != ERR_OK)
        return -E_INVAL;
    u16 port = s->tcp ? s->tcp->local_port : s->udp->local_port;
    to_gs(&ip, port, &shared(s)->local);
    return 0;
}

static i32 do_connect(struct sock *s, const struct gs_net_request *r)
{
    ip_addr_t ip;
    if (!from_gs(&r->addr, &ip))
        return -E_INVAL;
    struct gs_net_socket *g = shared(s);
    if (s->udp) {                      /* a default address for sending */
        if (udp_connect(s->udp, &ip, r->addr.port) != ERR_OK)
            return -E_INVAL;
        g->remote = r->addr;
        to_gs(&s->udp->local_ip, s->udp->local_port, &g->local);
        set_state(s, GS_SOCK_CONNECTED, 0);
        return 0;
    }
    if (!s->tcp || g->state != GS_SOCK_OPEN)
        return -E_ISCONN;
    g->remote = r->addr;
    set_state(s, GS_SOCK_CONNECTING, 0);
    err_t err = tcp_connect(s->tcp, &ip, r->addr.port, on_connected);
    if (err != ERR_OK) {
        set_state(s, GS_SOCK_OPEN, 0);
        return err == ERR_RTE ? -E_NETUNREACH : -E_INVAL;
    }
    return 0;
}

static i32 do_listen(struct sock *s, u32 backlog)
{
    if (!s->tcp)
        return -E_INVAL;
    if (backlog < 1 || backlog > GS_NET_BACKLOG)
        backlog = GS_NET_BACKLOG;
    tcp_detach(s);
    err_t err;
    struct tcp_pcb *l = tcp_listen_with_backlog_and_err(s->tcp, (u8_t)backlog, &err);
    if (!l) {
        tcp_attach(s);
        return err == ERR_USE ? -E_ADDRINUSE : -E_NOMEM;
    }
    s->tcp = l;                        /* the old one is freed */
    tcp_arg(l, s);
    tcp_accept(l, on_accept);
    set_state(s, GS_SOCK_LISTENING, 0);
    return 0;
}

static i32 do_option(struct sock *s, const struct gs_net_request *r)
{
    if (!s->tcp)
        return 0;
    bool on = r->addr.port != 0;
    if (r->arg == GS_NETO_NODELAY) {
        if (on) tcp_nagle_disable(s->tcp); else tcp_nagle_enable(s->tcp);
    } else if (r->arg == GS_NETO_KEEPALIVE) {
        if (on) ip_set_option(s->tcp, SOF_KEEPALIVE); else ip_reset_option(s->tcp, SOF_KEEPALIVE);
    }
    return 0;
}

static void service(struct client *c)
{
    for (int i = 0; i < GS_NET_SOCKETS; i++) {
        struct sock *s = &c->s[i];
        if (!s->used)
            continue;
        if (s->type == GS_NETS_STREAM) {
            push_rx(s);
            push_tx(s);
        } else if (s->udp) {
            push_datagrams(s);
        }
    }
}

void clients_request(int task, const void *data, u32 bytes, int ended_bell)
{
    struct gs_net_request r;
    memset(&r, 0, sizeof(r));
    memcpy(&r, data, bytes < sizeof(r) ? bytes : sizeof(r));
    struct client *c = client_of(task);

    if (r.op == GS_NETP_HELLO) {
        i32 res = hello(task, r.arg, ended_bell);
        c = client_of(task);
        if (c) {
            c->area->result = res;
            __atomic_store_n(&c->area->done, r.seq, __ATOMIC_RELEASE);
            c->ring = true;
        }
        return;                        /* refused: the program sees no answer and gives up */
    }
    if (!c)
        return;
    if (r.op == GS_NETP_KICK) {
        __atomic_store_n(&c->area->kick, 0, __ATOMIC_RELEASE);
        service(c);
        return;
    }

    bool later = false;
    i32 res;
    struct sock *s = sock_of(c, r.socket);
    switch (r.op) {
    case GS_NETP_SOCKET:   res = do_socket(c, &r); break;
    case GS_NETP_BIND:     res = s ? do_bind(s, &r) : -E_BADF; break;
    case GS_NETP_CONNECT:  res = s ? do_connect(s, &r) : -E_BADF; break;
    case GS_NETP_LISTEN:   res = s ? do_listen(s, r.arg) : -E_BADF; break;
    case GS_NETP_OPTION:   res = s ? do_option(s, &r) : -E_BADF; break;
    case GS_NETP_CLOSE:
        if (s) {
            if (s->type == GS_NETS_STREAM)
                push_tx(s);            /* the last of it, as far as lwIP has room */
            close_socket(s);
        }
        res = s ? 0 : -E_BADF;
        break;
    case GS_NETP_SHUTDOWN:
        if (s && s->tcp && shared(s)->state == GS_SOCK_CONNECTED) {
            push_tx(s);
            tcp_shutdown(s->tcp, 0, 1);
        }
        res = s ? 0 : -E_BADF;
        break;
    case GS_NETP_RESOLVE:  res = resolve(c, &r, &later); break;
    case GS_NETP_PING:     res = send_ping(c, &r); break;
    case GS_NETP_STATUS:   fill_status(c); res = 0; break;
    default:               res = -E_INVAL; break;
    }
    if (later)
        return;
    c->area->result = res;
    __atomic_store_n(&c->area->done, r.seq, __ATOMIC_RELEASE);
    c->ring = true;
}

/* Programs that have ended: let their connections go. */
void clients_check_ended(void)
{
    struct gs_task_info list[32];
    int n = gs_tasks(list, 32);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (!clients[i].used)
            continue;
        bool alive = false;
        for (int k = 0; k < n && !alive; k++)
            alive = list[k].id == clients[i].task;
        if (!alive)
            drop_client(&clients[i]);
    }
}

/* Anything the programs did while we weren't looking, then tell each
 * one that has news. */
void clients_service_and_ring(void)
{
    for (int i = 0; i < MAX_CLIENTS; i++) {
        struct client *c = &clients[i];
        if (!c->used)
            continue;
        if (__atomic_load_n(&c->area->kick, __ATOMIC_ACQUIRE)) {
            __atomic_store_n(&c->area->kick, 0, __ATOMIC_RELEASE);
            service(c);
        }
        /* A ping that never came back. */
        if (c->ping_sent && gs_uptime() - c->ping_sent > 10000)
            c->ping_sent = 0;
        if (c->ring) {
            c->ring = false;
            gs_bell_ring(c->task, GS_BELL(GS_NET_CLIENT_BELL));
        }
    }
}

void clients_start(struct netif *nif)
{
    the_netif = nif;
    ping4 = raw_new_ip_type(IPADDR_TYPE_V4, IP_PROTO_ICMP);
    if (ping4)
        raw_recv(ping4, on_echo, NULL);
    ping6 = raw_new_ip_type(IPADDR_TYPE_V6, IP6_NEXTH_ICMP6);
    if (ping6) {
        ping6->chksum_reqd = 1;        /* lwIP fills in ICMPv6's checksum (it covers the addresses) */
        ping6->chksum_offset = 2;
        raw_recv(ping6, on_echo, NULL);
    }
}
