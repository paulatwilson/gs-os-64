/* The Toolbox's Event Manager: the program's main loop asks it for the
 * next thing that happened.
 *
 * Before waiting, it paints anything that changed and sends it to the
 * screen, so a program never draws by hand. While waiting it watches
 * the keys and its timers. Redraws (Ctrl-L, or coming back to the front
 * after a shell switch, which the kernel sends as Ctrl-L too) are dealt
 * with here and never reach the program. */

#include "tb_private.h"

static bool started, quitting;

/* Polite quit (GS_CALL_QUIT). `quit_given`: TB_EVENT_QUIT has been handed
 * out and the program hasn't called tb_cancel_quit, so the next
 * tb_next_event ends the loop. `quit_held`: the request came while an
 * alert or dialog was up; it's handed out once that closes. */
static bool quit_given, quit_held, listening;
/* Who asked: the system (logout, shutdown, restart), or the person, by
 * Quit. Only the system is answered, and only its request keeps the
 * windows to reopen at the next login. */
static bool asked_by_system;
static bool quit_allowed = true;
static int modal_depth;
static bool needs_paint = true;
static tbx_painter painter;
/* A press held in a window with a painter (TB_EVENT_MOUSE), and where
 * the pointer last was. */
static tb_window *mouse_window;
static int mouse_x, mouse_y;

/* Events waiting to be handed out (a resize, say), oldest first. */
#define QUEUE 16
static tb_event queue[QUEUE];
static int queue_head, queue_count;
static char open_path[GS_PATH_MAX];   /* TB_EVENT_OPEN's path, TB_EVENT_OPTION's word */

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
    if (w || c)
        tbc_rename_forget(w, c);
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
    if (!popup)
        tbr_start();
    return true;
}

bool tb_start(void)       { return start(false); }
bool tb_start_popup(void) { return start(true); }

void tb_end(void)
{
    if (!started)
        return;
    /* Ended because the system asked (and nobody said Cancel): its line
     * stays, so it's opened again at the next login. Quit by the person:
     * the line goes. */
    tbr_end(quit_given && asked_by_system);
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
    if ((quit_given || quit_held) && asked_by_system)
        gs_quit(GS_QUIT_REPLY, GS_QUIT_CANCELLED);
    quit_given = quit_held = asked_by_system = false;
    tbr_hold(false);                 /* the session goes on: keep the line up to date */
}

void tb_allow_quit(bool allow)
{
    quit_allowed = allow;
    tbx_invalidate();                /* the bar changes */
}

bool tbe_quit_allowed(void)
{
    return quit_allowed;
}

int tbe_person_quit(tb_event *e)
{
    if (!quit_allowed)
        return 1;
    e->kind = TB_EVENT_QUIT;
    e->how = TB_QUIT_PERSON;
    quit_given = true;               /* the next tb_next_event ends the loop, unless cancelled */
    return 2;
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
    if (key & TBX_PLAIN_CTRL)
        return 0;                    /* Ctrl alone: nothing for a dialog */
    if (!(key & TBX_COMMAND))
        return key;
    int letter = key & 0xff;
    if (letter < 'A' || letter > 'Z' || strchr("HIJM", letter))
        return 0;
    return letter - 'A' + 1;
}

/* ---- Design (tb_show_program_in): the program frozen, controls moved ---- */

static tb_control *design_pick;
static int design_how;                   /* 0: nothing held; 1: moving; 2: resizing */
static int design_x, design_y;           /* where the press was */
static int design_box[4];                /* the control's box then */

tb_control *tbe_design_pick(void)
{
    if (design_pick && (!design_pick->window || !design_pick->window->design))
        return NULL;
    return design_pick;
}

void tbe_design_forget(tb_control *c)
{
    if (design_pick == c) {
        design_pick = NULL;
        design_how = 0;
    }
}

static void design_report(tb_control *c)
{
    char line[96];
    int n = snprintf(line, sizeof(line), "\tworkshop-moved\t%d\t%d\t%d\t%d\t%d\n",
                     c->made, c->x, c->y, c->width, c->height);
    gs_write(1, line, (u64)n);
}

/* A press in Design: the control under it is picked; held on its corner
 * square it resizes, anywhere else on it it moves. */
static void design_press(tb_window *w, int x, int y)
{
    tb_control *found = NULL;
    for (tb_control *c = w->controls; c; c = c->next)
        if (!c->hidden && x >= c->x - 4 && y >= c->y - 4 && x < c->x + c->width + 4 && y < c->y + c->height + 4)
            found = c;
    design_pick = found;
    design_how = 0;
    if (found) {
        bool corner = x >= found->x + found->width - 6 && y >= found->y + found->height - 6;
        design_how = corner ? 2 : 1;
        design_x = x;
        design_y = y;
        design_box[0] = found->x;
        design_box[1] = found->y;
        design_box[2] = found->width;
        design_box[3] = found->height;
        char line[96];                   /* picked, as in Live: the Workshop shows it */
        int n = snprintf(line, sizeof(line), "\tworkshop-pick\t%d\t%d\t%d\t%d\t%d\n",
                         found->made, found->x, found->y, found->width, found->height);
        gs_write(1, line, (u64)n);
    }
    tbx_invalidate();
}

/* Held: moved or resized, on whole points of 2 (a tidy grid). */
static void design_drag(int x, int y)
{
    tb_control *c = design_pick;
    if (!c || !design_how)
        return;
    int dx = (x - design_x) / 2 * 2, dy = (y - design_y) / 2 * 2;
    if (design_how == 1) {
        tb_move_at(c, design_box[0] + dx, design_box[1] + dy, design_box[2], design_box[3]);
    } else {
        int nw = design_box[2] + dx, nh = design_box[3] + dy;
        tb_move_at(c, design_box[0], design_box[1], nw < 8 ? 8 : nw, nh < 8 ? 8 : nh);
    }
    tbx_invalidate();
}

/* Shown in Tinker Workshop's Live pane (WS_HOSTED): a click tells the
 * Workshop which control it was on, as a line of output only it reads
 * (GS_SPAWN_KEEP_OUTPUT): Tab "workshop-pick" Tab, then the control's
 * number in the order made, and its box in points; 0 and the window's
 * size for none. The Workshop finds the line that made it. */
static void report_pick(tb_window *w, int x, int y)
{
    if (!w || !w->hosted || !w->points)
        return;
    tb_control *found = NULL;
    for (tb_control *c = w->controls; c; c = c->next)
        if (!c->hidden && x >= c->x && y >= c->y && x < c->x + c->width && y < c->y + c->height)
            found = c;                   /* the last made is on top */
    char line[96];
    int n = found ? snprintf(line, sizeof(line), "\tworkshop-pick\t%d\t%d\t%d\t%d\t%d\n",
                             found->made, found->x, found->y, found->width, found->height)
                  : snprintf(line, sizeof(line), "\tworkshop-pick\t0\t0\t0\t0\t0\n");
    gs_write(1, line, (u64)n);
}

void tbe_modal_wait(u64 wait, struct tbx_input *in)
{
    /* A scroll pill fading in a dialog wakes it, as TBX_NOTHING, so the
     * dialog's loop paints again. */
    u64 pill = tbc_pill_wait(), paging = tbs_wait();
    if (paging < pill)
        pill = paging;
    u64 blink = tbgd_blink_wait();
    if (blink < pill)
        pill = blink;
    blink = tbcur_wait();               /* painters' cursors (cursor.c) */
    if (blink < pill)
        pill = blink;
    tbx_wait(pill < wait ? pill : wait, in);
    tbc_pill_tick();
    tbgd_blink_tick();
    tbcur_tick();
    tbs_tick();
    if (tbs_input(in))                   /* the scroll pills, in dialogs too */
        in->kind = TBX_NOTHING;
    if (in->kind == TBX_WHEEL) {         /* a dialog's lists scroll as anywhere */
        tbw_wheel(in->window, in->row, in->col, in->x, in->y, in->wheel_x, in->wheel_y);
        in->kind = TBX_NOTHING;
    }
    if (in->kind == TBX_KEY && (in->key & TBX_COMMAND)) {
        /* A dialog's fields take ^X ^C ^V and so on: the system key works too. */
        in->key = tbx_plain_key(in->key);
        if (!in->key)
            in->kind = TBX_NOTHING;
    }
    if (in->kind == TBX_QUIT) {
        gs_quit(GS_QUIT_REPLY, GS_QUIT_ASKING);
        quit_held = asked_by_system = true;
        tbr_hold(true);
        in->kind = TBX_NOTHING;
    }
}

void tb_screen_size(int *rows, int *columns)
{
    struct gs_screen_info s;
    if (tbx_graphics && gs_display_size(&s) == GS_OK && s.scale) {
        *rows = (int)(s.height / s.scale / (u32)TBX_CH);      /* the desktop, in cells */
        *columns = (int)(s.width / s.scale / (u32)TBX_CW);
        return;
    }
    tbx_size(rows, columns);
}

bool tb_has(int feature)
{
    (void)feature;
    return tbx_graphics;             /* text can't do any of them */
}

/* The menu choice the program is handling now (the last event it was
 * given), for tbx_needs_desktop; NULL while it handles anything else. */
static tb_menu *doing_menu;
static int doing_item;

/* A desktop-only call made in text (desktop-spec, "GUI-only features in
 * text", Paul's choice B): made while the program handles a menu choice,
 * the Toolbox says so and greys that item for the rest of the run; made
 * at any other time (starting up, a timer), it's quietly ignored. */
void tbx_needs_desktop(void)
{
    if (tbx_graphics || !doing_menu)
        return;
    tb_menu *m = doing_menu;
    int item = doing_item;
    doing_menu = NULL;
    tb_set_item(m, item, tb_get_item(m, item) | TB_ITEM_DISABLED);
    tb_alert(TB_NOTE, "This needs the desktop.", "OK");
}

static bool next_event(tb_event *e, u64 timeout_ms);

bool tb_next_event(tb_event *e, u64 timeout_ms)
{
    doing_menu = NULL;
    bool got = next_event(e, timeout_ms);
    if (got)
        tbc_map_event(e);                /* a narrowed list's rows, as the program counts them */
    if (got && e->kind == TB_EVENT_MENU) {
        doing_menu = e->menu;
        doing_item = e->item;
    }
    return got;
}

static bool next_event(tb_event *e, u64 timeout_ms)
{
    memset(e, 0, sizeof(*e));
    if (quit_given)                  /* asked to quit, and not cancelled */
        quitting = true;
    if (quitting || !started)
        return false;
    tbw_tell_held();

    bool forever = timeout_ms == TB_FOREVER;
    u64 give_up = forever ? 0 : gs_uptime() + timeout_ms;

    for (;;) {
        if (queue_count) {
            *e = queue[queue_head];
            queue_head = (queue_head + 1) % QUEUE;
            queue_count--;
            if (e->kind == TB_EVENT_QUIT) {  /* a held request from the system */
                quit_given = asked_by_system = true;
                tbr_hold(true);
            }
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
        if (tbw_scroll_tick())           /* a text selection held past the edge */
            needs_paint = true;
        tbc_pill_tick();                 /* a scroll pill to fade */
        tbgd_blink_tick();               /* the text cursor to flash */
        tbcur_tick();                    /* and painters' cursors (cursor.c) */
        tbs_tick();                      /* or paging, the button held */
        tbx_paint_and_send();
        /* A game's next frame (tb_want_frames): after painting, so the
         * picture it was asked for is on its way first. */
        u64 frame_wait = TB_FOREVER;
        if (tbx_graphics && tbgpu_frame(e, gs_uptime(), &frame_wait))
            return true;
        /* A file handed to us by `open`: after painting, so each file's
         * window is on the desktop before the next is opened. */
        if (tbx_graphics && (e->kind = tbg_next_open(open_path)) != 0) {
            e->path = open_path;
            return true;
        }

        /* Wait for a key, but no longer than the next timer or the
         * time we were given. */
        u64 wait = forever ? TB_FOREVER : (give_up > now ? give_up - now : 0);
        if (t >= 0 && timers[t].due - now < wait)
            wait = timers[t].due - now;
        u64 scroll = tbw_scroll_wait();  /* a text selection held past the edge */
        if (scroll < wait)
            wait = scroll;
        u64 pill = tbc_pill_wait();
        if (pill < wait)
            wait = pill;
        u64 blink = tbgd_blink_wait();
        if (blink < wait)
            wait = blink;
        blink = tbcur_wait();
        if (blink < wait)
            wait = blink;
        u64 paging = tbs_wait();
        if (paging < wait)
            wait = paging;
        if (frame_wait < wait)
            wait = frame_wait;
        struct tbx_input in;
        tbx_wait(wait, &in);
        int key = in.key;

        if (in.kind == TBX_QUIT) {       /* the system asks politely */
            gs_quit(GS_QUIT_REPLY, GS_QUIT_SEEN);
            quit_given = asked_by_system = true;
            tbr_hold(true);              /* windows closed from here on still reopen */
            e->kind = TB_EVENT_QUIT;
            return true;
        }
        if (in.kind == TBX_STOPPING) {   /* the system is stopping the program */
            quitting = asked_by_system = true;
            e->kind = TB_EVENT_QUIT;
            return true;
        }
        if (in.kind == TBX_WHEEL) {      /* the list or text under the pointer scrolls */
            if (tbw_wheel(in.window, in.row, in.col, in.x, in.y, in.wheel_x, in.wheel_y)) {
                needs_paint = true;
            } else if (in.window && (in.window->paint || in.window->paint_behind) &&
                       (in.wheel_x || in.wheel_y)) {
                e->kind = TB_EVENT_MOUSE;    /* over the program's own drawing: its to use */
                e->how = TB_MOUSE_WHEEL;
                e->window = in.window;
                e->x = in.x;
                e->y = in.y;
                e->wheel_x = in.wheel_x;
                e->wheel_y = in.wheel_y;
                return true;
            }
            in.kind = TBX_NOTHING;
        }
        if (tbs_input(&in))              /* the scroll pills: hover, the system key, a press */
            in.kind = TBX_NOTHING;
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
        if (in.kind == TBX_INFO) {       /* a part of its info bar */
            e->kind = TB_EVENT_INFO;
            e->window = in.window;
            e->item = in.row;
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
            tbc_close_dropdown();
            e->kind = TB_EVENT_FRONT;
            e->window = in.window;
            return true;
        }
        if (in.kind == TBX_CONTEXT_CHOICE) {
            tbw_cancel_click();
            if (!tbc_context_choosable(in.col))
                continue;
            if (tbw_label_menu_choice(in.col)) {     /* a label's: Copy, Select All */
                needs_paint = true;
                continue;
            }
            if (tbw_text_menu_choice(in.col, e)) {   /* the text menu's: done here */
                needs_paint = true;
                if (e->kind == TB_EVENT_TEXT)
                    return true;
                continue;
            }
            e->kind = TB_EVENT_CONTEXT_CHOICE;
            e->window = in.window;
            e->item = in.col;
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
        /* Design: a control held is moved or resized; let go, it's reported. */
        if ((in.kind == TBX_MOVED || in.kind == TBX_LET_GO) && design_how) {
            if (in.kind == TBX_MOVED) {
                design_drag(in.x, in.y);
            } else {
                if (design_pick && (design_pick->x != design_box[0] || design_pick->y != design_box[1] ||
                                    design_pick->width != design_box[2] || design_pick->height != design_box[3]))
                    design_report(design_pick);
                design_how = 0;
            }
            needs_paint = true;
            continue;
        }
        /* A press held on a label's words: picking its text (pick.c). */
        if ((in.kind == TBX_MOVED || in.kind == TBX_LET_GO) && tbk_held()) {
            tbk_drag(in.x, in.y);
            if (in.kind == TBX_LET_GO)
                tbk_let_go();
            needs_paint = true;
            continue;
        }
        /* A press held in a painted window, given to the program
         * (TB_EVENT_MOUSE): its moves and its letting go go there too. */
        if ((in.kind == TBX_MOVED || in.kind == TBX_LET_GO) && mouse_window &&
            in.window != mouse_window)
            mouse_window = NULL;          /* gone since, or another window's */
        if ((in.kind == TBX_MOVED || in.kind == TBX_LET_GO) && mouse_window) {
            e->kind = TB_EVENT_MOUSE;
            e->how = in.kind == TBX_MOVED ? TB_MOUSE_MOVED : TB_MOUSE_UP;
            e->window = mouse_window;
            e->x = in.kind == TBX_MOVED ? in.x : mouse_x;
            e->y = in.kind == TBX_MOVED ? in.y : mouse_y;
            mouse_x = e->x;
            mouse_y = e->y;
            if (in.kind == TBX_LET_GO)
                mouse_window = NULL;
            return true;
        }
        /* Drag and drop: the press held, and drags over our windows. */
        if (in.kind == TBX_MOVED || in.kind == TBX_LET_GO || in.kind == TBX_DRAG_OVER) {
            int used = in.kind == TBX_MOVED ? tbw_moved(in.x, in.y, e)
                     : in.kind == TBX_LET_GO ? tbw_let_go(e)
                     : tbw_drag_over(in.window, in.row, in.col, in.x, in.y, in.mods, e);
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
            tbw_drop(in.window, in.row, in.col, in.x, in.y, in.mods, in.how, e);
            needs_paint = true;
            return true;
        }
        if (in.kind == TBX_DRAG_DONE) {
            tbw_drag_done(in.how, e);
            return true;
        }
        if (in.kind == TBX_CONTEXT) {
            if (tbc_rename_click(NULL, -1, -1, 0, 0, e) == 2) {   /* a right click ends a rename first */
                needs_paint = true;
                return true;
            }
            tbc_close_dropdown();
            tbw_cancel_click();
            if (tbw_label_menu(in.window, in.row, in.col, in.x, in.y)) {  /* on a label's words */
                needs_paint = true;
                continue;
            }
            if (tbw_text_menu(in.window, in.row, in.col, in.x, in.y)) {   /* on text */
                needs_paint = true;
                continue;
            }
            e->kind = TB_EVENT_CONTEXT;
            e->window = in.window;
            e->control = tbw_list_at(in.window, in.row, in.col, in.x, in.y, &e->item);
            e->rows = in.row;
            e->columns = in.col;
            e->x = in.x;
            e->y = in.y;
            return true;
        }
        if (in.kind == TBX_CLICK || in.kind == TBX_FOCUS_CLICK) {
            bool focus_only = in.kind == TBX_FOCUS_CLICK;
            if (in.window && in.window->design) {
                design_press(in.window, in.x, in.y);   /* frozen: the program isn't told */
                needs_paint = true;
                continue;
            }
            tbw_press_at(in.x, in.y, in.mods);
            if (!focus_only && tbw_label_press(in.window, in.row, in.x, in.y, in.mods)) {
                needs_paint = true;          /* picking a label's text */
                continue;
            }
            tbk_clear();                     /* a click anywhere else lets it go */
            if (!focus_only)
                report_pick(in.window, in.x, in.y);
            int used = tbc_rename_click(in.window, in.row, in.col, in.x, in.y, e);
            if (used == 2) {
                tbw_cancel_click();
                needs_paint = true;
                return true;
            }
            used = focus_only ? 0 : tbc_dropdown_click(in.window, in.row, in.col, in.x, in.y, e);
            if (used == 0)
                used = tbw_click(in.window, in.row, in.col, in.x, in.y, focus_only, e);
            else
                tbw_cancel_click();
            needs_paint = true;
            if (used == 2)
                return true;
            if (used == 0 && !focus_only && in.window && (in.window->paint || in.window->paint_behind)) {
                mouse_window = in.window;    /* the program's own drawing: its click */
                mouse_x = in.x;
                mouse_y = in.y;
                e->kind = TB_EVENT_MOUSE;
                e->how = TB_MOUSE_DOWN;
                e->key = in.mods;            /* GS_MOD_ keys held (Shift-click) */
                e->window = in.window;
                e->x = in.x;
                e->y = in.y;
                return true;
            }
            continue;
        }
        /* Menus get the key first (an open menu takes every key;
         * otherwise Ctrl-Space and shortcuts), then the front window's
         * controls. */
        tbw_cancel_click();
        if (tbk_key(key))                /* Copy, with a label's text picked */
            continue;
        if (key & TBX_PLAIN_CTRL) {      /* Ctrl alone on the desktop: the program's only */
            e->kind = TB_EVENT_KEY;
            e->key = key & 0xff;
            return true;
        }
        if (key == TBX_TYPED) {          /* a terminal window's key: its bytes */
            if (!tbg_typed(&e->bytes, &e->count, &e->window))
                continue;
            e->kind = TB_EVENT_TYPED;
            return true;
        }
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
