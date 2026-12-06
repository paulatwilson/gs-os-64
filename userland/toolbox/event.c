/* The Toolbox's Event Manager: the program's main loop asks it for the
 * next thing that happened.
 *
 * Before waiting, it paints anything that changed and sends it to the
 * screen, so a program never draws by hand. While waiting it watches
 * the keys and its timers. Redraws (Ctrl-L, or coming back to the front
 * after a shell switch, which the kernel sends as Ctrl-L too) are dealt
 * with here and never reach the program. */

#include "tb_private.h"
#include "settings.h"

static bool started, quitting;

/* Polite quit (GS_CALL_QUIT). `quit_given`: TB_EVENT_QUIT has been handed
 * out and the program hasn't called tb_cancel_quit, so the next
 * tb_next_event ends the loop. `quit_held`: the request came while an
 * alert or dialog was up; it's handed out once that closes. */
static bool quit_given, quit_held, listening;
static int modal_depth;
static bool needs_paint = true;
static tbx_painter painter;

/* Events waiting to be handed out (a resize, say), oldest first. */
#define QUEUE 16
static tb_event queue[QUEUE];
static int queue_head, queue_count;

static void push(const tb_event *e)
{
    if (queue_count < QUEUE) {
        queue[(queue_head + queue_count) % QUEUE] = *e;
        queue_count++;
    }
}

/* Something is being disposed: queued events that name it go. */
void tbe_forget(tb_window *w, tb_control *c, tb_text *t, tb_menu *m)
{
    int kept = 0;
    for (int i = 0; i < queue_count; i++) {
        tb_event *e = &queue[(queue_head + i) % QUEUE];
        if ((w && e->window == w) || (c && e->control == c) ||
            (t && e->text == t) || (m && e->menu == m))
            continue;
        queue[(queue_head + kept) % QUEUE] = *e;
        kept++;
    }
    queue_count = kept;
}

/* ---- Timers ---- */

#define TIMERS 16
static struct {
    int id;                 /* 0 = free */
    u64 due;                /* uptime in ms */
    u64 every;              /* 0 = once */
} timers[TIMERS];
static int next_timer_id = 1;

int tb_set_timer(u64 ms, bool repeat)
{
    for (int i = 0; i < TIMERS; i++) {
        if (!timers[i].id) {
            timers[i].id = next_timer_id++;
            timers[i].due = gs_uptime() + ms;
            timers[i].every = repeat ? (ms ? ms : 1) : 0;
            return timers[i].id;
        }
    }
    return 0;
}

void tb_stop_timer(int id)
{
    for (int i = 0; i < TIMERS; i++)
        if (timers[i].id == id && id)
            timers[i].id = 0;
}

/* The timer due soonest, or -1. */
static int soonest_timer(void)
{
    int best = -1;
    for (int i = 0; i < TIMERS; i++)
        if (timers[i].id && (best < 0 || timers[i].due < timers[best].due))
            best = i;
    return best;
}

/* ---- Painting ---- */

void tbx_set_painter(tbx_painter p)
{
    painter = p;
    needs_paint = true;
}

void tbx_invalidate(void)
{
    needs_paint = true;
}

void tbx_paint_and_send(void)
{
    if (tbx_graphics) {
        if (needs_paint) {
            needs_paint = false;
            tbg_paint_and_send();
        }
        return;
    }
    if (needs_paint) {
        needs_paint = false;
        if (painter)
            painter();                  /* the step 1 demo paints by hand */
        else
            tbw_paint();
    }
    tbx_flush();
}

/* Ctrl-L, or back to the front: send everything again, and check the
 * size, since the terminal may have been resized meanwhile. Alerts and
 * dialogs use this too, so a resize while one is up still reaches the
 * program afterwards. */
void tbe_redraw(void)
{
    if (tbx_screen_redraw()) {
        tb_event e = { .kind = TB_EVENT_RESIZE };
        tbx_size(&e.rows, &e.columns);
        push(&e);
    }
    needs_paint = true;
}

/* ---- The loop ---- */

static bool start(bool popup)
{
    if (started)
        return true;
    if (!tbx_screen_start(popup))
        return false;
    started = true;
    quitting = false;
    quit_given = quit_held = false;
    if (!popup)                       /* a pop-up's owner isn't asked */
        listening = gs_quit(GS_QUIT_LISTEN, 1) == GS_OK;
    needs_paint = true;
    return true;
}

bool tb_start(void)       { return start(false); }
bool tb_start_popup(void) { return start(true); }

/* ---- Reopening after a restart (tb_reopen_files) ---- */

#define REOPEN_MAX 32
static char *reopen[REOPEN_MAX];
static int reopen_count = -1;          /* -1: never said, so reopen with no files */

void tb_reopen_files(int count, const char *const *paths)
{
    for (int i = 0; i < reopen_count; i++)
        free(reopen[i]);
    reopen_count = 0;
    for (int i = 0; i < count && reopen_count < REOPEN_MAX; i++) {
        usize n = strlen(paths[i]) + 1;
        char *copy = malloc(n);
        if (copy) {
            memcpy(copy, paths[i], n);
            reopen[reopen_count++] = copy;
        }
    }
}

/* Writes this program into Home/Settings/Reopen.ini: "Program <tag>" is
 * how it was started, "Program <tag> file <n>" each file to give it.
 * Login reads them at the next desktop login and empties the file. The
 * tag is random: programs are asked to quit one at a time, and the
 * settings file keeps every copy's lines. */
static void remember_for_reopen(void)
{
    if (gs_argc < 1 || !gs_argv || !gs_argv[0])
        return;
    gs_settings *s = gs_settings_open("Reopen");
    if (!s)
        return;
    u32 tag = 0;
    gs_random(&tag, sizeof(tag));
    char name[GS_SETTINGS_MAX_NAME + 1];
    snprintf(name, sizeof(name), "Program %08x", tag);
    gs_settings_set_text(s, name, gs_argv[0]);
    int files = reopen_count >= 0 ? reopen_count : 0;
    for (int i = 0; i < files; i++) {
        char key[GS_SETTINGS_MAX_NAME + 1];
        snprintf(key, sizeof(key), "%s file %d", name, i + 1);
        gs_settings_set_text(s, key, reopen[i]);
    }
    gs_settings_save(s);
    gs_settings_close(s);
}

void tb_end(void)
{
    if (!started)
        return;
    /* Ending because the system asked (and nobody said Cancel): a
     * desktop program is opened again at the next login. A program that
     * was never told its files is given the ones it was started with. */
    if (quit_given && tbx_graphics && gs_on_desktop()) {
        if (reopen_count < 0)
            tb_reopen_files(gs_argc > 1 ? gs_argc - 1 : 0, (const char *const *)gs_argv + 1);
        remember_for_reopen();
    }
    tbx_screen_end();
    tbm_end();
    started = false;
    if (listening)
        gs_quit(GS_QUIT_LISTEN, 0);
    listening = false;
}

void tb_quit(void)
{
    quitting = true;
}

void tb_cancel_quit(void)
{
    if (quit_given || quit_held)
        gs_quit(GS_QUIT_REPLY, GS_QUIT_CANCELLED);
    quit_given = quit_held = false;
}

/* ---- Alerts and dialogs during a quit ----
 * While one is up, a person is involved, so the system is told "asking
 * the user" and waits as long as needed. When the last one closes, its
 * 5 seconds start again. A request that comes in meanwhile is held, and
 * handed out as TB_EVENT_QUIT afterwards. */

static int my_quit_state(void)
{
    i64 s = gs_quit(GS_QUIT_STATUS, 0);
    return s < 0 ? GS_QUIT_NONE : GS_QUIT_STATE(s);
}

void tbe_modal_start(void)
{
    if (modal_depth++ == 0 && listening && my_quit_state() == GS_QUIT_SEEN)
        gs_quit(GS_QUIT_REPLY, GS_QUIT_ASKING);
}

void tbe_modal_end(void)
{
    if (modal_depth == 0 || --modal_depth > 0 || !listening)
        return;
    if (my_quit_state() == GS_QUIT_ASKING)
        gs_quit(GS_QUIT_REPLY, GS_QUIT_SEEN);
    if (quit_held) {
        quit_held = false;
        tb_event e = { .kind = TB_EVENT_QUIT };
        push(&e);
    }
}

int tbx_plain_key(int key)
{
    if (!(key & TBX_COMMAND))
        return key;
    int letter = key & 0xff;
    if (letter < 'A' || letter > 'Z' || strchr("HIJM", letter))
        return 0;
    return letter - 'A' + 1;
}

void tbe_modal_wait(u64 wait, struct tbx_input *in)
{
    tbx_wait(wait, in);
    if (in->kind == TBX_KEY && (in->key & TBX_COMMAND)) {
        /* A dialog's fields take ^X ^C ^V and so on: the system key works too. */
        in->key = tbx_plain_key(in->key);
        if (!in->key)
            in->kind = TBX_NOTHING;
    }
    if (in->kind == TBX_QUIT) {
        gs_quit(GS_QUIT_REPLY, GS_QUIT_ASKING);
        quit_held = true;
        in->kind = TBX_NOTHING;
    }
}

void tb_screen_size(int *rows, int *columns)
{
    struct gs_screen_info s;
    if (tbx_graphics && gs_display_size(&s) == GS_OK && s.scale) {
        *rows = (int)(s.height / s.scale / 16);      /* the desktop, in cells */
        *columns = (int)(s.width / s.scale / 8);
        return;
    }
    tbx_size(rows, columns);
}

bool tb_has(int feature)
{
    (void)feature;
    return tbx_graphics;             /* text can't do any of them */
}

bool tb_next_event(tb_event *e, u64 timeout_ms)
{
    memset(e, 0, sizeof(*e));
    if (quit_given)                  /* asked to quit, and not cancelled */
        quitting = true;
    if (quitting || !started)
        return false;

    bool forever = timeout_ms == TB_FOREVER;
    u64 give_up = forever ? 0 : gs_uptime() + timeout_ms;

    for (;;) {
        if (queue_count) {
            *e = queue[queue_head];
            queue_head = (queue_head + 1) % QUEUE;
            queue_count--;
            if (e->kind == TB_EVENT_QUIT)
                quit_given = true;
            return true;
        }

        u64 now = gs_uptime();
        int t = soonest_timer();
        if (t >= 0 && timers[t].due <= now) {
            e->kind = TB_EVENT_TIMER;
            e->timer = timers[t].id;
            /* Timers are only checked here, between events, so while an
             * alert or dialog is up they wait, and any that went off are
             * handed over as soon as it closes, once each (Paul's
             * decision, 5 Dec 2026: don't lose ticks, but don't run the
             * program's code behind a dialog either). */
            if (timers[t].every) {
                timers[t].due += timers[t].every;
                if (timers[t].due <= now)    /* fell behind: don't fire in a burst */
                    timers[t].due = now + timers[t].every;
            } else {
                timers[t].id = 0;
            }
            return true;
        }
        tbx_paint_and_send();

        /* Wait for a key, but no longer than the next timer or the
         * time we were given. */
        u64 wait = forever ? TB_FOREVER : (give_up > now ? give_up - now : 0);
        if (t >= 0 && timers[t].due - now < wait)
            wait = timers[t].due - now;
        struct tbx_input in;
        tbx_wait(wait, &in);
        int key = in.key;

        if (in.kind == TBX_QUIT) {       /* the system asks politely */
            gs_quit(GS_QUIT_REPLY, GS_QUIT_SEEN);
            quit_given = true;
            e->kind = TB_EVENT_QUIT;
            return true;
        }
        if (in.kind == TBX_STOPPING) {   /* the system is stopping the program */
            quitting = true;
            e->kind = TB_EVENT_QUIT;
            return true;
        }
        if (in.kind == TBX_NOTHING) {    /* nothing in time */
            if (!forever && gs_uptime() >= give_up)
                return true;             /* TB_EVENT_NONE */
            continue;
        }
        if (in.kind == TBX_REDRAW) {
            tbe_redraw();
            continue;
        }
        /* Graphics: the window server's news. */
        if (in.kind == TBX_CLOSE) {      /* its close box */
            e->kind = TB_EVENT_CLOSE;
            e->window = in.window;
            return true;
        }
        if (in.kind == TBX_RESIZE) {     /* resized with its grip */
            e->kind = TB_EVENT_RESIZE;
            e->window = in.window;
            tb_content_size(in.window, &e->rows, &e->columns);
            needs_paint = true;
            return true;
        }
        if (in.kind == TBX_FRONT) {      /* brought forward with a click */
            e->kind = TB_EVENT_FRONT;
            e->window = in.window;
            return true;
        }
        if (in.kind == TBX_MENU) {       /* chosen from the desktop's bar */
            tbw_cancel_click();
            int used = tbm_desktop_choice(in.window, in.row, in.col, e);
            needs_paint = true;
            if (used == 2)
                return true;
            continue;
        }
        /* Drag and drop: the press held, and drags over our windows. */
        if (in.kind == TBX_MOVED || in.kind == TBX_LET_GO || in.kind == TBX_DRAG_OVER) {
            int used = in.kind == TBX_MOVED ? tbw_moved(in.x, in.y, e)
                     : in.kind == TBX_LET_GO ? tbw_let_go(e)
                     : tbw_drag_over(in.window, in.row, in.col, in.mods, e);
            needs_paint = true;
            if (used == 2)
                return true;
            continue;
        }
        if (in.kind == TBX_DRAG_LEFT) {
            tbw_drag_left();
            needs_paint = true;
            continue;
        }
        if (in.kind == TBX_DROP) {
            tbw_drop(in.window, in.row, in.col, in.mods, in.how, e);
            needs_paint = true;
            return true;
        }
        if (in.kind == TBX_DRAG_DONE) {
            tbw_drag_done(in.how, e);
            return true;
        }
        if (in.kind == TBX_CLICK || in.kind == TBX_FOCUS_CLICK) {
            bool focus_only = in.kind == TBX_FOCUS_CLICK;
            tbw_press_at(in.x, in.y, in.mods);
            int used = focus_only ? 0 : tbc_popup_click(in.window, in.row, in.col, e);
            if (used == 0)
                used = tbw_click(in.window, in.row, in.col, focus_only, e);
            else
                tbw_cancel_click();
            needs_paint = true;
            if (used == 2)
                return true;
            continue;
        }
        /* Menus get the key first (an open menu takes every key;
         * otherwise Ctrl-Space and shortcuts), then the front window's
         * controls. */
        tbw_cancel_click();
        if (!painter) {
            int used = tbm_key(key, e);
            if (used == 0 && (key & TBX_COMMAND)) {
                key = tbx_plain_key(key);    /* no menu used it: Ctrl and the letter */
                if (!key)
                    continue;
            }
            if (used == 0)
                used = tbw_key(key, e);
            if (used == 2)
                return true;
            if (used == 1) {
                needs_paint = true;
                continue;
            }
        }
        e->kind = TB_EVENT_KEY;
        e->key = key;
        return true;
    }
}
