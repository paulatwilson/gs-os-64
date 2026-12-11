/* The Toolbox's Window Manager, text version.
 *
 * The front window fills the screen; a floating window is a centred box
 * drawn over it. Each paint draws every shown window, back to front,
 * then any alert on top. The grid sends only what changed.
 *
 * A floating window, as the task menu looks:
 *
 *   ┌──────────────────────────────┐
 *   │ rainbow strip                │
 *   │  Title          Tab  Tab Tab │   title, then title-bar controls
 *   │  info bar, or blank          │
 *   │  content…                    │
 *   │  key bar (yellow)            │   if set
 *   └──────────────────────────────┘
 *
 * A full-screen window: a thin rainbow strip, the title on a rule, the
 * info bar if set, the content, then a rule and the key bar if set.
 *
 * Buttons at row TB_BUTTON_ROW go in a row of their own under the
 * content, right-aligned, with a blank row above (dialogs use this). */

#include "tb_private.h"
#include "windowserver.h"

static tb_window *windows;          /* back to front */
static tb_window *made;             /* in the order made */
static u64 click_sequence;

void tbw_cancel_click(void)
{
    click_sequence++;
}


tb_window *tb_new_window(const char *title, int rows, int columns, int flags)
{
    tb_window *w = calloc(1, sizeof(*w));
    if (!w)
        return NULL;
    w->title = tbx_strdup(title);
    w->info = tbx_strdup("");
    w->keys = tbx_strdup("");
    w->rows = rows;
    w->columns = columns;
    w->flags = flags;
    w->full_want = (flags & TB_WINDOW_FULL_SCREEN) && tbx_graphics ? 1 : -1;
    tb_window **p = &made;
    while (*p)
        p = &(*p)->made_next;
    *p = w;
    tb_show_window(w);
    return w;
}

/* A window placed in points (toolbox-spec, "Windows placed in points"):
 * desktop only. */
tb_window *tb_new_window_at(const char *title, int width, int height, int flags)
{
    tbx_needs_desktop();
    if (!tbx_graphics)
        return NULL;
    tb_window *w = tb_new_window(title, 0, 0, flags);
    if (w) {
        w->points = true;
        w->width = width > 0 ? width : 1;
        w->height = height > 0 ? height : 1;
    }
    return w;
}

tb_window *tb_new_desktop(void)
{
    struct gs_screen_info screen;
    if (!tb_has(TB_FEATURE_PICTURES) || gs_display_size(&screen) != GS_OK || !screen.scale)
        return NULL;
    int height = (int)(screen.height / screen.scale) - WS_DESKTOP_BAR_POINTS;
    int rows = height / TBX_CH - 2;                  /* cells at the person's text size */
    int columns = (int)(screen.width / screen.scale) / TBX_CW - 4;
    if (rows < 1 || columns < 1)
        return NULL;
    return tb_new_window("", rows, columns, TB_WINDOW_FIXED_SIZE | TBW_DESKTOP_LAYER);
}

static void set_string(char **field, const char *text)
{
    char *s = tbx_strdup(text);
    if (s) {
        free(*field);
        *field = s;
    }
    tbx_invalidate();
}

void tb_set_title(tb_window *w, const char *t)   { set_string(&w->title, t); }
void tb_set_info(tb_window *w, const char *t)    { set_string(&w->info, t); }
void tb_set_key_bar(tb_window *w, const char *t) { set_string(&w->keys, t); }

static void unlink_window(tb_window *w)
{
    for (tb_window **p = &windows; *p; p = &(*p)->next) {
        if (*p == w) {
            *p = w->next;
            w->next = NULL;
            return;
        }
    }
}

static void to_front(tb_window *w)
{
    unlink_window(w);                /* then put it at the front */
    tb_window **p = &windows;
    while (*p)
        p = &(*p)->next;
    *p = w;
    w->shown = true;
    tbx_invalidate();
    tbr_changed();
}

void tb_show_window(tb_window *w)
{
    if (tbx_graphics)
        tbg_bring_back(w);           /* shown again: out of the switcher too */
    to_front(w);
}

void tb_close_window(tb_window *w)
{
    w->shown = false;
    tbx_invalidate();
    tbr_changed();
}

/* ---- Claims: a window's file is the window's while it shows it ----
 *
 * The kernel keeps one claim a program for each file, so two windows of
 * the same program showing the same file share it: it's let go when the
 * last of them stops showing it. Released by the path it was claimed by,
 * which still finds it: nobody else can move or rename a claimed file. */

static void let_go(tb_window *w)
{
    if (w->claimed) {
        bool shared = false;
        for (tb_window *o = made; o; o = o->made_next)
            if (o != w && o->claimed && strcmp(o->claimed, w->claimed) == 0)
                shared = true;
        if (!shared)
            gs_release(w->claimed);
        free(w->claimed);
        w->claimed = NULL;
    }
    w->held = w->tell_held = false;
}

int tb_window_file(tb_window *w, const char *path)
{
    if (!w)
        return GS_OK;
    if (!(w->file && path && strcmp(w->file, path) == 0)) {
        let_go(w);
        free(w->file);
        w->file = path && path[0] ? tbx_strdup(path) : NULL;
        tbx_invalidate();            /* graphics also sends its file identity to the switcher */
    }
    tbr_changed();
    /* Once another program's, it stays read only until the window is
     * given another file (Paul's choice, 7 Dec 2026): its text may be
     * older than what the other program saved. */
    if (w->held)
        return GS_ERR_BUSY;
    if (w->claimed || !w->file || strncmp(w->file, "--", 2) == 0)
        return GS_OK;
    struct gs_file_info info;
    if (gs_info(w->file, &info) != GS_OK || (info.flags & GS_FLAG_FOLDER))
        return GS_OK;                /* new (claimed when saved), or a folder */
    int err = gs_claim(w->file, false);
    if (err == GS_OK) {
        w->claimed = tbx_strdup(w->file);
    } else if (err == GS_ERR_BUSY) {
        w->held = w->tell_held = true;
        return GS_ERR_BUSY;
    }
    return GS_OK;                    /* not ours to change anyway (no U, locked) */
}

bool tb_window_read_only(tb_window *w)
{
    return w && w->held;
}

/* The message box for a window whose file is another program's, once,
 * the first time it's shown. From tb_next_event, so the program has
 * finished making the window first. */
void tbw_tell_held(void)
{
    for (tb_window *w = made; w; w = w->made_next) {
        if (!w->tell_held || !w->shown)
            continue;
        w->tell_held = false;
        const char *name = path_name(w->file);
        char who[32] = "another program";
        int holder = gs_claim_holder(w->file);
        struct gs_task_info list[32];
        int n = holder ? gs_tasks(list, 32) : 0;
        for (int i = 0; i < n; i++)
            if (list[i].id == holder)
                strlcpy(who, list[i].name, sizeof(who));
        char m[400];
        snprintf(m, sizeof(m), "\xe2\x80\x9c%s\xe2\x80\x9d is open in %s, so this window is "
                 "read only. You can still type, and Save As will keep your changes.",
                 name, who);
        tb_alert(TB_NOTE, m, "OK");
        return;                      /* one at a time; the next on the next event */
    }
}

int tbw_shown_files(const char **out, int max)
{
    int n = 0;
    for (tb_window *w = made; w && n < max; w = w->made_next)
        if (w->shown && w->file && !w->dialog)
            out[n++] = w->file;
    return n;
}

/* ---- Disposing: giving the memory back ---- */

static void unlink_control(tb_control *c)
{
    tb_window *w = c->window;
    for (tb_control **p = &w->controls; *p; p = &(*p)->next) {
        if (*p == c) {
            *p = c->next;
            break;
        }
    }
    if (w->focus == c)
        w->focus = NULL;             /* tbw_focus picks another */
    tbe_forget(NULL, c, c->te, NULL);
    tbs_forget(c, NULL);
}

void tb_dispose_control(tb_control *c)
{
    if (!c)
        return;
    unlink_control(c);
    tbc_free(c);
    tbx_invalidate();
}

void tb_dispose_window(tb_window *w)
{
    if (!w)
        return;
    unlink_window(w);
    for (tb_window **p = &made; *p; p = &(*p)->made_next) {
        if (*p == w) {
            *p = w->made_next;
            break;
        }
    }
    while (w->controls) {
        tb_control *c = w->controls;
        unlink_control(c);
        tbc_free(c);
    }
    tbm_forget_window(w);
    tbe_forget(w, NULL, NULL, NULL);
    tbs_forget(NULL, w);
    if (tbx_graphics)
        tbg_forget(w);
    free(w->title);
    free(w->keep);
    let_go(w);
    free(w->file);
    free(w->info);
    free(w->keys);
    free(w->menus);                  /* the bar's list; the menus stay */
    free(w);
    tbr_changed();
    tbx_invalidate();
}

tb_window *tb_front_window(void)
{
    tb_window *front = NULL;
    for (tb_window *w = windows; w; w = w->next)
        if (w->shown)
            front = w;
    return front;
}

tb_window *tbw_first_made(void)
{
    return made;
}

tb_window *tbw_back(void)
{
    return windows;
}

/* In text only the front full-screen window shows. */
tb_window *tbw_base_window(void)
{
    tb_window *base = NULL;
    for (tb_window *w = windows; w; w = w->next)
        if (w->shown && !(w->flags & TB_WINDOW_FLOATING))
            base = w;
    return base;
}

/* ---- Where things go ---- */

struct layout {
    int top, left, height, width;           /* the whole window */
    int menu_row;                           /* -1 if none */
    int title_row;
    int content_row, content_col, content_rows, content_cols;
    int keys_row;                           /* -1 if none */
    int buttons_row;                        /* -1 if none */
};

static bool has_button_row(tb_window *w)
{
    for (tb_control *c = w->controls; c; c = c->next)
        if (c->kind == TBC_BUTTON && c->row == TB_BUTTON_ROW && !c->hidden)
            return true;
    return false;
}

static bool has_title_controls(tb_window *w)
{
    for (tb_control *c = w->controls; c; c = c->next)
        if (c->row == TB_TITLE_BAR && !c->hidden)
            return true;
    return false;
}

/* On the desktop every window is its own surface: the window server draws
 * the frame (title, close, full-screen and tuck boxes), so the surface holds a margin,
 * any title-bar controls, the content and the row of buttons. A window
 * made with 0 rows or columns gets a usual size. */
#define DESKTOP_ROWS 24
#define DESKTOP_COLUMNS 76

static void layout_desktop(tb_window *w, struct layout *l)
{
    bool buttons = has_button_row(w);
    bool titled = has_title_controls(w);
    l->top = l->left = 0;
    l->menu_row = -1;
    l->keys_row = -1;
    l->title_row = titled ? 1 : -1;
    l->content_row = titled ? 3 : 1;
    l->content_col = 2;
    l->content_rows = w->desk_rows > 0 ? w->desk_rows : w->rows > 0 ? w->rows : DESKTOP_ROWS;
    l->content_cols = w->desk_columns > 0 ? w->desk_columns : w->columns > 0 ? w->columns : DESKTOP_COLUMNS;
    l->buttons_row = buttons ? l->content_row + l->content_rows + 1 : -1;
    l->height = buttons ? l->buttons_row + 2 : l->content_row + l->content_rows + 1;
    l->width = l->content_cols + 4;
}

void tbw_surface(tb_window *w, int *width, int *height)
{
    if (w->points) {
        *width = w->width;
        *height = w->height;
        return;
    }
    struct layout l;
    layout_desktop(w, &l);
    *width = l.width * TBX_CELL_W;
    *height = l.height * TBX_CELL_H;
}

/* ---- Resizing on the desktop (desktop-spec, piece 3 step 4: questions
 * 38, 41 and 42) ---- */

#define STRETCH_ROWS    4           /* a control made with 0 rows keeps at least these */
#define STRETCH_COLUMNS 10

bool tbw_resizable(tb_window *w)
{
    return !w->dialog && !(w->flags & (TB_WINDOW_FLOATING | TB_WINDOW_FIXED_SIZE)) &&
           (!w->points || (w->min_width > 0 && w->min_height > 0));
}

static void margins(tb_window *w, int *rows, int *columns)
{
    struct layout l;
    layout_desktop(w, &l);
    *rows = l.height - l.content_rows;
    *columns = l.width - l.content_cols;
}

/* The smallest content where every control still fits in full: worked out
 * from the controls unless the program gave its own (Paul's choice A,
 * question 41). Hidden controls count too: a program showing one panel
 * at a time (System Settings) hides the others, and each must fit when
 * it's shown, without the window changing size by itself. */
static void content_limits(tb_window *w, int *min_rows, int *min_columns, int *max_rows, int *max_columns)
{
    int rows = 1, cols = 1, title = 0, buttons = -2;
    for (tb_control *c = w->controls; c; c = c->next) {
        if (c->row == TB_TITLE_BAR) {
            title += c->columns + 1;
        } else if (c->row == TB_BUTTON_ROW) {
            if (c->kind == TBC_BUTTON)
                buttons += tbc_button_width(c) + 2;
        } else if (c->row >= 0) {
            int r = c->row + (c->rows > 0 ? c->rows : STRETCH_ROWS);
            int k = c->column + (c->columns > 0 ? c->columns : STRETCH_COLUMNS);
            if (r > rows) rows = r;
            if (k > cols) cols = k;
        }
    }
    if (title > cols) cols = title;
    if (buttons > cols) cols = buttons;
    *min_rows = w->min_rows > 0 ? w->min_rows : rows;
    *min_columns = w->min_columns > 0 ? w->min_columns : cols;
    *max_rows = w->max_rows;
    *max_columns = w->max_columns;
}

/* Its resizing rules, in real points: a cell window's in whole cells,
 * with the room round its content as the base and its smallest and
 * largest content (content_limits); a points window's a point at a time,
 * within tb_set_size_limits_at's. None (all 0) if it can't be resized. */
void tbw_size_rules(tb_window *w, struct ws_size_rules *r)
{
    memset(r, 0, sizeof(*r));
    if (!tbw_resizable(w))
        return;
    if (w->points) {
        r->step_w = r->step_h = 1;
        r->min_w = (u32)tbx_real(w->min_width);
        r->min_h = (u32)tbx_real(w->min_height);
        r->max_w = (u32)tbx_real(w->max_width);
        r->max_h = (u32)tbx_real(w->max_height);
        return;
    }
    int mr, mc, min_r, min_c, max_r, max_c;
    margins(w, &mr, &mc);
    content_limits(w, &min_r, &min_c, &max_r, &max_c);
    r->step_w = (u32)TBX_CW;
    r->step_h = (u32)TBX_CH;
    r->base_w = (u32)mc * TBX_CW;
    r->base_h = (u32)mr * TBX_CH;
    r->min_w = (u32)(mc + min_c) * TBX_CW;
    r->min_h = (u32)(mr + min_r) * TBX_CH;
    r->max_w = max_c ? (u32)(mc + max_c) * TBX_CW : 0;
    r->max_h = max_r ? (u32)(mr + max_r) * TBX_CH : 0;
}

/* Its new size from the window server, in real points: a cell window's
 * content in whole cells, a points window's inside in its own points. */
void tbw_set_desktop_size(tb_window *w, int width, int height)
{
    int across, down;
    if (w->points) {
        across = (int)((float)width / tbx_zoom + 0.5f);
        down = (int)((float)height / tbx_zoom + 0.5f);
    } else {
        int mr, mc;
        margins(w, &mr, &mc);
        across = width / TBX_CW - mc;
        down = height / TBX_CH - mr;
    }
    if (across < 1) across = 1;
    if (down < 1) down = 1;
    if (w->points) {
        w->width = across;
        w->height = down;
    } else {
        w->desk_columns = across;
        w->desk_rows = down;
    }
    tbx_invalidate();
}

void tb_set_size_limits_at(tb_window *w, int min_width, int min_height, int max_width, int max_height)
{
    tbx_needs_desktop();
    if (!w || !w->points)
        return;
    w->min_width = min_width > 0 ? min_width : 0;
    w->min_height = min_height > 0 ? min_height : 0;
    w->max_width = max_width > 0 ? max_width : 0;
    w->max_height = max_height > 0 ? max_height : 0;
    tbx_invalidate();                /* the graphics back end sends the new rules */
}

void tb_content_size_at(tb_window *w, int *width, int *height)
{
    *width = w && w->points ? w->width : 0;
    *height = w && w->points ? w->height : 0;
}

void tb_set_size_limits(tb_window *w, int min_rows, int min_columns, int max_rows, int max_columns)
{
    tbx_needs_desktop();
    w->min_rows = min_rows > 0 ? min_rows : 0;
    w->min_columns = min_columns > 0 ? min_columns : 0;
    w->max_rows = max_rows > 0 ? max_rows : 0;
    w->max_columns = max_columns > 0 ? max_columns : 0;
    tbx_invalidate();                /* the graphics back end sends the new rules */
}

void tb_keep_place_as(tb_window *w, const char *key)
{
    tbx_needs_desktop();
    char *s = key && *key ? tbx_strdup(key) : NULL;
    free(w->keep);
    w->keep = s;
    tbg_keep(w, w->keep);
}

bool tb_show_program_in(tb_window *w, int task, int x, int y, int width, int height, bool design)
{
    return tbx_graphics && tbg_host(w, task, x, y, width, height, design);
}

bool tb_hide_program_in(tb_window *w, int task)
{
    return tbx_graphics && tbg_host_hide(w, task);
}

void tb_set_full_screen(tb_window *w, bool on)
{
    tbx_needs_desktop();
    if (tbx_graphics)
        tbg_full_screen(w, on);
}

bool tb_window_full_screen(const tb_window *w)
{
    return w->full_screen;
}

static void layout(tb_window *w, struct layout *l)
{
    if (tbx_graphics) {
        layout_desktop(w, l);
        return;
    }
    int rows, cols;
    tbx_size(&rows, &cols);
    bool keys = w->keys[0] != '\0';
    bool buttons = has_button_row(w);
    if (w->flags & TB_WINDOW_FLOATING) {
        int cr = w->rows, cc = w->columns;
        if (cc > cols - 4) cc = cols - 4;
        if (cc < 1) cc = 1;
        int extra = 5 + (keys ? 1 : 0) + (buttons ? 2 : 0);
        if (cr > rows - extra) cr = rows - extra;
        if (cr < 1) cr = 1;
        l->width = cc + 4;
        l->height = cr + extra;
        l->top = (rows - l->height) / 2;
        l->left = (cols - l->width) / 2;
        if (l->top < 0) l->top = 0;
        if (l->left < 0) l->left = 0;
        l->menu_row = -1;
        l->title_row = l->top + 2;
        l->content_row = l->top + 4;
        l->content_col = l->left + 2;
        l->content_rows = cr;
        l->content_cols = cc;
        l->buttons_row = buttons ? l->content_row + cr + 1 : -1;
        l->keys_row = keys ? l->content_row + cr + (buttons ? 2 : 0) : -1;
    } else {
        l->top = l->left = 0;
        l->width = cols;
        l->height = rows;
        l->menu_row = tbm_has_bar(w) ? 1 : -1;
        l->title_row = l->menu_row >= 0 ? 2 : 1;
        l->content_row = l->title_row + (w->info[0] ? 2 : 1);
        l->content_col = 0;
        l->content_cols = cols;
        l->keys_row = keys ? rows - 1 : -1;
        l->content_rows = (keys ? rows - 2 : rows) - l->content_row - (buttons ? 2 : 0);
        if (l->content_rows < 0)
            l->content_rows = 0;
        l->buttons_row = buttons ? l->content_row + l->content_rows + 1 : -1;
    }
}

void tbw_content_origin(tb_window *w, int *row, int *col, int *nrows, int *ncols)
{
    struct layout l;
    layout(w, &l);
    *row = l.content_row;
    *col = l.content_col;
    *nrows = l.content_rows;
    *ncols = l.content_cols;
}

void tb_content_size(tb_window *w, int *rows, int *columns)
{
    if (w->points) {                 /* no cells: tb_content_size_at */
        *rows = *columns = 0;
        return;
    }
    int r, c;
    tbw_content_origin(w, &r, &c, rows, columns);
}

/* ---- Painting ---- */

/* Controls in the title bar sit on the right, last made rightmost. */
static void paint_title_controls(tb_window *w, int row, int right_edge)
{
    int width = 0;
    for (tb_control *c = w->controls; c; c = c->next)
        if (c->row == TB_TITLE_BAR && !c->hidden)
            width += c->columns + 1;
    int col = right_edge - width + 1;
    for (tb_control *c = w->controls; c; c = c->next) {
        if (c->row == TB_TITLE_BAR && !c->hidden) {
            tbc_paint(c, row, col, 1, c->columns);
            col += c->columns + 1;
        }
    }
}

static void paint_floating(tb_window *w, struct layout *l)
{
    tbp->floating_frame(l->top, l->left, l->height, l->width, l->title_row,
                        w->title, w->info, l->keys_row, w->keys);
    paint_title_controls(w, l->title_row, l->left + l->width - 3);
}

static void paint_full(tb_window *w, struct layout *l)
{
    tbp->full_frame(l->height, l->width, l->title_row, w->title, w->info, l->keys_row, w->keys);
    if (l->menu_row >= 0)
        tbm_paint_bar(w, l->menu_row, l->width);
    paint_title_controls(w, l->title_row, l->width - 3);
}

/* The row of buttons, right-aligned to the content, two spaces apart. */
static void paint_button_row(tb_window *w, struct layout *l)
{
    int width = -2;
    for (tb_control *c = w->controls; c; c = c->next)
        if (c->kind == TBC_BUTTON && c->row == TB_BUTTON_ROW && !c->hidden)
            width += tbc_button_width(c) + 2;
    int x = l->content_col + l->content_cols - width;
    if (x < l->content_col)
        x = l->content_col;
    for (tb_control *c = w->controls; c; c = c->next) {
        if (c->kind == TBC_BUTTON && c->row == TB_BUTTON_ROW && !c->hidden) {
            int bw = tbc_button_width(c);
            int room = l->content_col + l->content_cols - x;
            if (room <= 0)
                break;
            tbc_paint(c, l->buttons_row, x, 1, bw < room ? bw : room);
            x += bw + 2;
        }
    }
}

static void paint_window(tb_window *w)
{
    for (tb_control *c = w->controls; c; c = c->next)
        c->at_rows = c->at_columns = 0;      /* not painted, until it is */
    if (w->points) {                         /* each control in its own box */
        for (tb_control *c = w->controls; c; c = c->next)
            if (!c->hidden)
                tbc_paint_at(c);
        return;
    }
    struct layout l;
    layout(w, &l);
    if (tbx_graphics) {
        if (l.title_row >= 0)
            paint_title_controls(w, l.title_row, l.width - 3);
    } else if (w->flags & TB_WINDOW_FLOATING) {
        paint_floating(w, &l);
    } else {
        paint_full(w, &l);
    }
    if (l.buttons_row >= 0)
        paint_button_row(w, &l);
    for (tb_control *c = w->controls; c; c = c->next) {
        if (c->hidden || c->row < 0 || c->row >= l.content_rows || c->column >= l.content_cols)
            continue;
        if (c->kind == TBC_BUTTON)
            c->columns = tbc_button_width(c);     /* [< >] if it became the default */
        /* 0 rows or columns (text areas): the rest of the window. */
        int rows = c->rows > 0 ? c->rows : l.content_rows - c->row;
        int cols = c->columns > 0 ? c->columns : l.content_cols - c->column;
        if (c->row + rows > l.content_rows) rows = l.content_rows - c->row;
        if (c->column + cols > l.content_cols) cols = l.content_cols - c->column;
        tbc_paint(c, l.content_row + c->row, l.content_col + c->column, rows, cols);
    }
}

/* Graphics: one window's inside, into the surface being painted. */
void tbw_paint_one(tb_window *w)
{
    tbp->clear();
    if (w->paint_behind && tbgd_canvas())
        w->paint_behind(w, tbgd_canvas());   /* under its controls (tb_set_back_painter) */
    paint_window(w);
    tbc_paint_dropdown_menu(w);
}

/* Graphics: its controls only, over what's on the surface already: a
 * game's GPU frame (gpu.c). No clearing, and nothing painted behind. */
void tbw_paint_controls(tb_window *w)
{
    paint_window(w);
    tbc_paint_dropdown_menu(w);
}

void tbw_to_front(tb_window *w)
{
    to_front(w);                     /* the window server put it there already */
}

void tbw_paint(void)
{
    tbp->clear();
    /* In text only the front full-screen window shows, with any floating
     * windows in front of it. */
    tb_window *base = tbw_base_window();
    if (base)
        paint_window(base);
    for (tb_window *w = windows; w; w = w->next)
        if (w->shown && (w->flags & TB_WINDOW_FLOATING))
            paint_window(w);
    tbc_paint_dropdown_menu(tb_front_window());
    tbm_paint_open();
    tba_paint();
}

/* ---- Keys ---- */

static bool usable(tb_control *c)
{
    return c && !c->hidden && tbc_takes_keys(c);
}

/* The control that gets keys: keep the one there is, if it can still
 * take them, otherwise the first that can. */
tb_control *tbw_focus(tb_window *w)
{
    if (!usable(w->focus)) {
        w->focus = NULL;
        for (tb_control *c = w->controls; c && !w->focus; c = c->next)
            if (usable(c))
                w->focus = c;
    }
    return w->focus;
}

/* Moves the keys to the next control that takes them (by 1), or the
 * one before (by -1), in the order they were made, going round. */
static int next_control(tb_window *w, tb_control *f, int by)
{
    tb_control *list[64];
    int n = 0, at = 0;
    for (tb_control *c = w->controls; c && n < 64; c = c->next)
        if (usable(c)) {
            if (c == f)
                at = n;
            list[n++] = c;
        }
    if (n)
        tb_focus(list[(at + by + n) % n]);
    return 1;
}

/* A button pressed, a box ticked, a radio set changed. */
static int press(tb_control *c, tb_event *e)
{
    e->kind = TB_EVENT_CONTROL;
    e->control = c;
    e->window = c->window;
    e->item = c->value;
    tbx_invalidate();
    return 2;
}

/* The button Return presses: one made with TB_BUTTON_DEFAULT, or in a
 * dialog the last button. */
tb_control *tbw_default_button(tb_window *w)
{
    tb_control *last = NULL;
    for (tb_control *c = w->controls; c; c = c->next) {
        if (c->kind != TBC_BUTTON || c->hidden)
            continue;
        if (c->flags & TB_BUTTON_DEFAULT)
            return c;
        last = c;
    }
    return w->dialog ? last : NULL;
}

static tb_control *first_tabs(tb_window *w)
{
    for (tb_control *c = w->controls; c; c = c->next)
        if (c->kind == TBC_TABS && !c->hidden && !c->disabled)
            return c;
    return NULL;
}

static int change_tab(tb_control *tabs, int by, tb_window *w, tb_event *e)
{
    int n = 1;
    for (const char *s = tabs->text; *s; s++)
        n += *s == '|';
    tabs->value = (tabs->value + by + n) % n;
    e->kind = TB_EVENT_CONTROL;
    e->control = tabs;
    e->window = w;
    e->item = tabs->value;
    tbx_invalidate();
    return 2;
}

int tbw_key(int key, tb_event *e)
{
    tb_window *w = tb_front_window();
    if (!w)
        return 0;
    int base = GS_KEY_BASE(key);

    int used = tbc_dropdown_key(key, e);   /* an open drop-down menu comes first */
    if (used)
        return used;
    used = tbc_rename_key(w, key, e);    /* then Return or Esc ending a rename */
    if (used)
        return used;

    tb_control *sf = tbw_focus(w);
    if (key == GS_KEY_ESCAPE && tbc_search_clear(sf)) {   /* Esc empties a search box before it closes anything */
        e->kind = TB_EVENT_TEXT;
        e->window = w;
        e->control = sf;
        e->text = sf->te;
        return 2;
    }
    if (key == GS_KEY_ESCAPE && (w->flags & TB_WINDOW_FLOATING) && (w->flags & TB_WINDOW_CLOSE)) {
        e->kind = TB_EVENT_CLOSE;
        e->window = w;
        return 2;
    }

    tb_control *f = tbw_focus(w);
    bool area = f && f->kind == TBC_TEXT && !tbc_field(f);
    if (area && key == (GS_KEY_TAB | GS_KEY_SHIFT))
        return next_control(w, f, 1);    /* Tab types here, so Shift-Tab moves on */
    if (f && f->kind == TBC_TEXT) {
        int used = tbt_key(f->te, key, e);
        if (used)
            tb_cursor_typed();           /* lit while typing (cursor.c) */
        if (used == 2 && f->role)
            tbc_text_changed(f);         /* a combo box's list or a search box's list narrows */
        if (used)
            return used;
        if (f->role == TBC_ROLE_COMBO && base == GS_KEY_DOWN)
            return tbc_combo_open(f);
        /* In a search box the arrows and Return work its list, so a row can
           be found and opened without leaving the words. */
        if (f->role == TBC_ROLE_SEARCH && f->buddy && !f->buddy->hidden && !f->buddy->disabled &&
            (base == GS_KEY_UP || base == GS_KEY_DOWN || base == GS_KEY_PAGE_UP ||
             base == GS_KEY_PAGE_DOWN || key == GS_KEY_RETURN))
            f = f->buddy;
    }
    if (f && f->kind == TBC_BUTTON && (key == ' ' || key == GS_KEY_RETURN))
        return press(f, e);
    if (f && f->kind == TBC_DROPDOWN &&
        (key == ' ' || key == GS_KEY_RETURN || base == GS_KEY_DOWN))
        return tbc_dropdown_open(f, e);
    if (f && f->kind == TBC_CHECK && key == ' ') {
        tb_set_value(f, !f->value);
        return press(f, e);
    }
    if (f && f->kind == TBC_RADIO) {
        int n = 1, to = -1;
        for (const char *s = f->text; s && *s; s++)
            n += *s == '|';
        if (key == ' ')
            to = (f->value + 1) % n;
        else if (base == GS_KEY_LEFT || base == GS_KEY_UP)
            to = f->value > 0 ? f->value - 1 : 0;
        else if (base == GS_KEY_RIGHT || base == GS_KEY_DOWN)
            to = f->value < n - 1 ? f->value + 1 : n - 1;
        if (to >= 0) {
            if (to == f->value)
                return 1;
            tb_set_value(f, to);
            return press(f, e);
        }
    }
    if (f && f->kind == TBC_LIST) {
        int tiles = tbc_grid_columns(f);
        int stride = tiles > 0 ? tiles : 1;
        int visible = f->rows - (f->headings ? 1 : 0);
        int page = tiles > 0 ? (f->at_rows / TBC_TILE_ROWS) * tiles :
                   visible > 1 ? visible - 1 : 1;
        int to = f->value;
        bool free = tbc_free_places(f);
        switch (base) {
        case GS_KEY_LEFT:
        case GS_KEY_RIGHT:
        case GS_KEY_UP:
        case GS_KEY_DOWN:
            if (free) {                      /* the nearest that way */
                to = tbc_free_step(f, to, base);
                break;
            }
            if (base == GS_KEY_UP) to -= stride;
            else if (base == GS_KEY_DOWN) to += stride;
            else if (!tiles) to = -100;
            else to += base == GS_KEY_RIGHT ? 1 : -1;
            break;
        case GS_KEY_PAGE_UP:   to -= page; break;
        case GS_KEY_PAGE_DOWN: to += page; break;
        case GS_KEY_HOME:      to = 0; break;
        case GS_KEY_END:       to = f->count - 1; break;
        case GS_KEY_RETURN:
            if (f->count == 0 || f->value < 0)
                return 1;
            e->kind = TB_EVENT_CONTROL;
            e->control = f;
            e->window = w;
            e->item = f->value;
            return 2;
        default:
            to = -100;
        }
        if (to != -100 && f->several && (key & GS_KEY_SHIFT) && base != GS_KEY_LEFT &&
            base != GS_KEY_RIGHT && f->count > 0) {
            /* Shift and a move stretches the pick from where it started,
             * in text as on the desktop (Paul's choice, 7 Dec 2026), as a
             * Shift-click does. */
            if (to >= f->count) to = f->count - 1;
            if (to < 0) to = 0;
            int from = f->anchor >= 0 && f->anchor < f->count ? f->anchor : f->value;
            int lo = from < to ? from : to, hi = from < to ? to : from;
            for (int i = 0; i < f->count; i++)
                tbc_row_pick(f, i, i >= lo && i <= hi);
            f->anchor = from;
            if (to == f->value)
                return 1;
            f->value = to;
            f->last_click = 0;
            tbx_invalidate();
            e->kind = TB_EVENT_SELECT;
            e->control = f;
            e->window = w;
            e->item = f->value;
            return 2;
        }
        if (to != -100) {
            int was = f->value;
            tbc_row_choose(f, to);
            if (f->value == was)
                return 1;
            e->kind = TB_EVENT_SELECT;   /* the highlight moved */
            e->control = f;
            e->window = w;
            e->item = f->value;
            return 2;
        }
    }

    /* Return presses the default button (a list or text area with the
     * keys used it already). */
    if (key == GS_KEY_RETURN) {
        tb_control *d = tbw_default_button(w);
        if (d && !d->disabled)
            return press(d, e);
        if (d)
            return 0;                /* greyed out: Return does nothing */
    }

    tb_control *tabs = first_tabs(w);
    if (tabs && (base == GS_KEY_LEFT || base == GS_KEY_RIGHT))
        return change_tab(tabs, base == GS_KEY_RIGHT ? 1 : -1, w, e);

    if (base == GS_KEY_TAB) {
        int takers = 0;
        for (tb_control *c = w->controls; c; c = c->next)
            takers += usable(c);
        int by = (key & GS_KEY_SHIFT) ? -1 : 1;
        if (takers < 2)
            return tabs ? change_tab(tabs, by, w, e) : 0;
        return next_control(w, f, by);
    }
    return 0;
}

/* ---- Clicks (on the desktop) ---- */

static int cells_of(const char *s)
{
    int w = 0;
    while (*s)
        w += tbx_char_width(tbx_utf8_next(&s));
    return w;
}

/* The `n`th of "a|b|c", and how many there are. */
static int nth(const char *names, int n, char *out, usize max)
{
    int i = 0;
    const char *s = names ? names : "";
    for (;;) {
        const char *bar = strchr(s, '|');
        usize len = bar ? (usize)(bar - s) : strlen(s);
        if (i == n && out) {
            if (len >= max)
                len = max - 1;
            memcpy(out, s, len);
            out[len] = '\0';
        }
        i++;
        if (!bar)
            return i;
        s = bar + 1;
    }
}

/* ---- The press, for picking several and dragging ----
 * The keys held at a click and where it was, in points; the list row it
 * picked, whether moving now starts a drag (once a press), and whether
 * letting go picks just that row (a click on one of several picked). */
static struct {
    int x, y, mods;
    tb_control *list;
    int row;
    bool armed, collapse;
    tb_control *text;               /* a text area being selected in, by dragging */
    int tx, ty;                     /* its last drag point, in points */
    u64 tick;                       /* when to scroll on, if that's outside it */
} hold;

/* Is this control still there (not disposed)? */
static bool alive(const tb_control *c)
{
    for (tb_window *w = made; c && w; w = w->made_next)
        for (tb_control *k = w->controls; k; k = k->next)
            if (k == c)
                return true;
    return false;
}

void tbw_press_at(int x, int y, int mods)
{
    hold.x = x;
    hold.y = y;
    hold.tx = x;                    /* the drag point starts here: an old one, */
    hold.ty = y;                    /* from an earlier press, would scroll and stretch to it */
    hold.mods = mods;
    hold.list = NULL;
    hold.armed = hold.collapse = false;
    hold.text = NULL;
}

bool tbw_press(tb_control **list, int *x, int *y)
{
    if (!hold.list || !alive(hold.list))
        return false;
    *list = hold.list;
    *x = hold.x;
    *y = hold.y;
    return true;
}

/* Floor division, so a point left of or above the window is a cell
 * before the first. */
static int cell_of(int v, int size)
{
    return v >= 0 ? v / size : -((size - 1 - v) / size);
}

void tbw_cell_from(const tb_control *c, int row, int col, int x, int y, int *r, int *k)
{
    if (c->window && c->window->points) {
        *r = cell_of(y - c->oy, TBX_CELL_H);
        *k = cell_of(x - c->ox, TBX_CELL_W);
    } else {
        *r = row;
        *k = col;
    }
}

/* Whether a point is on a control: a cell window's by the cells it was
 * painted in, a points window's by its box. */
static bool on_control(const tb_control *c, int row, int col, int x, int y)
{
    if (c->window && c->window->points)
        return x >= c->x && x < c->x + c->width && y >= c->y && y < c->y + c->height;
    return c->at_rows > 0 && c->at_columns > 0 &&
           row >= c->at_row && row < c->at_row + c->at_rows &&
           col >= c->at_column && col < c->at_column + c->at_columns;
}

/* The cell within a control a point on it is in; a point in a points
 * control's box but past its cells counts as the nearest. */
static void cell_within(const tb_control *c, int row, int col, int x, int y, int *dr, int *dc)
{
    tbw_cell_from(c, row, col, x, y, dr, dc);
    *dr -= c->at_row;
    *dc -= c->at_column;
    if (*dr >= c->at_rows) *dr = c->at_rows - 1;
    if (*dc >= c->at_columns) *dc = c->at_columns - 1;
    if (*dr < 0) *dr = 0;
    if (*dc < 0) *dc = 0;
}

/* Whether a point is in the right half of its cell, counted from a
 * control's origin: a text click there goes after the letter. */
static bool right_half(const tb_control *c, int x)
{
    int v = x - c->ox;
    return v - cell_of(v, TBX_CELL_W) * TBX_CELL_W >= TBX_CELL_W / 2;
}

/* A point's cell in a text area, counted from its first (its row and
 * column may be outside it, as when selecting past its edge). */
static void text_cell(const tb_control *c, int x, int y, int *r, int *k)
{
    *r = cell_of(y - c->oy, TBX_CELL_H) - c->at_row;
    *k = cell_of(x - c->ox, TBX_CELL_W) - c->at_column;
}

/* A button pressed with the pointer: lit while held over it, and pressed
 * when let go there; let go anywhere else, nothing happens (Paul, 10 Dec
 * 2026, as on a Mac). Keys still press at once. */
static bool on_control(const tb_control *c, int row, int col, int x, int y);
static int press(tb_control *c, tb_event *e);
static tb_control *held_button;
static bool held_over;

static u64 held_at;                     /* when it was pressed (gs_uptime) */

bool tbw_button_held(const tb_control *c)
{
    return c && c == held_button && held_over;
}

bool tbw_button_hover(const tb_control *c)
{
    if (!c || !tbx_pointer.on || tbx_pointer.alert || tbx_pointer.window != c->window || c->disabled)
        return false;
    int x = tbx_pointer.x, y = tbx_pointer.y;
    return on_control(c, y / TBX_CELL_H, x / TBX_CELL_W, x, y);
}

int tbw_moved(int x, int y, tb_event *e)
{
    if (held_button) {
        if (!alive(held_button)) {
            held_button = NULL;
            return 0;
        }
        bool over = on_control(held_button, y / TBX_CELL_H, x / TBX_CELL_W, x, y);
        if (over != held_over) {
            held_over = over;
            tbx_invalidate();
        }
        return 1;
    }
    if (hold.text) {                        /* selecting text: the selection follows */
        tb_control *c = hold.text;
        if (!alive(c) || c->hidden || c->kind != TBC_TEXT) {
            hold.text = NULL;
            return 0;
        }
        int r, k;
        text_cell(c, x, y, &r, &k);
        tbt_drag(c->te, r, k, right_half(c, x));
        hold.tx = x;
        hold.ty = y;
        hold.tick = gs_uptime() + 50;
        return 1;
    }
    if (!hold.armed || !alive(hold.list))
        return 0;
    if (x - hold.x < 4 && hold.x - x < 4 && y - hold.y < 4 && hold.y - y < 4)
        return 1;
    hold.armed = hold.collapse = false;    /* one drag a press */
    e->kind = TB_EVENT_DRAG_START;
    e->control = hold.list;
    e->window = hold.list->window;
    e->item = hold.row;
    return 2;
}

/* Selecting text with the pointer held still past the area's edge:
 * how long until it scrolls on (TB_FOREVER if it doesn't), and the
 * scroll itself, every 50 ms. Each time the selection reaches to the
 * same distance past the edge again, so it goes faster further out. */
static bool past_edge(void)
{
    tb_control *c = hold.text;
    if (!c)
        return false;
    if (!alive(c) || c->hidden || c->kind != TBC_TEXT) {
        hold.text = NULL;
        return false;
    }
    int r, col;
    text_cell(c, hold.tx, hold.ty, &r, &col);
    return r < 0 || r >= c->at_rows || col < 0 || col >= c->at_columns;
}

u64 tbw_scroll_wait(void)
{
    if (!past_edge())
        return TB_FOREVER;
    u64 now = gs_uptime();
    return hold.tick > now ? hold.tick - now : 0;
}

bool tbw_scroll_tick(void)
{
    if (!past_edge() || gs_uptime() < hold.tick)
        return false;
    tb_control *c = hold.text;
    int r, k;
    text_cell(c, hold.tx, hold.ty, &r, &k);
    tbt_drag(c->te, r, k, right_half(c, hold.tx));
    hold.tick = gs_uptime() + 50;
    return true;
}

int tbw_let_go(tb_event *e)
{
    if (held_button) {
        tb_control *c = held_button;
        bool over = held_over;
        /* A quick click: shown pressed a moment before it fires, or
         * it would never be seen. */
        u64 shown = gs_uptime() - held_at;
        if (over && shown < 90) {
            tbx_invalidate();
            tbx_paint_and_send();
            gs_sleep(90 - shown);
        }
        held_button = NULL;
        tbx_invalidate();
        if (alive(c) && over && !c->hidden && !c->disabled)
            return press(c, e);
        return 1;
    }
    tb_control *l = hold.list;
    bool collapse = hold.collapse && alive(l) && hold.row < l->count;
    hold.list = NULL;
    hold.text = NULL;
    hold.armed = hold.collapse = false;
    if (!collapse)
        return 0;
    tbc_row_choose(l, hold.row);
    e->kind = TB_EVENT_SELECT;
    e->control = l;
    e->window = l->window;
    e->item = l->value;
    return 2;
}

/* The row of a list at a cell within it (`x`, `y`: the point, in the
 * surface, for tiles where they're put): -1 for none, -2 for the headings. */
static int row_at(tb_control *c, int dr, int dc, int x, int y)
{
    if (tbc_free_places(c))
        return tbc_free_row_at(c, x, y);
    int tiles = tbc_grid_columns(c);
    int at = dr - (c->headings ? 1 : 0);
    if (tiles) {
        int x = dc / TBC_TILE_COLUMNS;
        int y = dr / TBC_TILE_ROWS;
        if (x >= tiles || y >= c->at_rows / TBC_TILE_ROWS)
            return -1;
        at = y * tiles + x;
    }
    if (at < 0)
        return -2;
    int row = c->top + at;
    return row < c->count ? row : -1;
}

/* A click on a row of a list that picks several, with Shift or the
 * system key: a range, or one row more or less. */
static void pick_with_keys(tb_control *c, int row)
{
    c->last_click = 0;
    if (hold.mods & 1) {                    /* Shift: from the last row clicked */
        int from = c->anchor >= 0 && c->anchor < c->count ? c->anchor : row;
        int lo = from < row ? from : row, hi = from < row ? row : from;
        bool keep = TBX_COMMAND_MODS(hold.mods);  /* both: add the range */
        for (int i = 0; i < c->count; i++)
            if (i >= lo && i <= hi)
                tbc_row_pick(c, i, true);
            else if (!keep)
                tbc_row_pick(c, i, false);
    } else {
        tbc_row_pick(c, row, !c->items[row].picked);
        c->anchor = row;
    }
    c->value = row;
    tbx_invalidate();
}

/* What a click does to a control: as a key would, at the place clicked
 * (`dr`, `dc`: the cell within the control). */
static int click_control(tb_control *c, int dr, int dc, bool focus_only, tb_event *e)
{
    if (focus_only && c->kind != TBC_LIST)
        return 1;
    char name[64];
    switch (c->kind) {
    case TBC_BUTTON:
        tb_focus(c);
        held_button = c;                 /* pressed when let go over it (tbw_let_go) */
        held_over = true;
        held_at = gs_uptime();
        tbx_invalidate();
        return 1;
    case TBC_CHECK:
        tb_focus(c);
        tb_set_value(c, !c->value);
        return press(c, e);
    case TBC_RADIO: {
        tb_focus(c);
        int n = nth(c->text, -1, NULL, 0), to = -1;
        if (c->flags & TB_RADIO_DOWN) {
            to = dr < n ? dr : -1;
        } else {
            int x = 0;                       /* as painted: symbol, "  name ", a space */
            for (int i = 0; i < n && to < 0; i++) {
                nth(c->text, i, name, sizeof(name));
                int width = cells_of(name) + 4;
                if (dc < x + width)
                    to = i;
                x += width + 1;
            }
        }
        if (to < 0 || to == c->value)
            return 1;
        tb_set_value(c, to);
        return press(c, e);
    }
    case TBC_DROPDOWN:
        tb_focus(c);
        return tbc_dropdown_open(c, e);
    case TBC_TABS: {
        int n = nth(c->text, -1, NULL, 0), x = 0;
        for (int i = 0; i < n; i++) {
            nth(c->text, i, name, sizeof(name));
            int width = cells_of(name);
            if (dc < x + width + 2) {
                if (i == c->value)
                    return 1;
                c->value = i;
                e->kind = TB_EVENT_CONTROL;
                e->control = c;
                e->window = c->window;
                e->item = i;
                tbx_invalidate();
                return 2;
            }
            x += width + 2;
        }
        return 1;
    }
    case TBC_LIST: {
        if (!focus_only)
            tb_focus(c);
        int row = row_at(c, dr, dc, hold.x, hold.y);
        if (row == -1)
            return 1;
        if (row == -2) {
            if (focus_only || !c->clickable_headers)
                return 1;
            int column = tbc_list_column_at(c, dc);
            if (column < 0)
                return 1;
            e->kind = TB_EVENT_COLUMN;
            e->control = c;
            e->window = c->window;
            e->item = column;
            return 2;
        }
        e->control = c;
        e->window = c->window;
        e->item = row;
        hold.list = c;
        hold.row = row;
        if (focus_only) {
            /* The click that brought its window forward picks nothing, but
             * rows already picked can be dragged from it. */
            hold.armed = c->drags && tbc_row_picked(c, row);
            if (!c->double_click)
                return 1;
        }
        if (c->several && !focus_only && ((hold.mods & 1) || TBX_COMMAND_MODS(hold.mods))) {
            pick_with_keys(c, row);
            hold.armed = c->drags && c->items[row].picked;
            e->kind = TB_EVENT_SELECT;
            return 2;
        }
        /* A press on one of several picked keeps them all until it's let go. */
        bool keep = c->several && !focus_only && c->items[row].picked &&
                    tbc_rows_picked(c) > 1;
        hold.collapse = keep;
        if (!focus_only)
            hold.armed = c->drags;
        if (c->double_click) {
            u64 now = gs_uptime();
            bool twice = !focus_only && c->last_click && c->last_click == click_sequence - 1 &&
                         row == c->click_row && now - c->click_time <= 500;
            if (twice) {
                hold.armed = false;         /* opening, not dragging */
                if (keep) {
                    c->value = c->anchor = row;  /* opens them all: they stay picked */
                    hold.collapse = false;
                } else {
                    tbc_row_choose(c, row);
                }
                e->kind = TB_EVENT_CONTROL;
                return 2;
            }
            if (keep)
                c->value = c->anchor = row;
            else if (!focus_only)
                tbc_row_choose(c, row);
            c->last_click = click_sequence;
            c->click_time = now;
            c->click_row = row;
            if (focus_only)
                return 1;
        } else if (row == c->value && !keep) {
            e->kind = TB_EVENT_CONTROL;
            return 2;
        } else if (keep) {
            c->value = c->anchor = row;
        } else {
            tbc_row_choose(c, row);
        }
        e->kind = TB_EVENT_SELECT;
        return 2;
    }
    case TBC_TEXT:
        if (tbc_takes_keys(c))
            c->window->focus = c;            /* not tb_focus: a field's would pick all of it */
        if (c->role && tbc_field_click(c, dc)) {   /* a combo box's mark, a search box's clear button */
            tbx_invalidate();
            if (c->role != TBC_ROLE_SEARCH)
                return 1;
            e->kind = TB_EVENT_TEXT;         /* emptied */
            e->window = c->window;
            e->control = c;
            e->text = c->te;
            return 2;
        }
        {
            usize line = tbt_margin_line(c->te, dr, dc);   /* on the line numbers: stop points */
            if (line) {
                e->kind = TB_EVENT_MARGIN;
                e->window = c->window;
                e->control = c;
                e->text = c->te;
                e->item = (int)line;
                return 2;
            }
        }
        tbt_click(c->te, dr, dc, hold.mods, right_half(c, hold.x));
        hold.text = c;                       /* dragging from here selects */
        return 1;
    default:
        return 0;
    }
}

/* The control a click lands on: the last made (drawn on top) of those
 * that take clicks; labels and bars don't. */
int tbw_click(tb_window *w, int row, int col, int x, int y, bool focus_only, tb_event *e)
{
    tbw_cancel_click();
    if (!w)
        return 0;
    tb_control *hit = NULL;
    for (tb_control *c = w->controls; c; c = c->next) {
        if (c->hidden || c->disabled || c->kind == TBC_LABEL || c->kind == TBC_BAR)
            continue;
        if (on_control(c, row, col, x, y))
            hit = c;
    }
    if (!hit)
        return 0;
    int dr, dc;
    cell_within(hit, row, col, x, y, &dr, &dc);
    return click_control(hit, dr, dc, focus_only, e);
}

/* ---- Labels: their text can be picked and copied (pick.c) ---- */

static tb_control *label_at(tb_window *w, int row, struct tbk_line *l, int x, int y)
{
    if (!w)
        return NULL;
    tb_control *hit = NULL;
    for (tb_control *c = w->controls; c; c = c->next) {
        if (c->kind != TBC_LABEL || c->hidden || !c->text || !*c->text ||
            c->at_rows <= 0 || c->at_columns <= 0 || row != c->at_row)
            continue;
        struct tbk_line one = { c->at_row, c->at_column, c->at_columns, 0, (int)strlen(c->text) };
        if (x >= c->at_column * 8 && x < (c->at_column + c->at_columns) * 8) {
            hit = c;
            *l = one;
        }
    }
    (void)y;
    return hit;
}

bool tbw_label_press(tb_window *w, int row, int x, int y, int mods)
{
    struct tbk_line l;
    tb_control *c = label_at(w, row, &l, x, y);
    return c && tbk_press(c, c->text, &l, 1, x, y, mods);
}

static tb_control *menu_label;               /* the label the right-click menu is for */

bool tbw_label_menu(tb_window *w, int row, int col, int x, int y)
{
    menu_label = NULL;
    struct tbk_line l;
    tb_control *c = label_at(w, row, &l, x, y);
    if (!c || !tbk_right_click(c, c->text, &l, 1, x, y))
        return false;
    tb_event click;
    memset(&click, 0, sizeof(click));
    click.kind = TB_EVENT_CONTEXT;
    click.window = w;
    click.rows = row;
    click.columns = col;
    click.x = x;
    click.y = y;
    tb_context_menu(&click, tbk_any() ? "Copy|-|Select All" : "!Copy|-|Select All");
    menu_label = c;
    tbx_invalidate();
    return true;
}

bool tbw_label_menu_choice(int item)
{
    tb_control *c = menu_label;
    menu_label = NULL;
    if (!c)
        return false;
    if (tbk_owns(c)) {
        if (item == 0)
            tbk_copy();
        else if (item == 2)
            tbk_select_all();
    }
    tbx_invalidate();
    return true;
}

/* Where the I-beam goes over a window's labels. */
int tbw_label_areas(tb_window *w, struct ws_text_area *out, int room)
{
    int n = 0;
    for (tb_control *c = w->controls; c && n < room; c = c->next) {
        if (c->kind != TBC_LABEL || c->hidden || !c->text || c->at_rows <= 0 || c->at_columns <= 0)
            continue;
        struct tbk_line l = { c->at_row, c->at_column, c->at_columns, 0, (int)strlen(c->text) };
        n += tbk_areas(c->text, &l, 1, out + n, room - n);
    }
    return n;
}

/* ---- The right-click menu for text (desktop-spec, question 88) ---- */

static tb_control *menu_text;                /* the text area its menu is for, or NULL */

bool tbw_text_menu(tb_window *w, int row, int col, int x, int y)
{
    menu_text = NULL;
    if (!w)
        return false;
    tb_control *hit = NULL;
    for (tb_control *c = w->controls; c; c = c->next) {
        if (c->hidden || c->disabled || c->kind == TBC_LABEL || c->kind == TBC_BAR)
            continue;
        if (on_control(c, row, col, x, y))
            hit = c;
    }
    if (!hit || hit->kind != TBC_TEXT || !hit->te)
        return false;
    if (tbc_takes_keys(hit))
        w->focus = hit;
    tb_text *t = hit->te;
    int dr, dc;
    cell_within(hit, row, col, x, y, &dr, &dc);
    tbt_right_click(t, dr, dc, right_half(hit, x));
    int flags = tb_text_get_flags(t);
    bool picked = tb_text_selected(t) > 0;
    bool fixed = flags & TB_TEXT_READ_ONLY, hidden = flags & TB_TEXT_HIDDEN;
    bool paste = !fixed && tbt_scrap_has_text();
    char names[80];
    snprintf(names, sizeof(names), "%sCut|%sCopy|%sPaste|-|Select All",
             !picked || fixed || hidden ? "!" : "", !picked || hidden ? "!" : "", paste ? "" : "!");
    tb_event click;
    memset(&click, 0, sizeof(click));
    click.kind = TB_EVENT_CONTEXT;
    click.window = w;
    click.rows = row;
    click.columns = col;
    click.x = x;
    click.y = y;
    tb_context_menu(&click, names);
    menu_text = hit;
    tbx_invalidate();
    return true;
}

bool tbw_text_menu_choice(int item, tb_event *e)
{
    tb_control *c = menu_text;
    menu_text = NULL;
    if (!c)
        return false;
    if (!alive(c) || c->kind != TBC_TEXT || !c->te)
        return true;
    tb_text *t = c->te;
    bool changed = false;
    switch (item) {
    case 0: changed = tb_text_selected(t) > 0; tb_text_cut(t); break;
    case 1: tb_text_copy(t); break;
    case 2: tb_text_paste(t); changed = true; break;   /* only offered with text to paste */
    case 4: tb_text_select_all(t); break;
    }
    tbx_invalidate();
    if (changed) {
        e->kind = TB_EVENT_TEXT;
        e->window = c->window;
        e->control = c;
        e->text = t;
    }
    return true;
}

/* ---- A drag over a window ----
 * What the program was last asked about, so it's asked again only when
 * the row under the pointer (or the system key) changes; and the row
 * lit, if it said yes. */
static struct {
    tb_window *w;
    tb_control *c;
    int item;
    bool flip;
} over;
static tb_control *lit;

static void light(tb_control *c, int row)
{
    if (lit && alive(lit) && lit->target != -1) {
        lit->target = -1;
        tbx_invalidate();
    }
    lit = c;
    if (c && c->target != row) {
        c->target = row;
        tbx_invalidate();
    }
}

/* The wheel, over a cell of a window's surface: the list or text area
 * there scrolls, 3 rows a click (Paul, 7 Dec 2026). Up and down only for
 * now. True if something moved. */
#define WHEEL_ROWS 3
#define WHEEL_COLUMNS 4             /* text slides by the character, 4 a click */
bool tbw_wheel(tb_window *w, int row, int col, int x, int y, int across, int down)
{
    tb_control *hit = NULL;
    for (tb_control *c = w ? w->controls : NULL; c; c = c->next)
        if (!c->hidden && on_control(c, row, col, x, y))
            hit = c;
    if (!hit || (!down && !across))
        return false;
    if (hit->kind == TBC_LIST) {
        bool moved = across && tbc_list_wheel_across(hit, across);
        return (down && tbc_list_wheel(hit, down * WHEEL_ROWS)) || moved;
    }
    if (hit->kind == TBC_TEXT && hit->te) {
        bool moved = across && tbt_wheel_across(hit->te, across * WHEEL_COLUMNS);
        return (down && tbt_wheel(hit->te, down * WHEEL_ROWS)) || moved;
    }
    return false;
}

/* The list, and its row, at a cell of a window's surface (`x`, `y`: the
 * point, in points). */
tb_control *tbw_list_at(tb_window *w, int row, int col, int x, int y, int *item)
{
    tb_control *hit = NULL;
    for (tb_control *c = w ? w->controls : NULL; c; c = c->next)
        if (!c->hidden && on_control(c, row, col, x, y))
            hit = c;
    *item = -1;
    if (!hit || hit->kind != TBC_LIST || hit->disabled)
        return NULL;
    int dr, dc;
    cell_within(hit, row, col, x, y, &dr, &dc);
    int r = row_at(hit, dr, dc, x, y);
    *item = r >= 0 ? r : -1;
    return hit;
}

static tb_control *drag_from;
static int drag_x, drag_y;                   /* where its press was, in the surface */

/* Its own tiles over an empty spot of a list of tiles where they're put
 * (or over one of themselves): they'd be put there. */
static bool placing(tb_control *c, int item)
{
    return c && c == drag_from && tbc_free_places(c) && (item < 0 || tbc_row_picked(c, item));
}

int tbw_drag_over(tb_window *w, int row, int col, int x, int y, int mods, tb_event *e)
{
    int item;
    tb_control *c = tbw_list_at(w, row, col, x, y, &item);
    bool flip = TBX_COMMAND_MODS(mods);
    if (over.w == w && over.c == c && over.item == item && over.flip == flip)
        return 1;                            /* the window server keeps the answer */
    light(NULL, -1);
    if (over.w == w)
        tbg_drag_answer(w, TB_DRAG_NO);      /* no, until it answers for this place */
    over.w = w;
    over.c = c;
    over.item = item;
    over.flip = flip;
    if (placing(c, item)) {                  /* the Toolbox's own answer */
        tbg_drag_answer(w, TB_DRAG_MOVE);
        return 1;
    }
    e->kind = TB_EVENT_DRAG_OVER;
    e->window = w;
    e->control = c;
    e->item = item;
    e->flip = flip;
    return 2;
}

void tbw_drag_left(void)
{
    light(NULL, -1);
    over.w = NULL;
}

int tbw_drop(tb_window *w, int row, int col, int x, int y, int mods, int how, tb_event *e)
{
    int item;
    tb_control *c = tbw_list_at(w, row, col, x, y, &item);
    tbw_drag_left();
    e->x = x;
    e->y = y;
    if (placing(c, item)) {
        tbc_free_move_picked(c, x - drag_x, y - drag_y);
        e->kind = TB_EVENT_PLACED;
        e->window = w;
        e->control = c;
        e->item = -1;
        e->x = x - drag_x;
        e->y = y - drag_y;
        return 2;
    }
    e->kind = TB_EVENT_DROP;
    e->window = w;
    e->control = c;
    e->item = item;
    e->flip = TBX_COMMAND_MODS(mods);
    e->how = how;
    return 2;
}

void tbw_drag_done(int how, tb_event *e)
{
    e->kind = TB_EVENT_DRAG_DONE;
    e->control = alive(drag_from) ? drag_from : NULL;
    e->window = e->control ? e->control->window : NULL;
    e->item = -1;
    e->how = how;
    drag_from = NULL;
}

void tb_drag_answer(int how, int row)
{
    if (!over.w || how < TB_DRAG_NO || how > TB_DRAG_OPEN)
        return;
    tbg_drag_answer(over.w, how);
    bool on = how != TB_DRAG_NO && over.c && row >= 0 && row < over.c->count;
    light(on ? over.c : NULL, row);
}

bool tb_start_drag(tb_control *list, int count, const char *const *paths, const u8 (*ids)[16])
{
    tb_control *l;
    int x, y;
    tbx_needs_desktop();
    if (!tbx_graphics || !list || count <= 0 || !paths || !tbw_press(&l, &x, &y) || l != list)
        return false;
    if (!tbg_start_drag(list, x, y, count, paths, ids))
        return false;
    drag_from = list;
    drag_x = x;
    drag_y = y;
    hold.collapse = false;
    return true;
}

int tb_drag_count(void)
{
    return tbx_graphics ? tbg_drop_count() : 0;
}

const char *tb_drag_file(int i, u8 id[16])
{
    return tbx_graphics ? tbg_drop_file(i, id) : NULL;
}

void tb_redraw_window(tb_window *w)
{
    w->frame++;
    w->whole = true;
    tbx_invalidate();
}

/* Adds a box (x0, y0 to x1, y1, just past) to r, kept the same way. */
void tbx_rect_add(int *r, int x0, int y0, int x1, int y1)
{
    if (x1 <= x0 || y1 <= y0)
        return;
    if (r[2] <= r[0]) {
        r[0] = x0, r[1] = y0, r[2] = x1, r[3] = y1;
        return;
    }
    if (x0 < r[0]) r[0] = x0;
    if (y0 < r[1]) r[1] = y0;
    if (x1 > r[2]) r[2] = x1;
    if (y1 > r[3]) r[3] = y1;
}

void tb_redraw_part(tb_window *w, int x, int y, int width, int height)
{
    w->frame++;
    tbx_rect_add(w->part, x, y, x + width, y + height);
    tbx_invalidate();
}

void tb_set_back_painter(tb_window *w, void (*paint)(tb_window *, struct ink_canvas *))
{
    tbx_needs_desktop();
    w->paint_behind = paint;
    tb_redraw_window(w);
}

void tb_set_painter(tb_window *w, void (*paint)(struct ink_canvas *))
{
    tbx_needs_desktop();
    w->paint = paint;
    tb_redraw_window(w);
}

bool tb_window_background(const tb_window *w)
{
    return w->background;
}
