/* fetch: get a file from a web server (plain HTTP), into a file here.
 * Mostly to try the network end to end (docs/network-spec.md).
 *
 *   fetch http://10.0.2.2:8000/notes.txt          saves notes.txt
 *   fetch http://10.0.2.2:8000/notes.txt copy.txt
 *
 * It says the file's SHA-256 at the end, to check it against the
 * original.
 *
 * Its package.info (read by the Makefile):
 *   description = Get a file from a web server (http://)
 */

#include "gs.h"
#include "sha256.h"
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <netdb.h>
#include <sys/socket.h>

static int fail(const char *what)
{
    eprintf("fetch: %s\n", what);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc < 2 || strncmp(argv[1], "http://", 7) != 0) {
        eprintf("Usage: fetch http://host[:port]/path [file]\n");
        return 1;
    }
    /* http://host[:port]/path, with [v6] hosts */
    char host[256], port[8] = "80", path[1024] = "/";
    const char *p = argv[1] + 7;
    const char *end = p;
    if (*p == '[') {
        end = strchr(p, ']');
        if (!end)
            return fail("bad address");
        usize n = (usize)(end - p - 1);
        if (n >= sizeof(host))
            return fail("name too long");
        memcpy(host, p + 1, n);
        host[n] = 0;
        end++;
    } else {
        while (*end && *end != ':' && *end != '/')
            end++;
        usize n = (usize)(end - p);
        if (!n || n >= sizeof(host))
            return fail("bad address");
        memcpy(host, p, n);
        host[n] = 0;
    }
    if (*end == ':') {
        const char *q = ++end;
        while (*end && *end != '/')
            end++;
        usize n = (usize)(end - q);
        if (!n || n >= sizeof(port))
            return fail("bad port");
        memcpy(port, q, n);
        port[n] = 0;
    }
    if (*end == '/')
        strlcpy(path, end, sizeof(path));

    const char *out = argc > 2 ? argv[2] : path_name(path);
    if (!*out)
        out = "index.html";

    struct addrinfo hints, *res;
    memset(&hints, 0, sizeof(hints));
    hints.ai_socktype = SOCK_STREAM;
    int e = getaddrinfo(host, port, &hints, &res);
    if (e) {
        eprintf("fetch: %s: %s\n", host, gai_strerror(e));
        return 1;
    }
    int s = socket(res->ai_family, SOCK_STREAM, 0);
    if (s < 0)
        return fail("can't make a socket");
    if (connect(s, res->ai_addr, res->ai_addrlen) < 0) {
        eprintf("fetch: can't connect to %s port %s (error %d)\n", host, port, errno);
        return 1;
    }
    freeaddrinfo(res);

    char req[1400];
    int n = snprintf(req, sizeof(req), "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: GS/OS 64 fetch\r\n"
                     "Connection: close\r\n\r\n", path, host);
    if (send(s, req, (usize)n, 0) != n)
        return fail("couldn't send the request");

    /* The header, up to the blank line. */
    static char buf[64 * 1024];
    usize have = 0;
    char *body = NULL;
    while (!body) {
        if (have == sizeof(buf) - 1)
            return fail("the header is too long");
        ssize_t got = recv(s, buf + have, sizeof(buf) - 1 - have, 0);
        if (got <= 0)
            return fail("the server closed without answering");
        have += (usize)got;
        buf[have] = 0;
        body = strstr(buf, "\r\n\r\n");
    }
    body += 4;
    char *eol = strchr(buf, '\r');
    if (eol)
        *eol = 0;
    if (!strstr(buf, " 200")) {
        eprintf("fetch: the server said: %s\n", buf);
        return 1;
    }

    int fd = gs_open(out, GS_OPEN_WRITE, "BIN");
    if (fd < 0) {
        eprintf("fetch: can't write %s: %s\n", out, gs_error_text(fd));
        return 1;
    }
    u64 total = 0, start = gs_uptime();
    struct sha256 sum;
    sha256_start(&sum);
    usize first = have - (usize)(body - buf);
    if (first) {
        gs_write(fd, body, first);
        sha256_add(&sum, body, first);
        total += first;
    }
    for (;;) {
        ssize_t got = recv(s, buf, sizeof(buf), 0);
        if (got < 0) {
            eprintf("fetch: the connection failed (error %d)\n", errno);
            gs_close(fd);
            return 1;
        }
        if (!got)
            break;
        if (gs_write(fd, buf, (u64)got) != got) {
            eprintf("fetch: can't write %s\n", out);
            gs_close(fd);
            return 1;
        }
        sha256_add(&sum, buf, (usize)got);
        total += (u64)got;
    }
    close(s);
    gs_close(fd);
    u64 ms = gs_uptime() - start;
    printf("Saved %s: %lu bytes in %lu ms", out, total, ms);
    if (ms)
        printf(" (%lu KB a second)", total * 1000 / 1024 / ms);
    u8 digest[32];
    sha256_finish(&sum, digest);
    printf("\nSHA-256 ");
    for (int i = 0; i < 32; i++)
        printf("%02x", digest[i]);
    printf("\n");
    return 0;
}
