/* netserver: GS/OS 64's TCP/IP (docs/network-spec.md).
 *
 * Paul's choices (8 Dec 2026): TCP/IP runs here, in a system program,
 * not in the kernel (the Minix and QNX way), so a fault in it can't
 * bring the computer down; and it's lwIP, borrowed, not written anew.
 * The kernel only moves raw frames for us (GS_CALL_NET).
 *
 *   - Opens the network card. With no card there's nothing to do: it
 *     ends with 0, and init doesn't start it again.
 *   - Gets an IPv4 address by DHCP, and IPv6 addresses by itself
 *     (link-local, then SLAAC from the router), with DNS servers from
 *     DHCP and DHCPv6.
 *   - Gives programs their connections: they use the standard sockets
 *     calls in libgs, which talk to us through our letterbox and a share
 *     each (userland/include/gs_netproto.h, netserver/clients.c).
 *   - One loop: wait for the card's bell (frames came), a request, a
 *     program ending, or lwIP's next timer; then deal with each.
 *
 * Started from System/Startup as the system; init starts it again if
 * it stops. */

#include "gs.h"
#include "netserver/netserver.h"
#include "gs_netproto.h"
#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "lwip/dhcp.h"
#include "lwip/dhcp6.h"
#include "lwip/dns.h"
#include "lwip/ip_addr.h"

#define BELL_FRAMES   0
#define BELL_REQUEST  1
#define BELL_ENDED    2

static struct netif nif;

/* Name servers. DHCP (IPv4) and DHCPv6 both put theirs first (lwIP's
 * own "@todo"), so the later one would push the other out. We keep
 * DHCP's first and DHCPv6's second. */
static ip_addr_t dns_v4, dns_v6;

static void keep_both_name_servers(void)
{
    const ip_addr_t *first = dns_getserver(0);
    if (ip_addr_isany(first))
        return;
    if (IP_IS_V4(first))
        ip_addr_copy(dns_v4, *first);
    else
        ip_addr_copy(dns_v6, *first);
    if (!ip_addr_isany(&dns_v4) && !ip_addr_cmp(first, &dns_v4))
        dns_setserver(0, &dns_v4);
    if (!ip_addr_isany(&dns_v6) && !ip_addr_cmp(dns_getserver(1), &dns_v6))
        dns_setserver(1, &dns_v6);
}

static void say_addresses(struct netif *n, netif_nsc_reason_t reason,
                          const netif_ext_callback_args_t *args)
{
    if (reason & LWIP_NSC_IPV4_ADDRESS_CHANGED) {
        char a[IP4ADDR_STRLEN_MAX], g[IP4ADDR_STRLEN_MAX];
        ip4addr_ntoa_r(netif_ip4_addr(n), a, sizeof(a));
        ip4addr_ntoa_r(netif_ip4_gw(n), g, sizeof(g));
        gs_log("IPv4 address %s, router %s", a, g);
    }
    if (reason & LWIP_NSC_IPV6_ADDR_STATE_CHANGED) {
        int i = args->ipv6_addr_state_changed.addr_index;
        if (i >= 0 && i < LWIP_IPV6_NUM_ADDRESSES &&
            ip6_addr_ispreferred(netif_ip6_addr_state(n, i)) &&
            !ip6_addr_ispreferred(args->ipv6_addr_state_changed.old_state)) {
            char a[IP6ADDR_STRLEN_MAX];
            ip6addr_ntoa_r(netif_ip6_addr(n, i), a, sizeof(a));
            gs_log("IPv6 address %s", a);
        }
    }
}

int main(void)
{
    struct gs_net_info info;
    int r = gs_net_open(&info);
    if (r == GS_ERR_NOT_FOUND)
        return 0;                      /* no card: nothing to do */
    if (r < 0) {
        gs_log_warning("netserver: can't open the network card: %s", gs_error_text(r));
        return 1;
    }
    gs_net_bell(BELL_FRAMES);
    int box = gs_box_open(GS_NETSERVER_BOX, GS_POST_ANYONE);
    if (box < 0) {
        gs_log_warning("netserver: can't open its letterbox: %s", gs_error_text(box));
        return 1;
    }
    gs_box_bell(box, BELL_REQUEST);

    lwip_init();
    NETIF_DECLARE_EXT_CALLBACK(watch);
    netif_add_ext_callback(&watch, say_addresses);
    port_add_interface(&nif, info.mac);
    netif_set_hostname(&nif, "gsos64");
    netif_set_default(&nif);
    netif_set_up(&nif);
    netif_set_link_up(&nif);

    netif_create_ip6_linklocal_address(&nif, 1);
    netif_set_ip6_autoconfig_enabled(&nif, 1);
    dhcp6_enable_stateless(&nif);
    dhcp_start(&nif);
    clients_start(&nif);

    gs_log("netserver started: card %02x:%02x:%02x:%02x:%02x:%02x",
           info.mac[0], info.mac[1], info.mac[2], info.mac[3], info.mac[4], info.mac[5]);

    static struct gs_message m;
    for (;;) {
        u32 wait = sys_timeouts_sleeptime();
        u32 rang = gs_bell_wait(GS_BELL(BELL_FRAMES) | GS_BELL(BELL_REQUEST) | GS_BELL(BELL_ENDED), wait);
        port_receive(&nif);
        int n;
        while ((n = gs_box_collect(box, &m, 0)) >= 0) {
            clients_request(m.from_task, m.data, (u32)n, BELL_ENDED);
            port_receive(&nif);        /* keep the card's queue from filling meanwhile */
        }
        if (rang & GS_BELL(BELL_ENDED))
            clients_check_ended();
        sys_check_timeouts();
        keep_both_name_servers();
        clients_service_and_ring();
    }
}
