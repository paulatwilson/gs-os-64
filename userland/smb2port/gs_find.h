/* Finding file servers on the network by themselves (Bonjour, mDNS).
 * docs/network-spec.md, "Finding servers".
 *
 * Macs and most NAS boxes announce their file sharing as _smb._tcp. We
 * ask once ("legacy unicast": from our own port, not 5353), and the
 * answers come straight back to that port, so nothing has to join a
 * multicast group. Built on mdns.h (userland/third_party/mdns). */
#ifndef GS_FIND_H
#define GS_FIND_H

#include "gs.h"

#define GS_FIND_NAME    64
#define GS_FIND_ADDRESS 48
#define GS_FIND_WHY     128

struct gs_found_server {
    char name[GS_FIND_NAME];           /* as it calls itself: "Media Server" */
    char address[GS_FIND_ADDRESS];     /* "192.168.0.7" */
    u16 port;                          /* 445 as a rule */
};

typedef void (*gs_found_fn)(const struct gs_found_server *server, void *arg);

struct gs_find;

/* Opens a socket and asks. NULL, and why says why, if it can't. */
struct gs_find *gs_find_start(char *why);

/* Asks again (an answer can be lost). */
void gs_find_ask(struct gs_find *find);

/* Takes the answers that have come, without waiting: `each` is called
 * once for each server not seen before. Returns how many were new. */
int gs_find_poll(struct gs_find *find, gs_found_fn each, void *arg);

/* The socket, for poll() while waiting. */
int gs_find_socket(const struct gs_find *find);

void gs_find_stop(struct gs_find *find);

/* All of it, for a command: asks, waits `ms`, asking again part way. */
int gs_find_servers(int ms, gs_found_fn each, void *arg, char *why);

#endif
