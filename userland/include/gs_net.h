/* GS/OS's own network calls, beside the standard sockets ones
 * (sys/socket.h, netdb.h): what netserver knows about the network, and
 * ping. docs/network-spec.md. */
#ifndef GS_NET_H
#define GS_NET_H

#include "gs.h"
#include "gs_netproto.h"
#include <sys/socket.h>

/* The addresses, router and name servers netserver has. 0, or -errno
 * (ENETDOWN if netserver isn't running). */
int  gs_net_status(struct gs_net_status *out);

/* Send one ping (ICMP echo) and wait up to wait_ms for the answer.
 * Returns the ms there and back, or -errno (ETIMEDOUT if none came). */
int  gs_ping(const struct sockaddr *to, u64 wait_ms);

/* An address as text: 10.0.2.15, fe80::1. */
void gs_net_addr_text(const struct gs_net_addr *a, char *out, usize max);

#endif
