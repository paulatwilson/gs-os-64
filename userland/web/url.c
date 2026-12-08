/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf. */
#include "web.h"
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include <arpa/inet.h>

bool web_parse_url(const char *url, struct web_url *p)
{
    if (strlen(url) >= WEB_URL || strncasecmp(url, "https://", 8))
        return false;
    for (const unsigned char *c = (const unsigned char *)url; *c; c++)
        if (*c <= 32 || *c == 127 || *c == '\\')
            return false;
    const char *host = url + 8, *end = host;
    if (*host == '[') {
        end = strchr(++host, ']');
        if (!end)
            return false;
    } else {
        while (isalnum(*end) || *end == '.' || *end == '-')
            ++end;
    }
    usize len = end - host;
    if (!len || len >= sizeof(p->host))
        return false;
    memcpy(p->host, host, len);
    p->host[len] = 0;
    if (host != url + 8) {
        struct in6_addr addr;
        if (inet_pton(AF_INET6, p->host, &addr) != 1)
            return false;
        ++end;
    }
    strcpy(p->port, "443");
    if (*end == ':') {
        const char *port = ++end;
        while (isdigit(*end))
            ++end;
        usize n = end - port;
        if (!n || n >= sizeof(p->port))
            return false;
        memcpy(p->port, port, n);
        p->port[n] = 0;
        int value = atoi(p->port);
        if (value < 1 || value > 65535)
            return false;
    }
    if (*end && *end != '/' && *end != '?' && *end != '#')
        return false;
    const char *hash = strchr(end, '#');
    len = hash ? (usize)(hash - end) : strlen(end);
    usize pos = 0;
    if (*end != '/')
        p->target[pos++] = '/';
    memcpy(p->target + pos, end, len);
    p->target[pos + len] = 0;
    return true;
}

/* Remove dot segments from the path only. Query values are opaque. */
static void clean_path(char *path)
{
    char *read = path, *write = path;
    while (*read == '/') {
        if (!strncmp(read, "/./", 3)) {
            read += 2;
            continue;
        }
        bool parent =
            !strncmp(read, "/../", 4) || (!strncmp(read, "/..", 3) && (!read[3] || read[3] == '?'));
        if (parent) {
            while (write > path && write[-1] != '/')
                --write;
            if (write > path)
                --write;
            read += 3;
            if (*read != '/')
                *write++ = '/';
            continue;
        }
        if (!strncmp(read, "/.", 2) && (!read[2] || read[2] == '?')) {
            *write++ = '/';
            read += 2;
            break;
        }
        *write++ = *read++;
        while (*read && *read != '/' && *read != '?')
            *write++ = *read++;
    }
    memmove(write, read, strlen(read) + 1);
}

bool web_resolve(const char *base, const char *ref, char out[WEB_URL])
{
    char joined[WEB_URL];
    int n;
    if (!strncasecmp(ref, "https://", 8)) {
        n = snprintf(joined, sizeof(joined), "%s", ref);
    } else if (!strncmp(ref, "//", 2)) {
        n = snprintf(joined, sizeof(joined), "https:%s", ref);
    } else {
        /* A colon before the first slash/query/fragment introduces a scheme. */
        const char *c = ref;
        while (*c && *c != '/' && *c != '?' && *c != '#')
            if (*c++ == ':')
                return false;
        struct web_url p;
        if (!web_parse_url(base, &p))
            return false;
        const char *end = base + 8;
        while (*end && *end != '/' && *end != '?' && *end != '#')
            ++end;
        char origin[WEB_URL];
        memcpy(origin, base, end - base);
        origin[end - base] = 0;
        if (*ref == '/')
            p.target[0] = 0;
        else if (*ref && *ref != '#') {
            char *query = strchr(p.target, '?');
            if (query)
                *query = 0;
            if (*ref != '?')
                strrchr(p.target, '/')[1] = 0;
        }
        n = snprintf(joined, sizeof(joined), "%s%s%s", origin, p.target, ref);
    }
    struct web_url valid;
    if (n < 0 || n >= WEB_URL || !web_parse_url(joined, &valid))
        return false;
    char *hash = strchr(joined, '#');
    if (hash)
        *hash = 0;
    char *start = joined + 8;
    while (*start && *start != '/' && *start != '?')
        ++start;
    if (*start == '/')
        clean_path(start);
    strcpy(out, joined);
    return true;
}
