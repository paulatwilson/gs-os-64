/* GS/OS 64 console: the keyboard and screen that programs share.
 *
 * There are several consoles (GS_CONSOLES). Console 0 is the system's,
 * where init and login live; each shell gets one of the others. Only
 * the front console is on screen, a bit like the Linux text consoles.
 *
 *   - Keys are collected 100 times a second into the front console's
 *     buffer, so type-ahead stays with the shell it was typed into.
 *   - Every console keeps a record of what was printed on it (the last
 *     HISTORY bytes). Programs on a console that isn't in front keep
 *     running: their output goes into the record. Bringing a console to
 *     the front clears the screen and plays its record back. Clearing
 *     the screen (ESC [ 2 J) starts the record afresh, so what was
 *     cleared away never comes back (login clears console 0 at logout).
 *   - Some keys never reach programs:
 *       Ctrl-T  the task menu (wakes whoever waits for it)
 *       Ctrl-N  the next shell (Ctrl-Tab once the Pi keyboard driver exists)
 *       Ctrl-E  a new shell (login is told, and starts one)
 *   - One program can "grab" the screen (the task menu does): until it
 *     lets go, it gets the keys and other programs wait to print on the
 *     front console. What it draws isn't recorded.
 *   - One program on each console can be "full-screen" (an editor, say).
 *     What it draws isn't recorded either; when its console comes back
 *     to the front it's sent GS_KEY_REDRAW and draws itself again. Other
 *     programs on that console are recorded but not shown, so they don't
 *     scribble over it; they appear when it leaves full-screen and the
 *     console is redrawn from its record.
 *   - The screen's size is asked of the terminal on the other end of the
 *     serial line, which answers as if keys were typed (see
 *     size_query). On the Pi the screen driver will simply know it.
 *   - On the desktop a shell console can have a window of its own (GS/Term
 *     in a window, desktop-spec piece 4 step 7): its own size, and its own
 *     copy of everything printed on it, so every window keeps up at once,
 *     in front or not. See "Windows" below. */

#include "console.h"
#include "gs_api.h"
#include "hal.h"
#include "sched.h"
#include "process.h"
#include "arch.h"
#include "kernel.h"
#include "format.h"
#include <stdarg.h>

#define RING     512
#define HISTORY  16384

struct console {
    bool open;
    gs_id owner;                       /* the person using it (real uid) */
    u8 in[RING];
    u32 head, tail;
    u8 out[HISTORY];
    u32 out_next;                      /* where the next byte goes */
    bool out_full;                     /* has it gone all the way round? */
    u8 clear_seen;                     /* how much of CLEAR_CODE we've just seen */
    int full_screen;                   /* task id drawing the whole screen, 0 = none */
    int key_watcher;                   /* rung when a key comes (GS_CONSOLE_KEY_BELL), 0 = none */
    u32 key_bell;
    /* Its window (see "Windows"): */
    int win_owner;                     /* the GS/Term drawing it, 0 = none */
    int win_rows, win_cols;
    u32 win_head, win_tail;            /* into win_copy[console] */
    bool win_lost;                     /* the copy filled up */
    bool win_replay;                   /* start the copy again from the record */
};

static struct console cons[GS_CONSOLES];
static volatile int front;             /* the console on screen */
static volatile int focus;             /* task id holding the screen, 0 = none */
static volatile u64 hotkey_count;
static volatile int hotkey_from;       /* GS_HOTKEY_...: where the last Ctrl-T came from */
static volatile bool redraw_wanted;    /* front changed; the console task redraws */
static volatile bool redrawing;
static volatile int shell_requests;    /* new shells asked for, for login */

/* The screen's size, and a size question waiting for the terminal's answer. */
static volatile int screen_rows = 24, screen_cols = 80;
static volatile bool size_asking, size_answered;
static u8 size_reply[16];              /* the answer so far: ESC [ rows ; cols R */
static u32 size_reply_len;
static int size_unanswered;            /* questions in a row with no answer */

/* The mirror: one system program (GS/Term) may get a copy of every byte
 * sent to the screen, to draw the text on the graphics screen. If it
 * falls behind and the copy fills up, the rest is dropped and the front
 * console is redrawn once it catches up, so its screen comes right. */
#define MIRROR   16384
static u8 mirror[MIRROR];
static u32 mirror_head, mirror_tail;
static volatile int mirror_owner;      /* task id, 0 = none */
static bool mirror_lost;
/* GS/Term runs as the person (question 89): login names it as the
 * terminal (GS_CONSOLE_TERMINAL), and then it gets only what the
 * person's own consoles show, never console 0's (the system's). */
static bool mirror_person;
static gs_id mirror_uid;
static volatile bool size_fixed;       /* GS/Term has said the size */

/* Windows. GS/Term may give a shell console a window of its own
 * (GS_CONSOLE_SET_SIZE naming the console). It runs as the person the
 * console belongs to (desktop-spec, question 89), so these calls are
 * allowed for the system and for the console's owner, and only the
 * program holding the window may read its copy or type into it. From then on that
 * console has its own size, and everything printed on it is copied for
 * that program alone (GS_CONSOLE_MIRROR naming it), in front or not;
 * nothing waits for the front. Keys are typed into it by name
 * (GS_CONSOLE_TYPE naming it). The copy starts with the console's
 * record, and starts again from it if it ever fills up. */
#define WIN_COPY 32768                 /* room for a whole record and more */
static u8 win_copy[GS_CONSOLES][WIN_COPY];

static bool windowed(int c)            /* interrupts off */
{
    return c > 0 && c < GS_CONSOLES && cons[c].win_owner != 0;
}

static void win_put(struct console *k, int c, u8 ch)   /* interrupts off */
{
    if (k->win_lost || k->win_replay)
        return;
    u32 next = (k->win_head + 1) % WIN_COPY;
    if (next == k->win_tail) {
        k->win_lost = true;
        return;
    }
    win_copy[c][k->win_head] = ch;
    k->win_head = next;
}

static void win_puts(struct console *k, int c, const u8 *buf, u64 n)
{
    for (u64 i = 0; i < n; i++) {
        if (buf[i] == '\n')
            win_put(k, c, '\r');      /* as the serial line sends it */
        win_put(k, c, buf[i]);
    }
}

/* The serial line can be quiet (Paul's choice, 5 Dec 2026): while GS/OS is
 * on the screen, the serial line shows no login and no copy of the
 * session; the consoles still go to GS/Term through the mirror. Return
 * typed on the serial line brings it back (GS_CONSOLE_QUIET, _LOUD).
 * The kernel's own messages (kprintf) always go to it. */
static volatile bool serial_quiet;

/* ---- Small helpers ---- */

/* Every byte for the screen goes through here (interrupts off). */
static void put(char ch)
{
    if (!serial_quiet)
        hal_console_putc(ch);
    if (!mirror_owner || mirror_lost)
        return;
    if (mirror_person && !(front > 0 && cons[front].open && gs_id_same(&cons[front].owner, &mirror_uid)))
        return;                        /* not the person's console */
    u32 next = (mirror_head + 1) % MIRROR;
    if (next == mirror_tail) {
        mirror_lost = true;
        return;
    }
    if (ch == '\n') {                  /* the serial line sends \r\n: so do we */
        mirror[mirror_head] = '\r';
        mirror_head = next;
        next = (mirror_head + 1) % MIRROR;
        if (next == mirror_tail) {
            mirror_lost = true;
            return;
        }
    }
    mirror[mirror_head] = (u8)ch;
    mirror_head = next;
}

/* The caller's console, or -1 for a program launched on the desktop,
 * which has none (GS_CONSOLE_DESKTOP). */
static int my_console(void)
{
    struct process *p = task_current()->proc;
    int c = p ? p->console : 0;
    return c >= 0 && c < GS_CONSOLES ? c : -1;
}

static bool focus_held(void)
{
    int f = focus;
    if (f && !task_alive(f)) {        /* the holder has gone: let go for it */
        focus = 0;
        return false;
    }
    return f != 0;
}

static bool focus_mine(void)
{
    return focus_held() && focus == task_current()->id;
}

static int open_count(void)
{
    int n = 0;
    for (int i = 1; i < GS_CONSOLES; i++)
        n += cons[i].open;
    return n;
}

/* The next open shell console after `from`, round the loop (interrupts off). */
static int next_open(int from)
{
    for (int k = 1; k < GS_CONSOLES; k++) {
        int c = (from + k) % GS_CONSOLES;
        if (c && cons[c].open)
            return c;
    }
    return -1;
}

static void set_front(int c)          /* interrupts off */
{
    if (c != front) {
        front = c;
        redraw_wanted = true;
    }
}

static bool request_shell(void)       /* interrupts off */
{
    if (open_count() == 0)            /* no one is logged in */
        return false;
    if (open_count() + shell_requests >= GS_CONSOLES - 1)
        return false;
    shell_requests++;
    return true;
}

/* ---- Keys ---- */

static void deliver_to(int to, int c)  /* interrupts off */
{
    struct console *k = &cons[to];
    u32 next = (k->head + 1) % RING;
    if (next != k->tail) {
        k->in[k->head] = (u8)c;
        k->head = next;
    }
    if (k->key_watcher)
        task_ring(k->key_watcher, k->key_bell);
}

static void deliver(int c)             /* interrupts off */
{
    deliver_to(front, c);
}

/* While a size question is out, watch the keys for the terminal's answer,
 * ESC [ rows ; cols R. Returns true if `c` was part of it. Anything else
 * (real keys typed at the same moment) is passed on as normal. */
static bool size_reply_take(int c)    /* interrupts off */
{
    u32 n = size_reply_len;
    bool fits = (n == 0) ? c == 0x1b
              : (n == 1) ? c == '['
              : (c >= '0' && c <= '9') || c == ';' || c == 'R';
    if (!fits || n == sizeof(size_reply)) {
        for (u32 i = 0; i < n; i++)
            deliver(size_reply[i]);
        size_reply_len = 0;
        return n > 0 && c == 0x1b ? size_reply_take(c) : false;
    }
    size_reply[size_reply_len++] = (u8)c;
    if (c != 'R')
        return true;

    /* The whole answer: read the two numbers. */
    int rows = 0, cols = 0, *num = &rows;
    for (u32 i = 2; i < size_reply_len - 1; i++) {
        if (size_reply[i] == ';')
            num = &cols;
        else
            *num = *num * 10 + (size_reply[i] - '0');
    }
    size_reply_len = 0;
    if (rows >= 2 && rows < 1000 && cols >= 10 && cols < 1000) {
        screen_rows = rows;
        screen_cols = cols;
    }
    size_asking = false;
    size_answered = true;
    return true;
}

/* One key byte, from the serial line or typed by the window server:
 * the system's own keys (Ctrl-T, Ctrl-N, Ctrl-E) are acted on, the rest
 * go to the front console. `from`: GS_HOTKEY_SERIAL or _SCREEN, so the
 * task menu knows where to show itself. Interrupts off. */
static void key_byte(int c, int from)
{
    if (c == GS_KEY_TASK_MENU) {
        hotkey_from = from;
        hotkey_count++;
        return;
    }
    if (c == GS_KEY_NEXT_SHELL || c == GS_KEY_NEW_SHELL) {
        if (!focus_held()) {          /* not while the task menu is up */
            if (c == GS_KEY_NEXT_SHELL) {
                int n = next_open(front);
                if (n > 0)
                    set_front(n);
            } else {
                request_shell();
            }
        }
        return;
    }
    deliver(c);
}

/* The serial line talks again, showing the front console as it stands.
 * Interrupts off. */
static void serial_loud(void)
{
    serial_quiet = false;
    redraw_wanted = true;
}

/* From the heartbeat: move waiting keys into the front console's buffer. */
void console_poll(void)
{
    int c;
    while ((c = hal_console_getc()) >= 0) {
        if (serial_quiet) {               /* only Return, to bring it back */
            if (c == '\r' || c == '\n')
                serial_loud();
            continue;
        }
        if (size_asking && size_reply_take(c))
            continue;
        key_byte(c, GS_HOTKEY_SERIAL);
    }
}

/* Which console's keys may this task read just now? -1 = none yet. */
static int key_source(void)
{
    if (focus_mine())
        return front;
    int c = my_console();
    if (c < 0)                        /* on the desktop: never any keys */
        return -1;
    if (c == front && focus_held())   /* the task menu has the keys */
        return -1;
    return c;
}

static int take(int c, u8 *out)
{
    u64 flags = irq_save();
    int got = 0;
    struct console *k = &cons[c];
    if (k->head != k->tail) {
        *out = k->in[k->tail];
        k->tail = (k->tail + 1) % RING;
        got = 1;
    }
    irq_restore(flags);
    return got;
}

i64 console_read(u8 *buf, u64 len)
{
    if (!len)
        return 0;
    int c;
    for (;;) {
        if (task_stopping())
            return GS_ERR_NO_TASK;
        if ((c = key_source()) >= 0 && take(c, &buf[0]))
            break;
        task_sleep(10);
    }
    u64 n = 1;
    while (n < len && take(c, &buf[n]))
        n++;
    return (i64)n;
}

int console_read_key(u64 timeout_ms)
{
    u64 waited = 0;
    for (;;) {
        u8 ch;
        int c;
        if (task_stopping())
            return GS_ERR_NO_TASK;
        if (process_quit_asked())
            return GS_ERR_QUIT;          /* until the program replies */
        if ((c = key_source()) >= 0 && take(c, &ch))
            return ch;
        if (waited >= timeout_ms)
            return GS_ERR_NO_KEY;        /* not 0: Ctrl-Space sends a 0 byte */
        task_sleep(10);
        waited += 10;
    }
}

/* ---- Output ---- */

/* "Clear the screen". It may arrive split across writes, so each
 * console remembers how much of it has just gone past. */
static const u8 CLEAR_CODE[] = { 0x1b, '[', '2', 'J' };

static void record(struct console *k, const u8 *buf, u64 n)
{
    for (u64 i = 0; i < n; i++) {
        k->out[k->out_next++] = buf[i];
        if (k->out_next == HISTORY) {
            k->out_next = 0;
            k->out_full = true;
        }
        if (buf[i] == CLEAR_CODE[k->clear_seen])
            k->clear_seen++;
        else
            k->clear_seen = buf[i] == CLEAR_CODE[0] ? 1 : 0;
        if (k->clear_seen == sizeof(CLEAR_CODE)) {
            k->out_next = 0;            /* the screen is clear: so is the record */
            k->out_full = false;
            k->clear_seen = 0;
        }
    }
}

i64 console_write(const u8 *buf, u64 len)
{
    u8 chunk[256];
    int c = my_console();
    if (c < 0)                        /* on the desktop: it goes nowhere */
        return (i64)len;
    for (u64 done = 0; done < len;) {
        u64 n = len - done > sizeof(chunk) ? sizeof(chunk) : len - done;
        for (u64 i = 0; i < n; i++)
            chunk[i] = buf[done + i];
        for (;;) {
            if (task_stopping())
                return GS_ERR_NO_TASK;
            u64 flags = irq_save();
            if (focus_mine()) {                     /* the task menu: screen only */
                for (u64 i = 0; i < n; i++)
                    put((char)chunk[i]);
                irq_restore(flags);
                break;
            }
            struct console *k = &cons[c];
            bool drawer = k->full_screen && k->full_screen == task_current()->id;
            if (windowed(c)) {                      /* its own window: never waits */
                if (!drawer)
                    record(k, chunk, n);
                if (!k->full_screen || drawer)
                    win_puts(k, c, chunk, n);
                if (c == front && !serial_quiet && !focus_held() && !redrawing && !redraw_wanted &&
                    (!k->full_screen || drawer))
                    for (u64 i = 0; i < n; i++)
                        hal_console_putc((char)chunk[i]);
                irq_restore(flags);
                break;
            }
            bool on_screen = c == front;
            if (on_screen && (focus_held() || redrawing || redraw_wanted)) {
                irq_restore(flags);                 /* wait our turn */
                task_sleep(20);
                continue;
            }
            /* A full-screen program's drawing isn't recorded: it draws
             * again when asked. Others' output is recorded but kept off
             * the screen while it's covered. */
            if ((c == 0 || k->open) && !drawer)     /* a closed console: nowhere to go */
                record(k, chunk, n);
            if (k->full_screen && !drawer)
                on_screen = false;
            if (on_screen)
                for (u64 i = 0; i < n; i++)
                    put((char)chunk[i]);
            irq_restore(flags);
            break;
        }
        done += n;
    }
    return (i64)len;
}

/* A message from the system about the current program, such as why it
 * was stopped. It goes into the program's console record, so it is
 * still there after a redraw, and on screen only if that console is in
 * front. Safe to call from an exception: it never waits. */
struct note_buf { char text[200]; u32 len; };

static void note_put(char ch, void *ctx)
{
    struct note_buf *b = ctx;
    if (b->len < sizeof(b->text))
        b->text[b->len++] = ch;
}

void console_note(const char *fmt, ...)
{
    struct note_buf b = { .len = 0 };
    va_list ap;
    va_start(ap, fmt);
    vformat(note_put, &b, fmt, ap);
    va_end(ap);

    int c = my_console();
    if (c < 0)
        return;
    u64 flags = irq_save();
    struct console *k = &cons[c];
    if (c == 0 || k->open)
        record(k, (const u8 *)b.text, b.len);
    if (windowed(c))
        win_puts(k, c, (const u8 *)b.text, b.len);
    else if (c == front && !focus_held())
        for (u32 i = 0; i < b.len; i++)
            put(b.text[i]);
    if (serial_quiet)                  /* a quiet serial line still hears about trouble */
        for (u32 i = 0; i < b.len; i++) {
            if (b.text[i] == '\n')
                hal_console_putc('\r');
            hal_console_putc(b.text[i]);
        }
    irq_restore(flags);
}

/* Clears the screen and plays back the front console's record. */
static void redraw(void)
{
    u64 flags = irq_save();
    if (!redraw_wanted || focus_held()) {
        irq_restore(flags);
        return;
    }
    redraw_wanted = false;
    redrawing = true;
    struct console *k = &cons[front];
    irq_restore(flags);

    /* Leave any full-screen mode, reset colours, show the cursor, turn
     * line wrapping back on (the Toolbox turns it off), clear. */
    static const char reset[] = "\x1b[?1049l\x1b[0m\x1b[?25h\x1b[?7h\x1b[2J\x1b[H";
    for (const char *s = reset; *s; s++)
        put(*s);

    /* A full-screen program draws itself: ask it to (unless it's in a
     * window, which is drawn already; the serial line just shows less). */
    flags = irq_save();
    if (k->full_screen && windowed(front)) {
        redrawing = false;
        irq_restore(flags);
        return;
    }
    if (k->full_screen) {
        u32 next = (k->head + 1) % RING;
        if (next != k->tail) {
            k->in[k->head] = GS_KEY_REDRAW;
            k->head = next;
        }
        redrawing = false;
        irq_restore(flags);
        return;
    }
    irq_restore(flags);

    /* Writers to the front console wait while we're redrawing, so the
     * record can't change under us. When it has gone round, start
     * after the oldest line break, so we never begin halfway through a
     * colour code. */
    u32 start = 0, count = k->out_next;
    if (k->out_full) {
        start = k->out_next;
        count = HISTORY;
        for (u32 i = 0; i < HISTORY; i++) {
            u8 ch = k->out[(start + i) % HISTORY];
            if (ch == '\n') {
                start = (start + i + 1) % HISTORY;
                count = HISTORY - i - 1;
                break;
            }
        }
    }
    for (u32 i = 0; i < count; i++)
        put((char)k->out[(start + i) % HISTORY]);

    redrawing = false;
}

/* A system task that does the redrawing, so the heartbeat never has to. */
static void console_task(void)
{
    for (;;) {
        if (redraw_wanted)
            redraw();
        task_sleep(10);
    }
}

void console_start(void)
{
    task_create("Console", console_task);
}

/* ---- The task menu's grab ---- */

int console_grab(void)
{
    u64 flags = irq_save();
    int me = task_current()->id;
    int ok = (focus == 0 || focus == me || !task_alive(focus));
    if (ok)
        focus = me;
    irq_restore(flags);
    return ok ? GS_OK : GS_ERR_DENIED;
}

void console_release(void)
{
    if (focus == task_current()->id)
        focus = 0;
}

/* A task has ended: let go of anything it held. */
void console_release_for(int id)
{
    u64 flags = irq_save();
    if (focus == id)
        focus = 0;
    if (mirror_owner == id) {
        mirror_owner = 0;
        mirror_person = false;
        size_fixed = false;
    }
    for (int c = 0; c < GS_CONSOLES; c++) {
        if (cons[c].key_watcher == id)
            cons[c].key_watcher = 0;
        if (cons[c].win_owner == id)
            cons[c].win_owner = 0;      /* back to an ordinary console */
        if (cons[c].full_screen == id) {
            cons[c].full_screen = 0;
            if (windowed(c))
                cons[c].win_replay = true;
            if (c == front)
                redraw_wanted = true;   /* put back what it covered */
        }
    }
    irq_restore(flags);
}

/* Asks the terminal how big it is: save the cursor, move it as far as it
 * will go, ask where it is, put it back. The answer arrives like typing
 * and is picked out by size_reply_take. */
static i64 size_query(void)
{
    int c = my_console();
    u64 wf = irq_save();
    if (windowed(c)) {                 /* its window's size: nothing to ask */
        i64 r = ((i64)cons[c].win_rows << 16) | cons[c].win_cols;
        irq_restore(wf);
        return r;
    }
    irq_restore(wf);
    bool may_ask = focus_mine() || (c == front && !focus_held() && !redrawing && !redraw_wanted);
    /* A terminal that hasn't answered twice won't: stop asking, so
     * programs don't wait each time. They get the size last known. */
    if (may_ask && !size_fixed && size_unanswered < 2) {
        static const char ask[] = "\x1b" "7" "\x1b[999;999H\x1b[6n\x1b" "8";
        u64 flags = irq_save();
        size_reply_len = 0;
        size_answered = false;
        size_asking = true;
        for (const char *s = ask; *s; s++)
            put(*s);
        irq_restore(flags);

        for (int waited = 0; waited < 300 && !size_answered; waited += 10)
            task_sleep(10);

        flags = irq_save();
        if (size_asking) {               /* no answer: give back anything held */
            for (u32 i = 0; i < size_reply_len; i++)
                deliver(size_reply[i]);
            size_reply_len = 0;
            size_asking = false;
            size_unanswered++;
        } else {
            size_unanswered = 0;
        }
        irq_restore(flags);
    }
    return ((i64)screen_rows << 16) | screen_cols;
}

int console_wait_hotkey(void)
{
    u64 seen = hotkey_count;
    while (hotkey_count == seen && !task_stopping())
        task_sleep(20);
    return hotkey_from;
}

/* Starts console c's window copy again: the reset the kernel's redraw
 * sends, then its record, or, for a full-screen program, a request to
 * draw itself. The copy is empty when this is called, and the record
 * fits in it. Interrupts off. */
static void win_restart(int c)
{
    struct console *k = &cons[c];
    static const char reset[] = "\x1b[?1049l\x1b[0m\x1b[?25h\x1b[?7h\x1b[2J\x1b[H";
    k->win_head = k->win_tail = 0;
    k->win_lost = k->win_replay = false;
    win_puts(k, c, (const u8 *)reset, sizeof(reset) - 1);
    if (k->full_screen) {
        deliver_to(c, GS_KEY_REDRAW);
        return;
    }
    u32 start = 0, count = k->out_next;
    if (k->out_full) {                 /* from after the oldest line break, as redraw does */
        start = k->out_next;
        count = HISTORY;
        for (u32 i = 0; i < HISTORY; i++) {
            if (k->out[(start + i) % HISTORY] == '\n') {
                start = (start + i + 1) % HISTORY;
                count = HISTORY - i - 1;
                break;
            }
        }
    }
    for (u32 i = 0; i < count; i++) {
        u8 ch = k->out[(start + i) % HISTORY];
        win_puts(k, c, &ch, 1);
    }
}

/* The console named in a call's top half (console + 1; 0: none). */
static int named_console(u64 arg2)
{
    return (int)(arg2 >> 32) - 1;
}

/* May p use console c's window calls? The system, or its owner. */
static bool owns_console(struct process *p, int c)
{
    return is_system(p) || (cons[c].open && gs_id_same(&cons[c].owner, &p->real_uid));
}

/* A terminal (a console's window, or the mirror's reader) ends with its
 * shells, so it isn't asked to quit (process.c, GS_QUIT_ASK). */
bool console_terminal(int task)
{
    if (!task)
        return false;
    if (mirror_owner == task)
        return true;
    for (int c = 1; c < GS_CONSOLES; c++)
        if (cons[c].open && cons[c].win_owner == task)
            return true;
    return false;
}

/* Reads console c's window copy for its owner (GS_CONSOLE_MIRROR). */
static i64 win_read(struct process *p, int c, u64 buf, u64 len)
{
    u8 chunk[256];
    u64 got = 0;
    int me = task_current()->id;
    while (got < len) {
        u64 n = 0;
        u64 flags = irq_save();
        struct console *k = &cons[c];
        if (!k->open || k->win_owner != me) {
            irq_restore(flags);
            return got ? (i64)got : GS_ERR_NOT_FOUND;
        }
        if (k->win_tail == k->win_head && (k->win_lost || k->win_replay))
            win_restart(c);            /* caught up: start again from the record */
        while (n < sizeof(chunk) && got + n < len && k->win_tail != k->win_head) {
            chunk[n++] = win_copy[c][k->win_tail];
            k->win_tail = (k->win_tail + 1) % WIN_COPY;
        }
        irq_restore(flags);
        if (!n)
            break;
        if (copy_to_user(p, buf + got, chunk, n))
            return GS_ERR_BAD_ADDRESS;
        got += n;
    }
    return (i64)got;
}

/* ---- Managing consoles (GS_CALL_CONSOLE) ---- */

static bool valid(u64 c)
{
    return c < GS_CONSOLES;
}

/* Stops every program on console `c`, except the one asking. */
static void stop_programs_on(int c)
{
    struct task list[MAX_TASKS];
    int n = task_list(list, MAX_TASKS);
    int me = task_current()->id;
    for (int i = 0; i < n; i++) {
        if (list[i].id == me || list[i].state == TASK_DONE)
            continue;
        u64 flags = irq_save();
        struct task *t = task_find(list[i].id);
        if (t && t->proc && t->proc->console == c)
            t->stop = true;
        irq_restore(flags);
    }
}

i64 console_call(struct process *p, u64 op, u64 arg, u64 arg2)
{
    bool system = p && is_system(p);
    i64 r = GS_OK;
    u64 flags;

    switch (op) {
    case GS_CONSOLE_GRAB:
        return console_grab();
    case GS_CONSOLE_RELEASE:
        console_release();
        return GS_OK;

    case GS_CONSOLE_STATUS: {
        flags = irq_save();
        u64 bits = 0;
        for (int i = 0; i < GS_CONSOLES; i++)
            if (i == 0 || cons[i].open)
                bits |= 1UL << i;
        int mine = my_console();
        r = (i64)(bits | ((u64)front << 8) | ((u64)(mine < 0 ? GS_CONSOLE_DESKTOP : mine) << 16));
        irq_restore(flags);
        return r;
    }

    case GS_CONSOLE_SWITCH:
        if (!valid(arg) || arg == 0)
            return GS_ERR_NOT_FOUND;
        flags = irq_save();
        if (!cons[arg].open)
            r = GS_ERR_NOT_FOUND;
        else if (!is_admin(p) && !gs_id_same(&cons[arg].owner, &p->real_uid))
            r = GS_ERR_DENIED;
        else
            set_front((int)arg);
        irq_restore(flags);
        return r;

    case GS_CONSOLE_REQUEST:
        flags = irq_save();
        if (open_count() == 0)
            r = GS_ERR_NOT_FOUND;
        else if (!is_admin(p) && !gs_id_same(&cons[front].owner, &p->real_uid))
            r = GS_ERR_DENIED;
        else if (!request_shell())
            r = GS_ERR_TOO_MANY;
        irq_restore(flags);
        return r;

    case GS_CONSOLE_REQUESTS:
        if (!system)
            return GS_ERR_DENIED;
        flags = irq_save();
        r = shell_requests;
        shell_requests = 0;
        irq_restore(flags);
        return r;

    case GS_CONSOLE_NEW: {
        if (!system)
            return GS_ERR_DENIED;
        gs_id person;
        if (copy_from_user(p, &person, arg, sizeof(person)))
            return GS_ERR_BAD_ADDRESS;
        flags = irq_save();
        r = GS_ERR_TOO_MANY;
        for (int i = 1; i < GS_CONSOLES; i++) {
            struct console *k = &cons[i];
            if (!k->open) {
                k->open = true;
                k->owner = person;
                k->head = k->tail = 0;
                k->out_next = 0;
                k->out_full = false;
                k->clear_seen = 0;
                k->full_screen = 0;
                k->win_owner = 0;
                r = i;
                break;
            }
        }
        irq_restore(flags);
        return r;
    }

    case GS_CONSOLE_CLOSE:
        if (!valid(arg) || arg == 0)
            return GS_ERR_NOT_FOUND;
        /* The system (login), or the person's program holding the
         * console's window: GS/Term closing a window closes its shell
         * (desktop-spec, "Stage 8", question 107). */
        if (!system && !(owns_console(p, (int)arg) && cons[arg].win_owner == task_current()->id))
            return GS_ERR_DENIED;
        stop_programs_on((int)arg);
        flags = irq_save();
        cons[arg].open = false;
        cons[arg].win_owner = 0;
        if (front == (int)arg) {
            int n = next_open((int)arg);
            set_front(n > 0 ? n : 0);
        }
        irq_restore(flags);
        return GS_OK;

    case GS_CONSOLE_FULL_SCREEN: {
        int c = my_console(), me = task_current()->id;
        if (c < 0)
            return GS_ERR_DENIED;           /* no console to fill */
        flags = irq_save();
        struct console *k = &cons[c];
        if (arg) {
            if (k->full_screen && k->full_screen != me && task_alive(k->full_screen))
                r = GS_ERR_DENIED;          /* someone else is drawing there */
            else
                k->full_screen = me;
        } else if (k->full_screen == me) {
            k->full_screen = 0;
            if (windowed(c))
                k->win_replay = true;       /* its window too */
            if (c == front)
                redraw_wanted = true;       /* put back what it covered */
        }
        irq_restore(flags);
        return r;
    }

    case GS_CONSOLE_SIZE:
        return size_query();

    case GS_CONSOLE_MIRROR: {         /* (buffer, length) -> bytes */
        if (arg2 >> 32) {             /* (buffer, length | (console + 1) << 32): its window's copy */
            int c = named_console(arg2);
            if (c <= 0 || c >= GS_CONSOLES)
                return GS_ERR_NOT_FOUND;
            if (!owns_console(p, c))
                return GS_ERR_DENIED;
            return win_read(p, c, arg, arg2 & 0xffffffffu);
        }
        int me = task_current()->id;
        if (!system && mirror_owner != me)
            return GS_ERR_DENIED;           /* only the terminal login named */
        u8 chunk[256];
        u64 got = 0;
        flags = irq_save();
        if (mirror_owner != me) {
            if (mirror_owner && task_alive(mirror_owner)) {
                irq_restore(flags);
                return GS_ERR_BUSY;
            }
            mirror_owner = me;          /* new: start with a full redraw */
            mirror_head = mirror_tail = 0;
            mirror_lost = false;
            redraw_wanted = true;
        }
        irq_restore(flags);
        while (got < arg2) {
            u64 n = 0;
            flags = irq_save();
            while (n < sizeof(chunk) && got + n < arg2 && mirror_tail != mirror_head) {
                chunk[n++] = mirror[mirror_tail];
                mirror_tail = (mirror_tail + 1) % MIRROR;
            }
            if (mirror_tail == mirror_head && mirror_lost) {
                mirror_lost = false;    /* caught up: put the screen right */
                redraw_wanted = true;
            }
            irq_restore(flags);
            if (!n)
                break;
            if (copy_to_user(p, arg + got, chunk, n))
                return GS_ERR_BAD_ADDRESS;
            got += n;
        }
        return (i64)got;
    }

    case GS_CONSOLE_SET_SIZE:         /* (rows << 16 | columns), 0 = ask again */
        if (arg2 >> 32) {             /* (size, (console + 1) << 32): its window; 0 = no window */
            int c = named_console(arg2), me = task_current()->id;
            u32 rows = GS_SIZE_ROWS(arg), cols = GS_SIZE_COLUMNS(arg);
            if (c <= 0 || c >= GS_CONSOLES)
                return GS_ERR_NOT_FOUND;
            if (!owns_console(p, c))
                return GS_ERR_DENIED;
            if (arg && (rows < 2 || rows >= 1000 || cols < 10 || cols >= 1000))
                return GS_ERR_BAD_CALL;
            flags = irq_save();
            struct console *k = &cons[c];
            if (!k->open) {
                r = GS_ERR_NOT_FOUND;
            } else if (k->win_owner && k->win_owner != me && task_alive(k->win_owner)) {
                r = GS_ERR_BUSY;                /* another window has it */
            } else if (!arg) {
                if (k->win_owner == me) {
                    k->win_owner = 0;
                    if (c == front)
                        redraw_wanted = true;
                }
            } else {
                bool fresh = k->win_owner != me;
                bool changed = (int)rows != k->win_rows || (int)cols != k->win_cols;
                k->win_owner = me;
                k->win_rows = (int)rows;
                k->win_cols = (int)cols;
                if (fresh) {
                    k->win_head = k->win_tail = 0;
                    k->win_lost = false;
                    k->win_replay = true;       /* starts with the record (win_read) */
                } else if (changed && k->full_screen) {
                    deliver_to(c, GS_KEY_REDRAW);   /* a new size: draw again */
                }
            }
            irq_restore(flags);
            return r;
        }
        if (!system && mirror_owner != task_current()->id)
            return GS_ERR_DENIED;           /* the system, or the terminal */
        if (arg) {
            u32 rows = GS_SIZE_ROWS(arg), cols = GS_SIZE_COLUMNS(arg);
            if (rows < 2 || rows >= 1000 || cols < 10 || cols >= 1000)
                return GS_ERR_BAD_CALL;
            screen_rows = (int)rows;
            screen_cols = (int)cols;
        }
        size_fixed = arg != 0;
        size_unanswered = 0;
        return GS_OK;

    case GS_CONSOLE_TYPE: {           /* (buffer, length): keys from the keyboard */
        int to = named_console(arg2);   /* length | (console + 1) << 32: into that one */
        u64 len = arg2 & 0xffffffffu;
        if (len > 256)
            return GS_ERR_TOO_BIG;
        if (to >= 0 && (to == 0 || to >= GS_CONSOLES || !cons[to].open))
            return GS_ERR_NOT_FOUND;
        /* The front console's keys are the system's (the window server),
         * and the terminal's (CLI mode's GS/Term pasting, question 91)
         * while the front console is its person's; a window's, its
         * owner's program that holds the window. */
        if (!system && to < 0 &&
            !(mirror_person && mirror_owner == task_current()->id &&
              front > 0 && cons[front].open && gs_id_same(&cons[front].owner, &mirror_uid)))
            return GS_ERR_DENIED;
        if (!system && to >= 0 && (!owns_console(p, to) || cons[to].win_owner != task_current()->id))
            return GS_ERR_DENIED;
        u8 keys[256];
        if (copy_from_user(p, keys, arg, len))
            return GS_ERR_BAD_ADDRESS;
        flags = irq_save();
        for (u64 i = 0; i < len; i++) {
            if (to < 0)
                key_byte(keys[i], GS_HOTKEY_SCREEN);
            else if (keys[i] == GS_KEY_TASK_MENU) {
                hotkey_from = GS_HOTKEY_SCREEN;
                hotkey_count++;
            }
            else if (keys[i] == GS_KEY_NEW_SHELL)
                request_shell();
            else
                deliver_to(to, keys[i]);  /* Ctrl-N too: the window's program handles it */
        }
        irq_restore(flags);
        return GS_OK;
    }

    case GS_CONSOLE_QUIET: {          /* (note, length): say it on the serial line, then quiet */
        if (!system)
            return GS_ERR_DENIED;
        if (arg2 > 256)
            return GS_ERR_TOO_BIG;
        char note[256];
        if (arg2 && copy_from_user(p, note, arg, arg2))
            return GS_ERR_BAD_ADDRESS;
        flags = irq_save();
        bool was = serial_quiet;
        if (!was)
            for (u64 i = 0; i < arg2; i++) {
                if (note[i] == '\n')
                    hal_console_putc('\r');
                hal_console_putc(note[i]);
            }
        serial_quiet = true;
        irq_restore(flags);
        return was;
    }

    case GS_CONSOLE_LOUD: {           /* (): the serial line again, showing the front console */
        if (!system)
            return GS_ERR_DENIED;
        flags = irq_save();
        bool was = serial_quiet;
        if (was)
            serial_loud();
        irq_restore(flags);
        return was;
    }

    case GS_CONSOLE_KEY_BELL: {       /* (bell, or -1): ring it when a key comes on my console */
        int c = my_console();
        if ((i64)arg != -1 && arg > 31)
            return GS_ERR_BAD_CALL;
        if (c < 0)
            return GS_ERR_DENIED;
        flags = irq_save();
        struct console *k = &cons[c];
        if ((i64)arg == -1) {
            if (k->key_watcher == task_current()->id)
                k->key_watcher = 0;
        } else {
            k->key_watcher = task_current()->id;   /* one watcher a console: the newest */
            k->key_bell = GS_BELL(arg);
            if (k->head != k->tail)                /* keys already waiting: ring now */
                task_ring(k->key_watcher, k->key_bell);
        }
        irq_restore(flags);
        return GS_OK;
    }

    case GS_CONSOLE_TERMINAL: {       /* (task): login names CLI mode's GS/Term */
        if (!system)
            return GS_ERR_DENIED;
        struct task *t = task_find((int)arg);
        if (!t || !t->proc || !task_alive((int)arg))
            return GS_ERR_NO_TASK;
        flags = irq_save();
        if (mirror_owner && mirror_owner != (int)arg && task_alive(mirror_owner)) {
            r = GS_ERR_BUSY;
        } else {
            mirror_owner = (int)arg;
            mirror_person = !is_system(t->proc);
            mirror_uid = t->proc->real_uid;
            mirror_head = mirror_tail = 0;
            mirror_lost = false;
            redraw_wanted = true;           /* it starts with the front console drawn */
        }
        irq_restore(flags);
        return r;
    }

    case GS_CONSOLE_ATTACH:
        if (!system)
            return GS_ERR_DENIED;
        if (!valid(arg) || (arg && !cons[arg].open))
            return GS_ERR_NOT_FOUND;
        p->console = (int)arg;
        return GS_OK;
    }
    return GS_ERR_BAD_CALL;
}
