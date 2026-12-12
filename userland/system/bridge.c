/* bridge (System/Startup/bridge on the disk): GS/Bridge, the link to the
 * host computer (docs/bridge-spec.md).
 *
 * Paul's choices (12 Dec 2026): one system program owns the host channel
 * and every program that wants the host asks it, so nothing needs a way
 * round (A, over the kernel letting each program take turns and over a
 * second channel). The clipboard: the Scrap and the host's clipboard swap
 * text only when someone copies or pastes, never in the background (A).
 * The host's files: as before, an admin, or a task an admin let in (addo,
 * for Scout), but we keep the list now, not the kernel (A).
 *
 * Programs ask with libgs's gs_bridge_ask (lib/bridge.c); gs.h has the
 * letters. We talk to the host's helper (tools/host-exchange.m) one
 * request at a time: a line, then "OK <n>" and n bytes, or "ERR why".
 *
 * Started from System/Startup as the system (only the system may use the
 * host channel); init starts it again if it stops. With no host channel
 * it ends with 0, and init leaves it. */

#include "gs.h"
#include <string.h>

#define FILE_LIMIT  (64UL * 1024 * 1024)     /* the host helper's, and a share's */
#define WAIT_MS     5000                     /* the host helper silent this long: it's gone */
#define BELL_LETTER 0
#define BELL_ENDED  1

/* ---- The host channel ---- */

static char why[GS_BRIDGE_WHY];              /* the host's words when it says no */

static int transfer(int op, void *buffer, u64 length)
{
    u8 *bytes = buffer;
    u64 deadline = gs_uptime() + WAIT_MS;
    unsigned idle = 0;
    while (length) {
        i64 n = gs_exchange(op, bytes, length);
        if (n < 0)
            return (int)n;
        if (n) {
            idle = 0;
            bytes += n;
            length -= (u64)n;
            deadline = gs_uptime() + WAIT_MS;
        } else if (gs_uptime() >= deadline) {
            strlcpy(why, "The host computer's helper isn't answering", sizeof(why));
            return GS_ERR_IO;
        } else if (++idle == 128) {
            idle = 0;                        /* the virtual UART refills its small FIFO between polls */
            gs_sleep(1);
        }
    }
    return GS_OK;
}

static int send_line(const char *line)
{
    return transfer(GS_EXCHANGE_WRITE, (void *)line, strlen(line));
}

/* "OK", "OK <n>" (when `length` is given) or "ERR why". */
static int reply(u64 *length)
{
    char line[256];
    usize used = 0;
    for (;;) {
        int err = transfer(GS_EXCHANGE_READ, line + used, 1);
        if (err)
            return err;
        if (line[used] == '\n')
            break;
        if (++used == sizeof(line) - 1)
            return GS_ERR_IO;
    }
    line[used] = 0;
    if (!strncmp(line, "ERR ", 4)) {
        strlcpy(why, line + 4, sizeof(why));
        return GS_ERR_IO;
    }
    if (!length)
        return strcmp(line, "OK") ? GS_ERR_IO : GS_OK;
    if (strncmp(line, "OK ", 3) || !line[3])
        return GS_ERR_IO;
    u64 size = 0;
    for (const char *p = line + 3; *p; p++) {
        if (*p < '0' || *p > '9' || size > FILE_LIMIT)
            return GS_ERR_IO;
        size = size * 10 + (u64)(*p - '0');
    }
    if (size > FILE_LIMIT)
        return GS_ERR_IO;
    *length = size;
    return GS_OK;
}

/* The answer's bytes, into a share of their own (0 for none). */
static int receive(i32 *share, u64 *length)
{
    *share = 0;
    int err = reply(length);
    if (err || !*length)
        return err;
    struct gs_share_info out;
    i32 s = gs_share_make(*length, &out);
    if (s < 0) {
        u8 discard[256];                     /* keep the line in step */
        for (u64 left = *length; left;) {
            u64 n = left > sizeof(discard) ? sizeof(discard) : left;
            if (transfer(GS_EXCHANGE_READ, discard, n))
                break;
            left -= n;
        }
        return s;
    }
    if ((err = transfer(GS_EXCHANGE_READ, (void *)out.address, *length)) != GS_OK) {
        gs_share_drop(s);
        return err;
    }
    *share = s;
    return GS_OK;
}

static int open_channel(void)
{
    why[0] = 0;
    return (int)gs_exchange(GS_EXCHANGE_OPEN, NULL, 0);
}

static void close_channel(void)
{
    gs_exchange(GS_EXCHANGE_CLOSE, NULL, 0);
}

/* One request line; its answer in a share. */
static int request(const char *line, i32 *share, u64 *length)
{
    int err = open_channel();
    if (!err)
        err = send_line(line);
    if (!err)
        err = receive(share, length);
    close_channel();
    return err;
}

/* ---- The clipboard ---- */

static i64 known = -1;              /* the host clipboard's change count after our last look or copy */
static bool away;                   /* the host didn't answer: skip pastes until a copy gets through */

static i64 read_count(const char *p, u64 n, u64 *used)
{
    i64 count = 0;
    u64 i = 0;
    for (; i < n && p[i] >= '0' && p[i] <= '9'; i++)
        count = count * 10 + (p[i] - '0');
    *used = i;
    return i ? count : -1;
}

static void clip_put(const u8 *text, u64 length)
{
    char line[48];
    snprintf(line, sizeof(line), "CLIPPUT %llu\n", (unsigned long long)length);
    int err = open_channel();
    if (!err)
        err = send_line(line);
    if (!err)
        err = reply(NULL);
    if (!err && length)
        err = transfer(GS_EXCHANGE_WRITE, (void *)text, length);
    u64 size = 0;
    char answer[24];
    if (!err)
        err = reply(&size);
    if (!err && size >= sizeof(answer))
        err = GS_ERR_IO;
    if (!err)
        err = transfer(GS_EXCHANGE_READ, answer, size);
    close_channel();
    u64 used;
    i64 count = err ? -1 : read_count(answer, size, &used);
    if (count >= 0 && used == size) {
        known = count;
        away = false;
    } else if (!away) {
        gs_log_warning("GS/Bridge: couldn't copy to the host: %s", why[0] ? why : gs_error_text(err ? err : GS_ERR_IO));
        away = true;
    }
}

static void clip_get(int task, struct gs_bridge_answer *a)
{
    a->status = GS_ERR_NOT_FOUND;
    if (away)
        return;
    char line[48];
    snprintf(line, sizeof(line), "CLIPGET %lld\n", (long long)known);
    i32 share;
    u64 length;
    int err = request(line, &share, &length);
    struct gs_share_info in;
    if (!err && (share <= 0 || gs_share_open(share, &in) != GS_OK))
        err = GS_ERR_IO;
    if (err) {
        gs_log_warning("GS/Bridge: couldn't read the host's clipboard: %s", why[0] ? why : gs_error_text(err));
        away = true;
        return;
    }
    u64 used;
    i64 count = read_count((const char *)in.address, length, &used);
    if (count < 0 || used >= length || ((const char *)in.address)[used] != '\n' || count == known) {
        gs_share_drop(share);
        return;                              /* nothing new on the host */
    }
    known = count;
    a->status = GS_OK;
    u64 start = used + 1, bytes = length - start;
    if (bytes) {
        struct gs_share_info out;
        i32 s = gs_share_make(bytes, &out);
        if (s < 0) {
            a->status = s;
        } else {
            memcpy((void *)out.address, (const u8 *)in.address + start, bytes);
            a->status = gs_share_give(s, task, GS_SHARE_READ_ONLY);
            if (a->status == GS_OK) {
                a->share = s;
                a->length = bytes;
            }
            gs_share_drop(s);                /* theirs alone now */
        }
    }
    gs_share_drop(share);
}

/* ---- Who may use the host's files ---- */

static int *let_in;                          /* tasks an admin let in, while they run */
static int let_in_count, let_in_room;

static bool may_use_files(const struct gs_message *m)
{
    if (m->from_who & GS_WHO_ADMIN)
        return true;
    for (int i = 0; i < let_in_count; i++)
        if (let_in[i] == m->from_task)
            return true;
    return false;
}

static int allow(const struct gs_message *m, int task)
{
    if (!(m->from_who & GS_WHO_ADMIN))
        return GS_ERR_DENIED;
    int err = gs_bell_on_end(task, BELL_ENDED);
    if (err)
        return err;                          /* not running */
    for (int i = 0; i < let_in_count; i++)
        if (let_in[i] == task)
            return GS_OK;
    if (let_in_count == let_in_room) {
        int room = let_in_room ? let_in_room * 2 : 4;
        int *bigger = gs_new_memory((u64)room * sizeof(*bigger));
        if (!bigger)
            return GS_ERR_NO_MEMORY;
        if (let_in_count)
            memcpy(bigger, let_in, (u64)let_in_count * sizeof(*bigger));
        gs_free_memory(let_in);
        let_in = bigger;
        let_in_room = room;
    }
    let_in[let_in_count++] = task;
    return GS_OK;
}

/* A let-in task ended: asking to watch it again says which. */
static void forget_ended(void)
{
    for (int i = 0; i < let_in_count;) {
        if (gs_bell_on_end(let_in[i], BELL_ENDED) == GS_ERR_NO_TASK)
            let_in[i] = let_in[--let_in_count];
        else
            i++;
    }
}

/* ---- The host's files ---- */

/* The path at the start of the letter's share (it ends with a 0 before
 * `offset`), on one line: no line breaks. */
static bool read_path(const struct gs_share_info *in, const struct gs_bridge_letter *l, const char **path)
{
    const char *p = (const char *)in->address;
    if (!l->offset || l->offset > in->bytes || l->offset > 1024 || p[l->offset - 1] != '\0')
        return false;
    for (u64 i = 0; i + 1 < l->offset; i++)
        if (p[i] == '\n' || p[i] == '\r' || p[i] == '\0')
            return false;
    *path = p;
    return true;
}

static void answer_with(int task, struct gs_bridge_answer *a, int err, i32 share, u64 length)
{
    a->status = err;
    if (err)
        strlcpy(a->why, why, sizeof(a->why));
    else if (share > 0 && (a->status = gs_share_give(share, task, GS_SHARE_READ_ONLY)) == GS_OK) {
        a->share = share;
        a->length = length;
    }
    if (share > 0)
        gs_share_drop(share);                /* theirs alone now */
}

static void files(const struct gs_message *m, const struct gs_bridge_letter *l, struct gs_bridge_answer *a)
{
    struct gs_share_info in;
    const char *path;
    if (l->share <= 0 || gs_share_open(l->share, &in) != GS_OK) {
        a->status = GS_ERR_BAD_CALL;
        return;
    }
    if (!read_path(&in, l, &path)) {
        a->status = GS_ERR_BAD_NAME;
        gs_share_drop(l->share);
        return;
    }
    char line[1100];
    i32 share = 0;
    u64 length = 0;
    int err;
    if (l->op == GS_BRIDGE_FILES_LIST) {
        snprintf(line, sizeof(line), "BROWSE %s\n", path);
        err = request(line, &share, &length);
    } else if (l->op == GS_BRIDGE_FILES_GET) {
        snprintf(line, sizeof(line), "FETCH %s\n", path);
        err = request(line, &share, &length);
    } else if (l->length > in.bytes - l->offset || l->length > FILE_LIMIT) {
        err = GS_ERR_TOO_BIG;
    } else {
        /* PUT goes into the folder last browsed, so browse it first. */
        char folder[1024];
        strlcpy(folder, path, sizeof(folder));
        char *slash = strrchr(folder, '/');
        const char *name = slash ? slash + 1 : path;
        if (slash)
            *slash = 0;
        else
            folder[0] = 0;
        snprintf(line, sizeof(line), "BROWSE %s\n", folder);
        err = open_channel();
        if (!err)
            err = send_line(line);
        if (!err)
            err = receive(&share, &length);  /* the listing: not wanted */
        if (share > 0)
            gs_share_drop(share);
        share = 0;
        length = 0;
        snprintf(line, sizeof(line), "PUT %llu %s\n", (unsigned long long)l->length, name);
        if (!err)
            err = send_line(line);
        if (!err)
            err = reply(NULL);
        if (!err && l->length)
            err = transfer(GS_EXCHANGE_WRITE, (u8 *)in.address + l->offset, l->length);
        if (!err)
            err = reply(NULL);
        close_channel();
    }
    gs_share_drop(l->share);
    answer_with(m->from_task, a, err, share, length);
}

int main(void)
{
    if (gs_exchange(GS_EXCHANGE_OPEN, NULL, 0) == GS_ERR_NOT_FOUND)
        return 0;                            /* no host channel: nothing to do */
    gs_exchange(GS_EXCHANGE_CLOSE, NULL, 0);
    int box = gs_box_open(GS_BRIDGE_BOX, GS_POST_ANYONE);
    if (box < 0) {
        gs_log_warning("GS/Bridge: can't open its letterbox: %s", gs_error_text(box));
        return 1;
    }
    gs_box_bell(box, BELL_LETTER);
    gs_log("GS/Bridge started");

    static struct gs_message m;
    for (;;) {
        u32 rang = gs_bell_wait(GS_BELL(BELL_LETTER) | GS_BELL(BELL_ENDED), GS_FOREVER);
        if (rang & GS_BELL(BELL_ENDED))
            forget_ended();
        int len;
        while ((len = gs_box_collect(box, &m, 0)) >= 0) {
            if (len != (int)sizeof(struct gs_bridge_letter))
                continue;
            struct gs_bridge_letter l;
            memcpy(&l, m.data, sizeof(l));
            if (l.magic != GS_BRIDGE_MAGIC)
                continue;
            l.reply[sizeof(l.reply) - 1] = '\0';

            struct gs_bridge_answer a;
            memset(&a, 0, sizeof(a));
            a.magic = GS_BRIDGE_MAGIC;
            a.op = l.op;
            a.serial = l.serial;
            why[0] = 0;
            switch (l.op) {
            case GS_BRIDGE_CLIP_PUT: {
                struct gs_share_info in;
                if (l.share > 0 && gs_share_open(l.share, &in) == GS_OK) {
                    if (l.offset <= in.bytes && l.length <= in.bytes - l.offset)
                        clip_put((const u8 *)in.address + l.offset, l.length);
                    gs_share_drop(l.share);
                }
                a.status = GS_OK;
                break;
            }
            case GS_BRIDGE_CLIP_GET:
                clip_get(m.from_task, &a);
                break;
            case GS_BRIDGE_HOST_TYPE: {
                i32 share;
                u64 length;
                int err = request("HOSTTYPE\n", &share, &length);
                answer_with(m.from_task, &a, err, share, length);
                break;
            }
            case GS_BRIDGE_FILES_LIST:
            case GS_BRIDGE_FILES_GET:
            case GS_BRIDGE_FILES_PUT:
                if (!may_use_files(&m)) {
                    a.status = GS_ERR_DENIED;
                    struct gs_share_info in;
                    if (l.share > 0 && gs_share_open(l.share, &in) == GS_OK)
                        gs_share_drop(l.share);
                } else {
                    files(&m, &l, &a);
                }
                break;
            case GS_BRIDGE_ALLOW:
                a.status = allow(&m, l.task);
                break;
            default:
                a.status = GS_ERR_BAD_CALL;
            }
            /* A share nobody collects goes back when its taker ends. */
            if (l.reply[0])
                gs_box_post(l.reply, &a, sizeof(a));
        }
    }
}
