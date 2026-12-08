/* netinfo: the network: the card, the addresses netserver has, and
 * what the card has sent and received (docs/network-spec.md).
 *
 * Its package.info (read by the Makefile):
 *   aliases = ifconfig, ipconfig
 *   description = Show the network: addresses, router, name servers and counts
 */

#include "gs.h"
#include "gs_net.h"
#include <errno.h>

static void line(const char *label, const struct gs_net_addr *a)
{
    if (!a->family)
        return;
    char text[64];
    gs_net_addr_text(a, text, sizeof(text));
    printf("  %-11s%s\n", label, text);
}

int main(void)
{
    struct gs_net_info card;
    int r = gs_net_info(&card);
    if (r == GS_ERR_NOT_FOUND) {
        printf("  No network card.\n");
        return 0;
    }
    if (r < 0) {
        eprintf("netinfo: %s\n", gs_error_text(r));
        return 1;
    }
    printf("  Card       %02x:%02x:%02x:%02x:%02x:%02x\n",
           card.mac[0], card.mac[1], card.mac[2], card.mac[3], card.mac[4], card.mac[5]);

    struct gs_net_status st;
    r = gs_net_status(&st);
    if (r == -ENETDOWN) {
        printf("  " C_YELLOW "netserver isn't running" C_RESET "\n");
    } else if (r < 0) {
        printf("  netserver: error %d\n", -r);
    } else {
        printf("  Name       %s\n", st.hostname);
        line("IPv4", &st.ipv4);
        line("Netmask", &st.netmask);
        line("Router", &st.router);
        for (int i = 0; i < 3; i++)
            line(i ? "" : "IPv6", &st.ipv6[i]);
        for (int i = 0; i < 2; i++)
            line(i ? "" : "DNS", &st.dns[i]);
    }
    printf("  Received   %lu frames, %lu bytes\n", card.frames_in, card.bytes_in);
    printf("  Sent       %lu frames, %lu bytes\n", card.frames_out, card.bytes_out);
    if (card.dropped)
        printf("  Dropped    %lu\n", card.dropped);
    return 0;
}
