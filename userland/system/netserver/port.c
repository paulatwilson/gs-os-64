/* netserver: lwIP's link to GS/OS.
 *
 *   - The clock and random numbers lwIP asks for.
 *   - The network interface: frames out through gs_net_send, frames in
 *     from gs_net_receive (netserver's loop calls port_receive when the
 *     card's bell rings). */

#include "gs.h"
#include "netserver.h"
#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/etharp.h"
#include "lwip/ethip6.h"
#include "lwip/pbuf.h"
#include "netif/ethernet.h"

u32_t sys_now(void)
{
    return (u32_t)gs_uptime();
}

unsigned int gs_lwip_rand(void)
{
    unsigned int r;
    gs_random(&r, sizeof(r));
    return r;
}

void gs_lwip_assert(const char *what, const char *file, int line)
{
    gs_log_warning("netserver: lwIP check failed: %s (%s line %d)", what, file, line);
    gs_exit(2);
}

static u8 mac[6];

/* One frame out. The card's queue holds 32: if it's full, wait a moment
 * for it to send some. */
static err_t link_output(struct netif *nif, struct pbuf *p)
{
    (void)nif;
    static u8 frame[GS_NET_FRAME_MAX];
    if (p->tot_len > sizeof(frame))
        return ERR_BUF;
    u16_t n = pbuf_copy_partial(p, frame, sizeof(frame), 0);
    for (int tries = 0; tries < 50; tries++) {
        int r = gs_net_send(frame, n);
        if (r != GS_ERR_BUSY)
            return r < 0 ? ERR_IF : ERR_OK;
        gs_sleep(1);
    }
    return ERR_IF;
}

static err_t interface_init(struct netif *nif)
{
    nif->name[0] = 'e';
    nif->name[1] = 'n';
    nif->output = etharp_output;
    nif->output_ip6 = ethip6_output;
    nif->linkoutput = link_output;
    nif->mtu = 1500;
    nif->mtu6 = 1500;
    nif->hwaddr_len = 6;
    memcpy(nif->hwaddr, mac, 6);
    nif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET |
                 NETIF_FLAG_IGMP | NETIF_FLAG_MLD6;
    return ERR_OK;
}

void port_add_interface(struct netif *nif, const u8 card_mac[6])
{
    memcpy(mac, card_mac, 6);
    netif_add(nif, NULL, NULL, NULL, NULL, interface_init, netif_input);
}

/* Every frame waiting, into lwIP. */
void port_receive(struct netif *nif)
{
    static u8 frame[GS_NET_FRAME_MAX];
    int n;
    while ((n = gs_net_receive(frame, sizeof(frame))) > 0) {
        struct pbuf *p = pbuf_alloc(PBUF_RAW, (u16_t)n, PBUF_POOL);
        if (!p)
            continue;                  /* no room: dropped, as a busy card would */
        pbuf_take(p, frame, (u16_t)n);
        if (nif->input(p, nif) != ERR_OK)
            pbuf_free(p);
    }
}
