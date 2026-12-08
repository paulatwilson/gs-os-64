/* Finding file servers by Bonjour: GS/OS's glue over mdns.h (gs_find.h).
 *
 * One question, "who has _smb._tcp.local?", sent to 224.0.0.251:5353
 * from a port of our own. A Mac answers straight back to that port with
 * the server's own name (a PTR record), its host name and port (SRV) and
 * as a rule its address (A) in the same packet. A server whose address
 * didn't come with it is taken at the address the answer came from. */

#include "gs_find.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <arpa/inet.h>
#include "mdns.h"

#define SERVICE   "_smb._tcp.local."
#define SERVERS   32
#define HOSTS     32
#define DNS_NAME  256

struct instance {
    char name[DNS_NAME];               /* "Media Server._smb._tcp.local" */
    char host[DNS_NAME];               /* from its SRV: "Media-Server.local" */
    u16 port;
    char from[GS_FIND_ADDRESS];        /* where the answer came from */
    bool told;                         /* passed to the caller already */
};

struct host {
    char name[DNS_NAME];
    char address[GS_FIND_ADDRESS];
};

struct gs_find {
    int socket;
    u16 query_id;
    struct instance servers[SERVERS];
    int server_count;
    struct host hosts[HOSTS];
    int host_count;
    u32 buffer[512];                   /* mdns.h wants it 32-bit aligned */
};

/* A name from the packet, without its last dot. */
static void read_name(const void *data, size_t size, size_t offset, char out[DNS_NAME])
{
    mdns_string_t s = mdns_string_extract(data, size, &offset, out, DNS_NAME);
    usize n = s.length < DNS_NAME ? s.length : DNS_NAME - 1;
    if (s.str != out)
        memmove(out, s.str, n);
    while (n && out[n - 1] == '.')
        n--;
    out[n] = 0;
}

static struct instance *instance_named(struct gs_find *f, const char *name, bool make)
{
    for (int i = 0; i < f->server_count; i++)
        if (!strcasecmp(f->servers[i].name, name))
            return &f->servers[i];
    if (!make || f->server_count == SERVERS)
        return NULL;
    struct instance *in = &f->servers[f->server_count++];
    memset(in, 0, sizeof(*in));
    strlcpy(in->name, name, sizeof(in->name));
    return in;
}

static const char *address_of(const struct gs_find *f, const char *host)
{
    for (int i = 0; i < f->host_count; i++)
        if (!strcasecmp(f->hosts[i].name, host))
            return f->hosts[i].address;
    return NULL;
}

static int record_came(int sock, const struct sockaddr *from, size_t addrlen, mdns_entry_type_t entry,
                       uint16_t query_id, uint16_t rtype, uint16_t rclass, uint32_t ttl,
                       const void *data, size_t size, size_t name_offset, size_t name_length,
                       size_t record_offset, size_t record_length, void *user_data)
{
    (void)sock, (void)addrlen, (void)entry, (void)query_id, (void)rclass, (void)name_length;
    struct gs_find *f = user_data;
    char name[DNS_NAME], other[DNS_NAME];
    read_name(data, size, name_offset, name);

    if (rtype == MDNS_RECORDTYPE_PTR && !strcasecmp(name, "_smb._tcp.local")) {
        if (ttl == 0)
            return 0;                  /* "gone": a server saying goodbye */
        mdns_string_t s = mdns_record_parse_ptr(data, size, record_offset, record_length,
                                                other, sizeof(other));
        usize n = s.length < sizeof(other) ? s.length : sizeof(other) - 1;
        if (s.str != other)
            memmove(other, s.str, n);
        while (n && other[n - 1] == '.')
            n--;
        other[n] = 0;
        struct instance *in = instance_named(f, other, true);
        if (in && from && from->sa_family == AF_INET && !in->from[0])
            inet_ntop(AF_INET, &((const struct sockaddr_in *)from)->sin_addr, in->from,
                      sizeof(in->from));
    } else if (rtype == MDNS_RECORDTYPE_SRV) {
        mdns_record_srv_t srv = mdns_record_parse_srv(data, size, record_offset, record_length,
                                                      other, sizeof(other));
        struct instance *in = instance_named(f, name, false);
        if (in) {
            usize n = srv.name.length < sizeof(in->host) ? srv.name.length : sizeof(in->host) - 1;
            memmove(in->host, srv.name.str, n);
            while (n && in->host[n - 1] == '.')
                n--;
            in->host[n] = 0;
            in->port = srv.port;
        }
    } else if (rtype == MDNS_RECORDTYPE_A && f->host_count < HOSTS && !address_of(f, name)) {
        struct sockaddr_in a;
        memset(&a, 0, sizeof(a));
        mdns_record_parse_a(data, size, record_offset, record_length, &a);
        struct host *h = &f->hosts[f->host_count++];
        strlcpy(h->name, name, sizeof(h->name));
        inet_ntop(AF_INET, &a.sin_addr, h->address, sizeof(h->address));
    }
    return 0;
}

/* "Media Server._smb._tcp.local" says "Media Server". DNS-SD lets a
 * name hold dots, so it's cut at the service, not at the first dot. */
static void own_name(const char *instance, char out[GS_FIND_NAME])
{
    static const char service[] = "._smb._tcp";
    usize n = strlen(instance);
    for (usize i = 0; instance[i]; i++)
        if (!strncasecmp(instance + i, service, sizeof(service) - 1)) {
            n = i;
            break;
        }
    if (n >= GS_FIND_NAME)
        n = GS_FIND_NAME - 1;
    memcpy(out, instance, n);
    out[n] = 0;
}

struct gs_find *gs_find_start(char *why)
{
    struct gs_find *f = calloc(1, sizeof(*f));
    if (!f) {
        snprintf(why, GS_FIND_WHY, "not enough memory");
        return NULL;
    }
    f->socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in any;
    memset(&any, 0, sizeof(any));
    any.sin_family = AF_INET;          /* port 0: one of our own, not 5353 */
    if (f->socket < 0 || bind(f->socket, (struct sockaddr *)&any, sizeof(any)) < 0) {
        snprintf(why, GS_FIND_WHY, "can't use the network (%s)", strerror(errno));
        if (f->socket >= 0)
            close(f->socket);
        free(f);
        return NULL;
    }
    fcntl(f->socket, F_SETFL, O_NONBLOCK);
    f->query_id = (u16)(random() | 1);
    gs_find_ask(f);
    return f;
}

void gs_find_ask(struct gs_find *f)
{
    mdns_query_send(f->socket, MDNS_RECORDTYPE_PTR, SERVICE, strlen(SERVICE), f->buffer,
                    sizeof(f->buffer), f->query_id);
}

int gs_find_poll(struct gs_find *f, gs_found_fn each, void *arg)
{
    /* Every packet waiting, then whoever is complete. */
    for (int packets = 0; packets < 64; packets++) {
        struct pollfd p = { .fd = f->socket, .events = POLLIN };
        if (poll(&p, 1, 0) <= 0 || !(p.revents & POLLIN))
            break;
        mdns_query_recv(f->socket, f->buffer, sizeof(f->buffer), record_came, f, f->query_id);
    }
    int new = 0;
    for (int i = 0; i < f->server_count; i++) {
        struct instance *in = &f->servers[i];
        if (in->told)
            continue;
        const char *address = in->host[0] ? address_of(f, in->host) : NULL;
        if (!address)
            address = in->from[0] ? in->from : NULL;
        if (!address)
            continue;
        struct gs_found_server server;
        own_name(in->name, server.name);
        strlcpy(server.address, address, sizeof(server.address));
        server.port = in->port ? in->port : 445;
        in->told = true;
        new++;
        if (each)
            each(&server, arg);
    }
    return new;
}

int gs_find_socket(const struct gs_find *f)
{
    return f->socket;
}

void gs_find_stop(struct gs_find *f)
{
    if (!f)
        return;
    close(f->socket);
    free(f);
}

int gs_find_servers(int ms, gs_found_fn each, void *arg, char *why)
{
    struct gs_find *f = gs_find_start(why);
    if (!f)
        return -1;
    int found = 0;
    u64 start = gs_uptime();
    bool asked_again = false;
    for (;;) {
        u64 now = gs_uptime();
        if (now - start >= (u64)ms)
            break;
        if (!asked_again && now - start >= (u64)ms / 3) {
            gs_find_ask(f);
            asked_again = true;
        }
        struct pollfd p = { .fd = f->socket, .events = POLLIN };
        poll(&p, 1, 100);
        found += gs_find_poll(f, each, arg);
    }
    gs_find_stop(f);
    return found;
}
