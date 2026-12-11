/* The system log, in memory (docs/system-log-spec.md).
 *
 * A ring of 64 KB: each line is a struct gs_log_line record, and a new
 * one pushes out the oldest. Lines come from three places:
 *   - kprintf: every start-up line and warning, colour codes taken out
 *   - programs, through GS_LOG_WRITE (gs_log in libgs)
 *   - programs that stop: crashed, or given up with a reason (GS_CALL_GIVE_UP)
 * Nothing here writes files: logkeeper (System/Startup) reads the ring
 * and keeps System/Logs/System Log.
 *
 * The crash area: when the kernel itself stops, panic_frame builds a
 * report here and writes it straight to the blocks the volume keeps
 * back for it, with the polled disk driver. The next start-up finds it
 * and hands it to logkeeper (GS_LOG_CRASH, then GS_LOG_TAKE). */

#include <stdarg.h>
#include "log.h"
#include "kernel.h"
#include "arch.h"
#include "timer.h"
#include "sched.h"
#include "process.h"
#include "hal.h"
#include "format.h"
#include "gsfs_format.h"
#include "files.h"
#include "virtio_blk.h"

#define HEAD      ((usize)sizeof(struct gs_log_line))     /* 48 bytes */
#define LINE_MAX  ((HEAD + GS_LOG_TEXT_MAX + 1 + 7) & ~(usize)7)

static u8   ring[GS_LOG_RING] __attribute__((aligned(8)));
static usize oldest;          /* where the oldest record starts */
static usize used;            /* bytes in use */
static u64  oldest_number = 1, next_number = 1;

static void ring_put(usize at, const void *src, usize n)
{
    const u8 *s = src;
    for (usize i = 0; i < n; i++)
        ring[(at + i) % GS_LOG_RING] = s[i];
}

static void ring_get(usize at, void *dst, usize n)
{
    u8 *d = dst;
    for (usize i = 0; i < n; i++)
        d[i] = ring[(at + i) % GS_LOG_RING];
}

void log_add(int kind, int flags, int task, const char *from, const char *text, usize len)
{
    if (len > GS_LOG_TEXT_MAX)
        len = GS_LOG_TEXT_MAX;
    usize size = (HEAD + len + 1 + 7) & ~(usize)7;
    struct gs_log_line h;
    memset(&h, 0, sizeof(h));
    h.size = (u16)size;
    h.kind = (u8)kind;
    h.flags = (u8)flags;
    h.task = task;
    h.ms = timer_ms();
    strlcpy(h.from, from, sizeof(h.from));

    u64 irq = irq_save();
    while (used + size > GS_LOG_RING) {       /* push out the oldest */
        struct gs_log_line o;
        ring_get(oldest, &o, HEAD);
        oldest = (oldest + o.size) % GS_LOG_RING;
        used -= o.size;
        oldest_number = o.number + 1;
    }
    h.number = next_number++;
    usize at = (oldest + used) % GS_LOG_RING;
    ring_put(at, &h, HEAD);
    ring_put(at + HEAD, text, len);
    static const u8 zeros[8];
    ring_put(at + HEAD + len, zeros, size - HEAD - len);
    used += size;
    irq_restore(irq);
}

/* ---- kprintf's lines ---- */

static char kline[GS_LOG_TEXT_MAX + 1];
static usize klen;
static bool kwarn;
static int  kesc;             /* 0 text, 1 after ESC, 2 in ESC [ ..., 3 in ESC ] ... */
static u32  kparam;           /* the CSI number being read */
static u32  kparams[4];       /* the last few, to spot 38;5;N */
static int  kcount;

static void kparam_end(void)
{
    kparams[0] = kparams[1];
    kparams[1] = kparams[2];
    kparams[2] = kparam;
    kcount++;
    kparam = 0;
}

void log_kernel_putc(char c)
{
    u8 ch = (u8)c;
    switch (kesc) {
    case 1:
        kesc = ch == '[' ? 2 : ch == ']' ? 3 : 0;
        kparam = 0; kcount = 0;
        return;
    case 2:
        if (ch >= '0' && ch <= '9') {
            kparam = kparam * 10 + (ch - '0');
        } else if (ch == ';') {
            kparam_end();
        } else if (ch >= 0x40 && ch <= 0x7e) {
            kparam_end();
            /* 38;5;N: a text colour. Red, yellow and orange mark a warning. */
            if (kcount >= 3 && kparams[0] == 38 && kparams[1] == 5 &&
                (kparams[2] == 160 || kparams[2] == 214 || kparams[2] == 208))
                kwarn = true;
            kesc = 0;
        }
        return;
    case 3:
        if (ch == 7 || ch == '\\')
            kesc = 0;
        else if (ch == 0x1b)
            ;                  /* ESC \ ends it: wait for the backslash */
        return;
    }
    if (ch == 0x1b) {
        kesc = 1;
        return;
    }
    if (ch == '\n') {
        usize start = 0;
        while (start < klen && kline[start] == ' ')
            start++;                      /* the lines are indented on screen */
        while (klen > start && kline[klen - 1] == ' ')
            klen--;
        if (klen > start)
            log_add(kwarn ? GS_LOG_WARNING : GS_LOG_INFO, GS_LOG_KERNEL, 0, "kernel",
                    kline + start, klen - start);
        klen = 0;
        kwarn = false;
        return;
    }
    if (ch == '\r' || ch == 7)
        return;
    if (ch == '\t')
        ch = ' ';
    if (ch < 0x20)
        return;
    if (klen < GS_LOG_TEXT_MAX)
        kline[klen++] = (char)ch;
}

/* ---- Lines as text (crash reports) ---- */

struct sink {
    char *p;
    usize room, n;
};

static void sink_put(char c, void *ctx)
{
    struct sink *s = ctx;
    if (s->n < s->room)
        s->p[s->n++] = c;
}

static void sink_fmt(struct sink *s, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vformat(sink_put, s, fmt, ap);
    va_end(ap);
}

/* ---- Programs that stop (gs_api.h, "Programs that stop") ----
 *
 * The newest GS_STOP_KEPT reports, each a struct gs_stop_report and its
 * text, built by the exception handler (program_stopped) in the place the
 * next one goes. logkeeper and login ask to be rung when one is added. */

#define STOP_WATCHERS 4

static struct {
    struct gs_stop_report head;
    char text[GS_STOP_TEXT_MAX];
} stops[GS_STOP_KEPT];
static u64 stop_next = 1;
static struct { int task; u32 bell; } stop_watchers[STOP_WATCHERS];

char *log_stop_text(usize *room)
{
    *room = sizeof(stops[0].text);
    return stops[(stop_next - 1) % GS_STOP_KEPT].text;
}

void log_stop_add(const struct gs_stop_report *head, usize length)
{
    struct gs_stop_report *h = &stops[(stop_next - 1) % GS_STOP_KEPT].head;
    *h = *head;
    h->number = stop_next++;
    h->time = hal_rtc_seconds();
    h->length = (u32)(length < GS_STOP_TEXT_MAX ? length : GS_STOP_TEXT_MAX);
    char line[GS_LOG_TEXT_MAX];
    struct sink s = { line, sizeof(line), 0 };
    sink_fmt(&s, "%s stopped: %s", h->program, h->reason);
    log_add(GS_LOG_CRASHED, GS_LOG_KERNEL, h->task, h->program, line, s.n);
    for (int i = 0; i < STOP_WATCHERS; i++)
        if (stop_watchers[i].bell)
            task_ring(stop_watchers[i].task, stop_watchers[i].bell);
}

/* The kept report numbered `from` or the next after it. */
static i64 stops_read(struct process *p, u64 buf, u64 size, u64 from)
{
    u64 irq = irq_save();
    int best = -1;
    for (int i = 0; i < GS_STOP_KEPT; i++) {
        u64 n = stops[i].head.number;
        if (n && n >= from && (best < 0 || n < stops[best].head.number))
            best = i;
    }
    irq_restore(irq);
    if (best < 0)
        return 0;
    u64 n = sizeof(stops[best].head) + stops[best].head.length;
    if (n > size)
        n = size;
    if (copy_to_user(p, buf, &stops[best], n))
        return GS_ERR_BAD_ADDRESS;
    return (i64)n;
}

/* Ring this task's bell when a program stops; -1 stops. */
static i64 stops_bell(struct task *t, i64 bell)
{
    if (bell > 31)
        return GS_ERR_BAD_CALL;
    u64 irq = irq_save();                 /* task_find, and the list, with interrupts off */
    int free_at = -1;
    for (int i = 0; i < STOP_WATCHERS; i++) {
        if (stop_watchers[i].bell && stop_watchers[i].task == t->id) {
            stop_watchers[i].bell = 0;
            free_at = i;
        } else if (free_at < 0 && (!stop_watchers[i].bell || !task_find(stop_watchers[i].task))) {
            free_at = i;                  /* empty, or its task has ended */
        }
    }
    i64 r = GS_OK;
    if (bell >= 0 && free_at < 0) {
        r = GS_ERR_TOO_MANY;
    } else if (bell >= 0) {
        stop_watchers[free_at].task = t->id;
        stop_watchers[free_at].bell = GS_BELL(bell);
    }
    irq_restore(irq);
    return r;
}

/* One line as System/Logs/System Log has it (docs/system-log-spec.md):
 * seconds since start-up, a mark (- ! !!), where it came from, the text,
 * with tabs between. */
static void line_text(struct sink *s, const struct gs_log_line *h, const char *text)
{
    const char *mark = h->kind == GS_LOG_CRASHED ? "!!" : h->kind == GS_LOG_WARNING ? "!" : "-";
    sink_fmt(s, "%lu.%03lu\t%s\t%s%s\t%s\n", h->ms / 1000, h->ms % 1000, mark, h->from,
             (h->flags & GS_LOG_APP) ? " (app)" : "", text);
}

usize log_tail_text(char *out, usize max)
{
    /* Interrupts are off in a panic; elsewhere, hold them off while walking. */
    u64 irq = irq_save();
    /* Start far enough back that the text fits: skip the oldest until
     * what's left is under `max` bytes of records (text is always shorter). */
    usize at = oldest, left = used;
    while (left > max) {
        struct gs_log_line h;
        ring_get(at, &h, HEAD);
        at = (at + h.size) % GS_LOG_RING;
        left -= h.size;
    }
    struct sink s = { out, max, 0 };
    while (left > 0) {
        u64 rec[LINE_MAX / 8];
        struct gs_log_line *h = (struct gs_log_line *)rec;
        ring_get(at, h, HEAD);
        ring_get(at + HEAD, h->text, h->size - HEAD);
        h->text[GS_LOG_TEXT_MAX] = 0;
        line_text(&s, h, h->text);
        at = (at + h->size) % GS_LOG_RING;
        left -= h->size;
    }
    irq_restore(irq);
    return s.n;
}

/* ---- The crash area ---- */

#define CRASH_BYTES (GSFS_CRASH_BLOCKS * GSFS_BLOCK_SIZE)

static struct block_device *crash_disk;
static u64  crash_start, crash_blocks;
static u8   crash_buf[CRASH_BYTES] __attribute__((aligned(16)));
static u8   panic_buf[CRASH_BYTES] __attribute__((aligned(16)));
static bool crash_waiting;            /* crash_buf holds a report from last time */

void log_crash_setup(struct block_device *disk, u64 start_block, u64 blocks)
{
    if (!disk || !start_block || blocks < GSFS_CRASH_BLOCKS)
        return;
    crash_disk = disk;
    crash_start = start_block;
    crash_blocks = GSFS_CRASH_BLOCKS;
    u64 sectors = GSFS_BLOCK_SIZE / SECTOR_SIZE;
    if (disk->read(disk, crash_start * sectors, (u32)sectors, crash_buf))
        return;
    struct gsfs_crash_head *h = (struct gsfs_crash_head *)crash_buf;
    if (memcmp(h->magic, GSFS_CRASH_MAGIC, 8) != 0)
        return;
    if (h->length > CRASH_BYTES - sizeof(*h))
        h->length = CRASH_BYTES - sizeof(*h);
    if (disk->read(disk, crash_start * sectors, (u32)(sectors * crash_blocks), crash_buf))
        return;
    crash_waiting = true;
    kprintf("  " C_YELLOW "!!" C_RESET "  GS/OS 64 stopped last time: the report is kept in System/Logs\n");
}

char *log_crash_text(usize *room)
{
    *room = CRASH_BYTES - sizeof(struct gsfs_crash_head);
    return (char *)panic_buf + sizeof(struct gsfs_crash_head);
}

int log_crash_save(usize length)
{
    if (!crash_disk)
        return -1;
    struct gsfs_crash_head *h = (struct gsfs_crash_head *)panic_buf;
    const struct gsfs_crash_head *old = (const struct gsfs_crash_head *)crash_buf;
    u32 count = crash_waiting ? old->count : 0;
    memcpy(h->magic, GSFS_CRASH_MAGIC, 8);
    h->count = count + 1;
    h->length = (u32)length;
    h->time = hal_rtc_seconds();
    h->uptime_ms = timer_ms();
    memset(h->reserved, 0, sizeof(h->reserved));
    u64 sectors = GSFS_BLOCK_SIZE / SECTOR_SIZE;
    usize bytes = sizeof(*h) + length;
    u64 blocks = (bytes + GSFS_BLOCK_SIZE - 1) / GSFS_BLOCK_SIZE;
    return virtio_blk_panic_write(crash_start * sectors, (u32)(blocks * sectors), panic_buf);
}

/* GS_LOG_TAKE: logkeeper has saved it. Clear the mark on the disk. */
static i64 crash_take(void)
{
    i64 result = GS_OK;
    files_lock();
    if (crash_waiting) {
        /* Clear the disk mark without changing the in-memory report.
         * A concurrent reader can still finish copying that report. */
        u8 mark[SECTOR_SIZE] __attribute__((aligned(16)));
        memcpy(mark, crash_buf, sizeof(mark));
        struct gsfs_crash_head *h = (struct gsfs_crash_head *)mark;
        memset(h->magic, 0, sizeof(h->magic));
        h->count = 0;
        u64 sectors = GSFS_BLOCK_SIZE / SECTOR_SIZE;
        if (crash_disk->write(crash_disk, crash_start * sectors, 1, mark))
            result = GS_ERR_IO;
        else
            crash_waiting = false;
    }
    files_unlock();
    return result;
}

/* ---- GS_CALL_LOG ---- */

usize log_clean(char *text, usize len)
{
    usize n = 0;
    for (usize i = 0; i < len; i++) {
        u8 c = (u8)text[i];
        if (c == 0)
            break;
        if (c == '\n' || c == '\r' || c == '\t')
            c = ' ';
        if (c < 0x20 || c == 0x7f)
            continue;                     /* no escape codes in the log */
        text[n++] = (char)c;
    }
    while (n && text[n - 1] == ' ')
        n--;
    return n;
}

static i64 log_write(struct process *p, u64 text_u, u64 len, u64 kind)
{
    char text[GS_LOG_TEXT_MAX];
    if (len > sizeof(text))
        len = sizeof(text);
    if (copy_from_user(p, text, text_u, len))
        return GS_ERR_BAD_ADDRESS;
    {   /* TEMP: [closetrace] lines go to serial too */
        static const char tag[] = "[closetrace]";
        bool hit = len >= sizeof(tag) - 1;
        for (usize i = 0; hit && i < sizeof(tag) - 1; i++)
            hit = text[i] == tag[i];
        if (hit) {
            char line[GS_LOG_TEXT_MAX + 1];
            for (usize i = 0; i < len; i++)
                line[i] = text[i];
            line[len] = '\0';
            kprintf("%s\n", line);
        }
    }
    usize n = log_clean(text, len);
    if (!n)
        return GS_OK;
    struct task *t = task_current();
    log_add(kind == GS_LOG_WARNING ? GS_LOG_WARNING : GS_LOG_INFO,
            is_system(p) ? 0 : GS_LOG_APP, t->id, t->name, text, n);
    return GS_OK;
}

/* Copy whole records numbered `from` on into the program's buffer. One
 * record at a time, with interrupts off only while it's taken from the
 * ring, so new lines may arrive meanwhile. */
static i64 log_read(struct process *p, u64 buf, u64 size, u64 from)
{
    if (!user_range_ok(p, buf, size, true))
        return GS_ERR_BAD_ADDRESS;
    u64 given = 0, want = from;
    usize at = 0;
    u64 at_number = 0;            /* the record at `at`, 0 when not known */
    for (;;) {
        u64 rec[LINE_MAX / 8];
        struct gs_log_line *r = (struct gs_log_line *)rec;
        u64 irq = irq_save();
        if (want < oldest_number)
            want = oldest_number;
        if (want >= next_number) {
            irq_restore(irq);
            break;
        }
        if (at_number != want || want < oldest_number) {
            at = oldest;                  /* walk from the oldest */
            for (u64 n = oldest_number; n < want; n++) {
                struct gs_log_line h;
                ring_get(at, &h, HEAD);
                at = (at + h.size) % GS_LOG_RING;
            }
        }
        ring_get(at, r, HEAD);
        if (given + r->size > size) {
            irq_restore(irq);
            break;
        }
        ring_get(at + HEAD, r->text, r->size - HEAD);
        irq_restore(irq);
        if (copy_to_user(p, buf + given, r, r->size))
            return GS_ERR_BAD_ADDRESS;
        given += r->size;
        want = r->number + 1;
        at = (at + r->size) % GS_LOG_RING;
        at_number = want;
    }
    return (i64)given;
}

static i64 crash_read(struct process *p, u64 buf, u64 size)
{
    if (!crash_waiting)
        return 0;
    const struct gsfs_crash_head *h = (const struct gsfs_crash_head *)crash_buf;
    u64 n = sizeof(*h) + h->length;
    if (n > size)
        n = size;
    if (copy_to_user(p, buf, crash_buf, n))
        return GS_ERR_BAD_ADDRESS;
    return (i64)n;
}

i64 log_call(struct process *p, u64 op, u64 a1, u64 a2, u64 a3)
{
    switch (op) {
    case GS_LOG_WRITE:
        return log_write(p, a1, a2, a3);
    case GS_LOG_READ:
        if (!is_admin(p))                 /* the system counts as admin */
            return GS_ERR_DENIED;
        return log_read(p, a1, a2, a3);
    case GS_LOG_CRASH:
        if (!is_admin(p))
            return GS_ERR_DENIED;
        return crash_read(p, a1, a2);
    case GS_LOG_TAKE:
        if (!is_system(p))
            return GS_ERR_DENIED;
        return crash_take();
    case GS_LOG_STOPS:
        if (!is_system(p))
            return GS_ERR_DENIED;
        return stops_read(p, a1, a2, a3);
    case GS_LOG_STOPS_BELL:
        if (!is_system(p))
            return GS_ERR_DENIED;
        return stops_bell(task_current(), (i64)a1);
    case GS_LOG_CRASH_TEST:
        if (!is_system(p))
            return GS_ERR_DENIED;
        kprintf(C_RED "  Stopping on purpose: GS_LOG_CRASH_TEST" C_RESET "\n");
        /* A real kernel fault, so the whole path is tested: reading an
         * address nothing is mapped at is a data abort from EL1. (Not 0:
         * the kernel's map covers the board's flash there.) */
        (void)a1;
        return (i64)*(volatile u64 *)0x0000dead00000000ull;
    }
    return GS_ERR_BAD_CALL;
}
