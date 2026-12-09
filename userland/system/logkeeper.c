/* logkeeper: keeps the system log on disk (docs/system-log-spec.md).
 * Started from System/Startup, as the system.
 *
 *   - At start-up the last start-up's log becomes System Log.1, and the
 *     older ones move up (.2, .3); the oldest goes. Restarted by init
 *     later in the same start-up, it carries on with the same file.
 *   - If the kernel stopped last time, its crash report is waiting: it's
 *     saved as "Crash Log <date> <time>", named in the hidden list of
 *     ones no one has looked at yet (Unseen), and then taken, so it's
 *     only saved once.
 *   - A program that stops (crashed, or gave up: gs_give_up) leaves a
 *     report in the kernel: each is saved as "Crash Log <date> <time>
 *     <program>" as soon as it comes (the kernel rings a bell).
 *   - Every 2 seconds it takes any new lines from the kernel's ring and,
 *     if there were any, saves the file again. A file can't be added to
 *     in GS/OS (a save replaces it, safely), so the file is kept in
 *     memory too; past 1 MB the oldest lines are left out.
 * It writes no files of its own but these, and nothing to the screen. */

#include "gs.h"
#include "systemlog.h"
#include "date.h"
#include "gsfs_format.h"

#define EVERY_MS     2000
#define FILE_MAX     (1024 * 1024)
#define FILE_KEEP    (768 * 1024)          /* what's kept when it grows past FILE_MAX */

static char *text;                          /* the file, in memory */
static usize len, room;
static usize header_len;                    /* the # line at the top */

static void add(const char *s, usize n)
{
    if (len + n + 1 > room) {
        usize want = room ? room * 2 : 64 * 1024;
        while (want < len + n + 1)
            want *= 2;
        char *bigger = realloc(text, want);
        if (!bigger)
            return;
        text = bigger;
        room = want;
    }
    memcpy(text + len, s, n);
    len += n;
    text[len] = 0;
}

/* Past FILE_MAX: keep the header and the newest FILE_KEEP bytes, from a
 * line's start, with a line saying so. */
static void trim(void)
{
    if (len <= FILE_MAX)
        return;
    usize from = len - FILE_KEEP;
    while (from < len && text[from - 1] != '\n')
        from++;
    static const char note[] = "# (older lines left out: this file keeps the newest 768 KB)\n";
    usize keep = len - from, nlen = sizeof(note) - 1;
    memmove(text + header_len + nlen, text + from, keep);
    memcpy(text + header_len, note, nlen);
    len = header_len + nlen + keep;
    text[len] = 0;
}

static int save(const char *path)
{
    int fd = gs_open(path, GS_OPEN_WRITE, "TXT");
    if (fd < 0)
        return fd;
    i64 w = gs_write(fd, text, len);
    int err = gs_close(fd);
    return w < 0 ? (int)w : err;
}

static void date_text(u64 secs, char *out, usize max)
{
    static const char *months[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    struct date_time d;
    date_from_seconds(secs, &d);
    snprintf(out, max, "%d %s %d, %02d:%02d:%02d", d.day, months[d.month - 1], d.year,
             d.hour, d.minute, d.second);
}

/* A crash report saved as `name` in System/Logs: its top line, then its
 * text. Logged if it can't be. */
static bool save_report(const char *name, const char *top, usize top_len, const void *body, usize body_len)
{
    char path[512];
    gs_log_path(name, path, sizeof(path));
    int fd = gs_open(path, GS_OPEN_WRITE, "TXT");
    int err = fd;
    if (fd >= 0) {
        gs_write(fd, top, top_len);
        gs_write(fd, body, body_len);
        err = gs_close(fd);
    }
    if (err < 0)
        gs_log_warning("Couldn't save the crash report as %s: %s", name, gs_error_text(err));
    return err >= 0;
}

/* When this start-up began, in seconds since 1970, from a header line. */
static bool header_started(const char *line, u64 *started)
{
    const char *open = strchr(line, '(');
    if (strncmp(line, GS_LOG_HEADER, strlen(GS_LOG_HEADER)) != 0 || !open)
        return false;
    u64 v = 0;
    for (const char *p = open + 1; *p >= '0' && *p <= '9'; p++)
        v = v * 10 + (u64)(*p - '0');
    *started = v;
    return v != 0;
}

static i64 read_file(const char *path, char *buf, usize max)
{
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;
    i64 n = gs_read(fd, buf, max);
    gs_close(fd);
    return n;
}

/* The same start-up as the file's? (init restarted us.) Then carry on
 * with it, and say up to what time it has. */
static bool carry_on(const char *path, u64 started, u64 *last_ms)
{
    struct gs_file_info info;
    if (gs_info(path, &info) != GS_OK || info.size == 0 || info.size > FILE_MAX + 4096)
        return false;
    char *buf = malloc(info.size + 1);
    if (!buf)
        return false;
    i64 n = read_file(path, buf, info.size);
    u64 file_started;
    if (n <= 0 || !header_started(buf, &file_started) ||
        file_started + 2 < started || file_started > started + 2) {
        free(buf);
        return false;
    }
    buf[n] = 0;
    char *nl = strchr(buf, '\n');
    header_len = nl ? (usize)(nl + 1 - buf) : (usize)n;
    add(buf, (usize)n);
    /* The newest line's time: lines up to then are in already. */
    *last_ms = 0;
    for (char *line = buf; line && *line;) {
        char *next = strchr(line, '\n');
        if (next)
            *next++ = 0;
        struct gs_log_entry e;
        if (gs_log_parse(line, &e))
            *last_ms = e.ms;
        line = next;
    }
    free(buf);
    return true;
}

static void rotate(void)
{
    char from[512], name[64];
    for (int i = GS_LOG_KEEP; i >= 1; i--) {
        if (i == 1)
            gs_log_path(GS_LOG_FILE, from, sizeof(from));
        else {
            snprintf(name, sizeof(name), "%s.%d", GS_LOG_FILE, i - 1);
            gs_log_path(name, from, sizeof(from));
        }
        snprintf(name, sizeof(name), "%s.%d", GS_LOG_FILE, i);
        if (i == GS_LOG_KEEP) {
            char oldest[512];
            gs_log_path(name, oldest, sizeof(oldest));
            gs_delete(oldest);
        }
        gs_rename_in_folder(from, name);
    }
}

/* The kernel stopped last time: save its report. */
static void save_crash(void)
{
    static u8 buf[GS_LOG_RING + 4096];
    i64 n = gs_log_crash(buf, sizeof(buf));
    if (n <= (i64)sizeof(struct gsfs_crash_head))
        return;
    const struct gsfs_crash_head *h = (const void *)buf;
    char when[40], name[96];
    date_text(h->time, when, sizeof(when));
    gs_log_crash_name(h->time, NULL, name, sizeof(name));
    char top[200];
    int t = snprintf(top, sizeof(top), "# GS/OS 64 crash report: it stopped on %s, after %lu.%03lu seconds running\n\n",
                     when, (unsigned long)(h->uptime_ms / 1000), (unsigned long)(h->uptime_ms % 1000));
    usize body = (usize)n - sizeof(*h);
    if (body > h->length)
        body = h->length;
    if (!save_report(name, top, (usize)t, buf + sizeof(*h), body))
        return;

    /* Into the list of ones no admin has looked at yet. */
    int fd;
    char unseen[512], list[4096];
    gs_log_path(GS_LOG_UNSEEN, unseen, sizeof(unseen));
    i64 have = read_file(unseen, list, sizeof(list) - 100);
    if (have < 0)
        have = 0;
    list[have] = 0;
    usize at = (usize)have;
    at += (usize)snprintf(list + at, sizeof(list) - at, "%s\n", name);
    fd = gs_open(unseen, GS_OPEN_WRITE, "TXT");
    if (fd >= 0) {
        gs_write(fd, list, at);
        gs_close(fd);
        gs_set_hidden(unseen, true);
    }
    gs_log_take();
    gs_log_warning("GS/OS 64 stopped last time (%s). Its report is in System/Logs/%s", when, name);
}

/* Programs that stopped since the last look: each report saved, once. */
static u64 next_stop = 1;

static void save_stops(void)
{
    static u8 buf[sizeof(struct gs_stop_report) + GS_STOP_TEXT_MAX];
    i64 n;
    while ((n = gs_log_stops(buf, sizeof(buf), next_stop)) > (i64)sizeof(struct gs_stop_report)) {
        const struct gs_stop_report *h = (const void *)buf;
        next_stop = h->number + 1;
        char when[40], name[96], top[200];
        date_text(h->time, when, sizeof(when));
        gs_log_crash_name(h->time, h->program, name, sizeof(name));
        int t = snprintf(top, sizeof(top), "# GS/OS 64 crash report: %s stopped on %s\n\n", h->program, when);
        usize body = (usize)n - sizeof(*h);
        save_report(name, top, (usize)t, buf + sizeof(*h), body < h->length ? body : h->length);
    }
}

#define BELL_STOPS 0

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    char folder[512], path[512];
    gs_log_path(NULL, folder, sizeof(folder));
    gs_create_folder(folder);                    /* mkvol makes it; just in case */
    gs_log_path(GS_LOG_FILE, path, sizeof(path));

    u64 started = gs_time() - gs_uptime() / 1000;
    u64 last_ms = 0;
    bool same = carry_on(path, started, &last_ms);
    if (!same) {
        rotate();
        char when[40], head[160];
        date_text(started, when, sizeof(when));
        int n = snprintf(head, sizeof(head), "%s%s (%lu)\n", GS_LOG_HEADER, when, (unsigned long)started);
        len = 0;
        add(head, (usize)n);
        header_len = len;
    }

    save_crash();
    gs_log_stops_bell(BELL_STOPS);

    static u8 buf[16 * 1024];
    char line[GS_LOG_TEXT_MAX + 64];
    u64 next = 1;
    bool dirty = !same;
    for (;;) {
        for (;;) {
            i64 n = gs_log_read(buf, sizeof(buf), next);
            if (n <= 0)
                break;
            for (i64 at = 0; at < n;) {
                const struct gs_log_line *r = (const void *)(buf + at);
                if (r->size < sizeof(*r))
                    break;
                next = r->number + 1;
                if (!same || r->ms > last_ms) {
                    usize l = gs_log_text(r, line, sizeof(line));
                    add(line, l);
                    dirty = true;
                }
                at += r->size;
            }
        }
        save_stops();
        same = false;           /* from here on everything is new */
        if (dirty) {
            trim();
            if (save(path) == GS_OK)
                dirty = false;
        }
        gs_bell_wait(GS_BELL(BELL_STOPS), EVERY_MS);    /* a program that stops: at once */
    }
}
