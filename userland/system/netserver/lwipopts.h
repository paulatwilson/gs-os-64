/* lwIP settings for netserver (docs/network-spec.md). lwIP's
 * src/include/lwip/opt.h explains every one. */
#ifndef GS_LWIPOPTS_H
#define GS_LWIPOPTS_H

/* One thread: netserver's own loop calls lwIP and its timers ("NO_SYS",
 * lwIP's raw API). Programs' connections come by letterbox, so lwIP's
 * own sockets and threads aren't used. */
#define NO_SYS                      1
#define SYS_LIGHTWEIGHT_PROT        0
#define LWIP_SOCKET                 0
#define LWIP_NETCONN                0
#define LWIP_SINGLE_NETIF           1

/* Memory: lwIP's heap and pools both come from malloc. */
#define MEM_LIBC_MALLOC             1
#define MEMP_MEM_MALLOC             1
#define MEM_ALIGNMENT               8
#define LWIP_PROVIDE_ERRNO          1

/* IPv4: an address from DHCP. */
#define LWIP_IPV4                   1
#define LWIP_ARP                    1
#define LWIP_ETHERNET               1
#define LWIP_ICMP                   1
#define LWIP_DHCP                   1
#define LWIP_DHCP_DOES_ACD_CHECK    0
#define LWIP_AUTOIP                 0
#define LWIP_IGMP                   1
#define IP_REASSEMBLY               1
#define IP_FRAG                     1

/* IPv6: link-local, then addresses from router adverts (SLAAC), and DNS
 * servers from stateless DHCPv6. */
#define LWIP_IPV6                   1
#define LWIP_IPV6_AUTOCONFIG        1
#define LWIP_IPV6_MLD               1
#define LWIP_IPV6_DHCP6             1
#define LWIP_IPV6_DHCP6_STATELESS   1
#define LWIP_IPV6_SEND_ROUTER_SOLICIT 1
#define LWIP_ND6_RDNSS_MAX_DNS_SERVERS 1
#define LWIP_IPV6_NUM_ADDRESSES     3
#define LWIP_IPV6_REASS             1
#define LWIP_IPV6_FRAG              1
#define IPV6_FRAG_COPYHEADER        1   /* needed with 64-bit pointers */

/* Names. */
#define LWIP_DNS                    1
#define DNS_MAX_SERVERS             2
#define LWIP_DHCP_MAX_DNS_SERVERS   2
#define DNS_TABLE_SIZE              8

/* UDP, TCP and raw (for ping). */
#define LWIP_UDP                    1
#define LWIP_TCP                    1
#define LWIP_RAW                    1
#define LWIP_TCP_KEEPALIVE          1
#define LWIP_SO_RCVBUF              0
#define MEMP_NUM_TCP_PCB            64
#define MEMP_NUM_TCP_PCB_LISTEN     16
#define MEMP_NUM_UDP_PCB            16
#define MEMP_NUM_RAW_PCB            8

/* The window is what a program's receive ring holds (64 KB,
 * gs_netproto.h), less a little: the window only opens again as the
 * program reads, so the sender can never send more than fits. */
#define TCP_MSS                     1460
#define TCP_WND                     (60 * 1024)
#define TCP_SND_BUF                 (32 * 1024)   /* the send ring's size; under 64 KB without window scaling */
#define TCP_SND_QUEUELEN            (4 * TCP_SND_BUF / TCP_MSS)
#define TCP_QUEUE_OOSEQ             1
#define PBUF_POOL_SIZE              256
#define MEMP_NUM_TCP_SEG            (TCP_SND_QUEUELEN + 64)

/* The card. */
#define LWIP_NETIF_HOSTNAME         1
#define LWIP_NETIF_STATUS_CALLBACK  1
#define LWIP_NETIF_LINK_CALLBACK    1
#define LWIP_NETIF_EXT_STATUS_CALLBACK 1
#define ETH_PAD_SIZE                0

/* No counters or debug output, for now. */
#define LWIP_STATS                  0

#ifdef GS_NET_DEBUG
#define LWIP_DEBUG 1
#define DHCP_DEBUG LWIP_DBG_ON
#define ETHARP_DEBUG LWIP_DBG_ON
#define UDP_DEBUG LWIP_DBG_ON
#define IP_DEBUG LWIP_DBG_ON
#endif

#endif
