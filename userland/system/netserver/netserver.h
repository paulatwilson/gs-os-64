/* netserver's parts, shared between its files (docs/network-spec.md). */
#ifndef NETSERVER_H
#define NETSERVER_H

#include "gs.h"
#include "lwip/netif.h"

/* port.c: lwIP's link to GS/OS and the card. */
void port_add_interface(struct netif *nif, const u8 mac[6]);
void port_receive(struct netif *nif);

/* clients.c: the programs using the network, and their sockets. */
void clients_start(struct netif *nif);
void clients_request(int task, const void *data, u32 bytes, int ended_bell);
void clients_check_ended(void);
void clients_service_and_ring(void);

#endif
