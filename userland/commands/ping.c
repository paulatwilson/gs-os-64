/* ping: is that computer there? Sends a ping (ICMP echo) once a
 * second and says how long each answer took. IPv4 or IPv6, by address
 * or name (docs/network-spec.md).
 *
 *   ping 10.0.2.2          four pings
 *   ping -c 10 fec0::2     ten
 *
 * Its package.info (read by the Makefile):
 *   description = Check another computer answers, and how quickly
 */

#include "gs.h"
#include "gs_net.h"
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <netdb.h>
#include <arpa/inet.h>

int main(int argc, char **argv)
{
    int count = 4;
    const char *host = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-c") && i + 1 < argc)
            count = atoi(argv[++i]);
        else
            host = argv[i];
    }
    if (!host || count < 1) {
        eprintf("Usage: ping [-c count] address-or-name\n");
        return 1;
    }
    struct addrinfo hints, *res;
    memset(&hints, 0, sizeof(hints));
    hints.ai_socktype = SOCK_DGRAM;
    int e = getaddrinfo(host, NULL, &hints, &res);
    if (e) {
        eprintf("ping: %s: %s\n", host, gai_strerror(e));
        return 1;
    }
    char text[INET6_ADDRSTRLEN];
    getnameinfo(res->ai_addr, res->ai_addrlen, text, sizeof(text), NULL, 0, NI_NUMERICHOST);
    printf("Pinging %s (%s)\n", host, text);
    int answered = 0;
    for (int i = 0; i < count; i++) {
        u64 start = gs_uptime();
        int ms = gs_ping(res->ai_addr, 2000);
        if (ms >= 0) {
            printf("  answer from %s: %d ms\n", text, ms);
            answered++;
        } else if (ms == -ETIMEDOUT) {
            printf("  no answer\n");
        } else {
            printf("  can't: error %d\n", -ms);
            break;
        }
        u64 took = gs_uptime() - start;
        if (i + 1 < count && took < 1000)
            gs_sleep(1000 - took);
    }
    printf("%d of %d answered\n", answered, count);
    freeaddrinfo(res);
    return answered ? 0 : 1;
}
