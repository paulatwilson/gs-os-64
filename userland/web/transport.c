/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf. */
#include "web.h"
#include <mbedtls/ssl.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/entropy.h>
#include <psa/crypto.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>

extern const unsigned char web_roots[], web_roots_end[];
static mbedtls_x509_crt roots;
static bool ready;

mbedtls_ms_time_t mbedtls_ms_time(void) { return gs_uptime(); }

struct tm *mbedtls_platform_gmtime_r(const mbedtls_time_t *t, struct tm *result)
{
    if (*t < 0 || *t > 253402300799LL)
        return NULL;
    struct date_time d;
    date_from_seconds(*t, &d);
    *result = (struct tm){.tm_year = d.year - 1900,
                          .tm_mon = d.month - 1,
                          .tm_mday = d.day,
                          .tm_hour = d.hour,
                          .tm_min = d.minute,
                          .tm_sec = d.second};
    return result;
}

static int random_bytes(void *unused, unsigned char *p, size_t n)
{
    (void)unused;
    while (n) {
        size_t part = n > 4096 ? 4096 : n;
        if (gs_secure_random(p, part) != GS_OK)
            return -1;
        p += part;
        n -= part;
    }
    return 0;
}

/* Mbed TLS's entropy module (used by curl) draws from here. */
int mbedtls_hardware_poll(void *data, unsigned char *out, size_t len, size_t *olen)
{
    *olen = 0;
    if (random_bytes(data, out, len))
        return -1;
    *olen = len;
    return 0;
}

psa_status_t mbedtls_psa_external_get_random(mbedtls_psa_external_random_context_t *ctx,
                                             uint8_t *out, size_t n, size_t *written)
{
    *written = 0;
    if (random_bytes(ctx, out, n))
        return PSA_ERROR_INSUFFICIENT_ENTROPY;
    *written = n;
    return PSA_SUCCESS;
}

struct connection {
    int fd;
    u64 deadline;
    bool (*idle)(void);
};

static bool wait_for(struct connection *c, short events)
{
    struct pollfd p = {.fd = c->fd, .events = events};
    while (gs_uptime() < c->deadline && (!c->idle || c->idle())) {
        int r = poll(&p, 1, 50);
        if (r)
            return r > 0 && !(p.revents & POLLNVAL);
    }
    return false;
}

static int read_socket(void *arg, unsigned char *buf, size_t n)
{
    struct connection *c = arg;
    int got = recv(c->fd, buf, n, 0);
    return got < 0 && errno == EAGAIN ? MBEDTLS_ERR_SSL_WANT_READ : got;
}

static int write_socket(void *arg, const unsigned char *buf, size_t n)
{
    struct connection *c = arg;
    int sent = send(c->fd, buf, n, 0);
    return sent < 0 && errno == EAGAIN ? MBEDTLS_ERR_SSL_WANT_WRITE : sent;
}

static bool retry(struct connection *c, int r)
{
    if (r == MBEDTLS_ERR_SSL_WANT_READ)
        return wait_for(c, POLLIN);
    if (r == MBEDTLS_ERR_SSL_WANT_WRITE)
        return wait_for(c, POLLOUT);
    return false;
}

static bool dial(struct connection *c, const struct web_url *url)
{
    struct addrinfo hints = {.ai_socktype = SOCK_STREAM}, *list;
    if (getaddrinfo(url->host, url->port, &hints, &list))
        return false;
    for (struct addrinfo *a = list; a; a = a->ai_next) {
        c->fd = socket(a->ai_family, SOCK_STREAM, 0);
        if (c->fd < 0)
            continue;
        int err = 0;
        socklen_t size = sizeof(err);
        if (fcntl(c->fd, F_SETFL, O_NONBLOCK) == 0 &&
            (connect(c->fd, a->ai_addr, a->ai_addrlen) == 0 ||
             (errno == EINPROGRESS && wait_for(c, POLLOUT) &&
              !getsockopt(c->fd, SOL_SOCKET, SO_ERROR, &err, &size) && !err)))
            break;
        close(c->fd);
        c->fd = -1;
    }
    freeaddrinfo(list);
    return c->fd >= 0;
}

static int dechunk(char *data, size_t length)
{
    size_t at = 0, used = 0;
    while (at < length) {
        size_t n = 0, digits = 0;
        while (at < length) {
            unsigned char c = data[at];
            unsigned d;
            if (c >= '0' && c <= '9')
                d = c - '0';
            else if ((c | 32) >= 'a' && (c | 32) <= 'f')
                d = (c | 32) - 'a' + 10;
            else
                break;
            if (n > WEB_BODY_MAX / 16)
                return -1;
            n = n * 16 + d;
            ++digits;
            ++at;
        }
        if (!digits)
            return -1;
        if (at < length && data[at] == ';')
            while (at < length && data[at] != '\r' && data[at] != '\n')
                ++at;
        if (at + 2 > length || memcmp(data + at, "\r\n", 2))
            return -1;
        at += 2;
        if (!n) {
            if (length - at == 2 && !memcmp(data + at, "\r\n", 2))
                return (int)used;
            if (length - at >= 4 && !memcmp(data + length - 4, "\r\n\r\n", 4))
                return (int)used;
            return -1;
        }
        if (n + 2 > length - at || memcmp(data + at + n, "\r\n", 2))
            return -1;
        memmove(data + used, data + at, n);
        used += n;
        at += n + 2;
    }
    return -1;
}

static const char *unpack(char *wire, size_t bytes, bool complete, struct web_response *r)
{
    char *body = strstr(wire, "\r\n\r\n"), *line = strstr(wire, "\r\n");
    if (!body || !line || body - wire > 32768 || line - wire < 12 ||
        (strncmp(wire, "HTTP/1.1 ", 9) && strncmp(wire, "HTTP/1.0 ", 9)) || wire[9] < '1' ||
        wire[9] > '5' || wire[10] < '0' || wire[10] > '9' || wire[11] < '0' || wire[11] > '9')
        return "Invalid HTTP response";
    r->status = (wire[9] - '0') * 100 + (wire[10] - '0') * 10 + wire[11] - '0';
    size_t declared = 0;
    bool has_length = false, chunked = false;
    for (char *h = line + 2; h < body; h = line + 2) {
        line = strstr(h, "\r\n");
        if (!line)
            return "Invalid HTTP header";
        *line = 0;
        char *value = strchr(h, ':');
        if (!value)
            return "Invalid HTTP header";
        *value++ = 0;
        while (*value == ' ' || *value == '\t')
            ++value;
        char *end = line;
        while (end > value && (end[-1] == ' ' || end[-1] == '\t'))
            *--end = 0;
        if (!strcasecmp(h, "Content-Length")) {
            if (has_length || !*value)
                return "Invalid content length";
            has_length = true;
            for (; *value; ++value) {
                if (*value < '0' || *value > '9' || declared > WEB_BODY_MAX)
                    return "Unsupported page size";
                declared = declared * 10 + (*value - '0');
            }
        } else if (!strcasecmp(h, "Transfer-Encoding")) {
            if (chunked || strcasecmp(value, "chunked"))
                return "Unsupported transfer encoding";
            chunked = true;
        } else if (!strcasecmp(h, "Location")) {
            if (strlen(value) >= sizeof(r->location))
                return "Redirect address too long";
            strcpy(r->location, value);
        } else if (!strcasecmp(h, "Content-Type")) {
            char *params = strchr(value, ';');
            if (params)
                *params = 0;
            strlcpy(r->type, value, sizeof(r->type));
        } else if (!strcasecmp(h, "Content-Encoding") && strcasecmp(value, "identity"))
            return "Compressed response unsupported";
    }
    body += 4;
    size_t length = bytes - (size_t)(body - wire);
    if (chunked) {
        int n = dechunk(body, length);
        if (has_length || n < 0)
            return "Invalid chunked response";
        length = (size_t)n;
    } else if (has_length ? length != declared : !complete)
        return "Incomplete HTTPS response";
    if (length > WEB_BODY_MAX)
        return "Page exceeds 1 MiB";
    memmove(wire, body, length);
    wire[length] = 0;
    r->body = wire;
    r->length = length;
    return NULL;
}

const char *web_get(const struct web_url *url, struct web_response *response, bool (*idle)(void))
{
    memset(response, 0, sizeof(*response));
    if (!ready) {
        unsigned char probe;
        if (gs_secure_random(&probe, 1) != GS_OK)
            return "Secure random source unavailable";
        if (psa_crypto_init() != PSA_SUCCESS)
            return "Cannot initialise TLS";
        mbedtls_x509_crt_init(&roots);
        if (mbedtls_x509_crt_parse(&roots, web_roots, (size_t)(web_roots_end - web_roots)) < 0 ||
            !roots.raw.p) {
            mbedtls_x509_crt_free(&roots);
            return "Cannot read trusted certificates";
        }
        ready = true;
    }
    struct connection c = {.fd = -1, .deadline = gs_uptime() + 30000, .idle = idle};
    if (!dial(&c, url))
        return "Cannot connect to this server";
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config config;
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&config);
    const char *error = "TLS setup failed";
    char *wire = NULL;
    if (mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT))
        goto done;
    mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&config, &roots, NULL);
    mbedtls_ssl_conf_rng(&config, random_bytes, NULL);
    if (mbedtls_ssl_setup(&ssl, &config) || mbedtls_ssl_set_hostname(&ssl, url->host))
        goto done;
    mbedtls_ssl_set_bio(&ssl, &c, write_socket, read_socket, NULL);
    int rc;
    do {
        rc = mbedtls_ssl_handshake(&ssl);
    } while (retry(&c, rc));
    if (rc || mbedtls_ssl_get_verify_result(&ssl)) {
        error = rc == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED ? "Server certificate failed verification"
                                                          : "Secure connection failed";
        goto done;
    }
    char request[WEB_URL + 480];
    bool v6 = strchr(url->host, ':') != NULL;
    bool port = strcmp(url->port, "443") != 0;
    int n = snprintf(
        request, sizeof(request),
        "GET %s HTTP/1.0\r\nHost: %s%s%s%s%s\r\nUser-Agent: GSOS-Web/1\r\n"
        "Accept: text/html, text/plain\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n",
        url->target, v6 ? "[" : "", url->host, v6 ? "]" : "", port ? ":" : "",
        port ? url->port : "");
    error = "HTTPS request failed";
    for (int sent = 0; sent < n;) {
        rc = mbedtls_ssl_write(&ssl, (unsigned char *)request + sent, n - sent);
        if (rc > 0)
            sent += rc;
        else if (!retry(&c, rc))
            goto done;
    }
    size_t cap = 16384, len = 0;
    wire = malloc(cap + 1);
    for (;;) {
        if (!wire) {
            error = "Out of memory";
            goto done;
        }
        if (gs_uptime() >= c.deadline || (idle && !idle())) {
            error = "Request stopped or timed out";
            goto done;
        }
        if (len == cap) {
            if (cap >= WEB_BODY_MAX + 65536) {
                error = "Page exceeds 1 MiB";
                goto done;
            }
            cap *= 2;
            if (cap > WEB_BODY_MAX + 65536)
                cap = WEB_BODY_MAX + 65536;
            char *larger = realloc(wire, cap + 1);
            if (!larger) {
                error = "Out of memory";
                goto done;
            }
            wire = larger;
        }
        rc = mbedtls_ssl_read(&ssl, (unsigned char *)wire + len, cap - len);
        if (rc > 0) {
            len += (size_t)rc;
            continue;
        }
        if (retry(&c, rc))
            continue;
        if (rc && rc != MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
            error = "HTTPS read failed";
            goto done;
        }
        wire[len] = 0;
        /* rc 0: the server just closed the connection, without TLS's
         * goodbye (close_notify). Google and many big sites do; browsers
         * take the page as it is, and so do we. */
        error = unpack(wire, len, true, response);
        if (!error)
            wire = NULL;
        break;
    }
done:
    free(wire);
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&config);
    close(c.fd);
    return error;
}
