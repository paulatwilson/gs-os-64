/* The Toolbox's Control Manager, text version (text areas are
 * TextEdit's, in textedit.c; keys are handled in window.c).
 *
 *   Tabs       Tasks  Shells  Activity    the current one white and underlined
 *   List       rows with a blue highlight bar, columns, a grey heading row
 *   Bar        ██████░░░░  60%
 *   Label      text
 *   Button     [ Cancel ]  [< Find >]     the default has < >
 *   Check box  [x] Match case
 *   Radio set  (•) Down  ( ) Up
 *   Text field [notes.txt____]            a one-line TextEdit area
 *   Drop-down      sam ▾                     opens a small menu of choices
 *
 * The control with the keys shows black on blue (a text field shows its
 * cursor and white brackets instead). */

#include "tb_private.h"

/* A new control at the end of its window's list. */
static int controls_made;

/* A button's style, as drawing flags. */
static int style_of(const tb_control *c)
{
    return c->style == TB_BUTTON_STYLE_GO ? TBP_GO : c->style == TB_BUTTON_STYLE_TOOL ? TBP_TOOL : 0;
}

static tb_control *add_control(tb_window *w, int kind)
{
    tb_control *c = calloc(1, sizeof(*c));
    if (!c)
        return NULL;
    c->made = ++controls_made;
    c->kind = kind;
    c->window = w;
    c->colour = TB_DEFAULT;
    tb_control **p = &w->controls;
    while (*p)
        p = &(*p)->next;
    *p = c;
    tbx_invalidate();
    return c;
}

/* One placed in cells: not in a points window. */
tb_control *tbc_new(tb_window *w, int kind, int row, int col, int rows, int cols)
{
    if (w->points)
        return NULL;
    tb_control *c = add_control(w, kind);
    if (c) {
        c->row = row;
        c->column = col;
        c->rows = rows;
        c->columns = cols;
    }
    return c;
}

/* One placed in points, in a points window only (tb_new_window_at);
 * the caller gives it its box with tb_move_at once it's set up. */
tb_control *tbc_new_at(tb_window *w, int kind)
{
    return w && w->points ? add_control(w, kind) : NULL;
}

/* One with text (a name, or names "a|b"), its flags, and its box. */
static tb_control *new_at(tb_window *w, int kind, int x, int y, int width, int height,
                          const char *text, int flags)
{
    tb_control *c = tbc_new_at(w, kind);
    if (c) {
        c->text = tbx_strdup(text ? text : "");
        c->flags = flags;
        tb_move_at(c, x, y, width, height);
    }
    return c;
}

tb_control *tb_new_label_at(tb_window *w, int x, int y, int width, int height, const char *text)
{
    return new_at(w, TBC_LABEL, x, y, width, height, text, 0);
}

tb_control *tb_new_button_at(tb_window *w, int x, int y, int width, int height,
                             const char *name, int flags)
{
    return new_at(w, TBC_BUTTON, x, y, width, height, name, flags);
}

tb_control *tb_new_tabs_at(tb_window *w, int x, int y, int width, int height, const char *names)
{
    return new_at(w, TBC_TABS, x, y, width, height, names, 0);
}

tb_control *tb_new_bar_at(tb_window *w, int x, int y, int width, int height)
{
    return new_at(w, TBC_BAR, x, y, width, height, NULL, 0);
}

tb_control *tb_new_check_at(tb_window *w, int x, int y, int width, int height, const char *name)
{
    return new_at(w, TBC_CHECK, x, y, width, height, name, 0);
}

tb_control *tb_new_radio_at(tb_window *w, int x, int y, int width, int height,
                            const char *names, int flags)
{
    return new_at(w, TBC_RADIO, x, y, width, height, names, flags);
}

tb_control *tb_new_dropdown_at(tb_window *w, int x, int y, int width, int height, const char *names)
{
    return new_at(w, TBC_DROPDOWN, x, y, width, height, names, 0);
}

tb_control *tb_new_field_at(tb_window *w, int x, int y, int width, int height, const char *text)
{
    tb_text *t = tb_new_text_at(w, x, y, width, height, TB_TEXT_SINGLE_LINE);
    if (t && text)
        tb_text_set(t, text, strlen(text));
    return t ? tb_text_control(t) : NULL;
}

tb_control *tb_new_password_field_at(tb_window *w, int x, int y, int width, int height)
{
    tb_text *t = tb_new_text_at(w, x, y, width, height, TB_TEXT_SINGLE_LINE | TB_TEXT_HIDDEN);
    return t ? tb_text_control(t) : NULL;
}

/* Counts the |-separated names in `names`. */
static int count_names(const char *names)
{
    int n = 1;
    for (const char *s = names; *s; s++)
        n += *s == '|';
    return n;
}

/* A points control's cells, from its origin (tb_control's ox and oy):
 * as many columns as fit its box (a field's inside its ends, a cell
 * either side), and its lines: as many as fit for a list or text area,
 * a radio set's choices one to a line with TB_RADIO_DOWN, otherwise
 * one; the lines sit in the middle of the box. */
static void cells_at(tb_control *c)
{
    int inset = tbc_field(c) ? 1 : 0;
    int left = inset;                /* a search box's words start past its glass */
    if (c->kind == TBC_TEXT && c->role == TBC_ROLE_SEARCH)
        left = 3;
    int lines = 1;
    if (c->kind == TBC_LIST || (c->kind == TBC_TEXT && !inset))
        lines = c->height / TBX_CELL_H;
    else if (c->kind == TBC_RADIO && (c->flags & TB_RADIO_DOWN))
        lines = count_names(c->text);
    c->row = c->column = 0;
    c->rows = lines > 0 ? lines : 1;
    c->columns = c->width / TBX_CELL_W - left - inset;
    if (c->columns < 1)
        c->columns = 1;
    c->ox = c->x + left * TBX_CELL_W;
    c->oy = c->y + (c->height - c->rows * TBX_CELL_H) / 2;
}

void tb_move_at(tb_control *c, int x, int y, int width, int height)
{
    if (!c || !c->window->points)
        return;
    c->x = x;
    c->y = y;
    c->width = width > 0 ? width : 0;
    c->height = height > 0 ? height : 0;
    cells_at(c);
    tbx_invalidate();
}

/* The width of some UTF-8 text in columns. */
static int text_width(const char *s, const char *end)
{
    int w = 0;
    while (*s && (!end || s < end))
        w += tbx_char_width(tbx_utf8_next(&s));
    return w;
}

/* Frees a control and everything it owns. It must already be off its
 * window's list (window.c does that). */
static tb_control *pop;              /* the drop-down whose menu is open */
static tb_control context;
static int pop_pick, pop_top;
static int pop_at_top, pop_at_left, pop_at_rows, pop_at_width;   /* where its menu was painted */

const char *tbx_match;               /* letters to light while painting (tb_private.h) */
#define COMBO_MOST 256
static int combo_map[COMBO_MOST], combo_n;   /* the open combo box's names that match: where in its names */
static void unnarrow(tb_control *l);
static int shown_choice(tb_control *l);

void tbc_free(tb_control *c)
{
    tbk_forget(c);
    if (pop == c)
        pop = NULL;
    if (c->role == TBC_ROLE_SEARCH && c->buddy) {   /* its list goes back to all its rows */
        unnarrow(c->buddy);
        c->buddy->buddy = NULL;
    }
    if (c->kind == TBC_LIST && c->buddy)
        c->buddy->buddy = NULL;
    free(c->text);
    free(c->headings);
    free(c->names);
    free(c->matching);
    free(c->map);
    if (c->full) {                       /* narrowed: the shown rows share their text */
        for (int i = 0; i < c->full_count; i++)
            free(c->full[i].text);
        free(c->full);
    } else {
        for (int i = 0; i < c->count; i++)
            free(c->items[i].text);
    }
    free(c->items);
    if (c->te)
        tbt_free(c->te);
    tbe_design_forget(c);
    free(c);
}

tb_control *tb_new_label(tb_window *w, int row, int col, int cols, const char *text)
{
    tb_control *c = tbc_new(w, TBC_LABEL, row, col, 1, cols);
    if (c)
        c->text = tbx_strdup(text);
    return c;
}

tb_control *tb_new_tabs(tb_window *w, int row, int col, const char *names)
{
    /* Its width: the names, two spaces apart. */
    int width = text_width(names, NULL);
    for (const char *s = names; *s; s++)
        if (*s == '|')
            width += 1;              /* "|" counts 1 already: two spaces */
    tb_control *c = tbc_new(w, TBC_TABS, row, col, 1, width);
    if (c)
        c->text = tbx_strdup(names);
    return c;
}

tb_control *tb_new_bar(tb_window *w, int row, int col, int cols)
{
    return tbc_new(w, TBC_BAR, row, col, 1, cols);
}

/* Copies the n-th |-separated name into out. */
static void nth_name(const char *names, int n, char *out, usize max)
{
    const char *s = names;
    for (int i = 0; i < n && s; i++) {
        s = strchr(s, '|');
        if (s)
            s++;
    }
    usize len = 0;
    if (s)
        while (s[len] && s[len] != '|')
            len++;
    if (len >= max)
        len = max - 1;
    if (s)
        memcpy(out, s, len);
    out[len] = '\0';
}

tb_control *tb_new_button(tb_window *w, int row, int col, const char *name, int flags)
{
    tb_control *c = tbc_new(w, TBC_BUTTON, row, col, 1, 0);
    if (c) {
        c->text = tbx_strdup(name);
        c->flags = flags;
        c->columns = tbc_button_width(c);
    }
    return c;
}

tb_control *tb_new_check(tb_window *w, int row, int col, const char *name)
{
    tb_control *c = tbc_new(w, TBC_CHECK, row, col, 1, 4 + text_width(name, NULL));
    if (c)
        c->text = tbx_strdup(name);
    return c;
}

/* Across: "(•) Spaces  ( ) Tabs". Down: one to a row. */
static void radio_size(tb_control *c)
{
    int n = count_names(c->text), widest = 0, across = 0;
    for (int i = 0; i < n; i++) {
        char name[64];
        nth_name(c->text, i, name, sizeof(name));
        int w = 4 + text_width(name, NULL);
        widest = w > widest ? w : widest;
        across += w + (i ? 2 : 0);
    }
    bool down = c->flags & TB_RADIO_DOWN;
    c->rows = down ? n : 1;
    c->columns = down ? widest : across;
}

tb_control *tb_new_radio(tb_window *w, int row, int col, const char *names, int flags)
{
    tb_control *c = tbc_new(w, TBC_RADIO, row, col, 1, 1);
    if (c) {
        c->text = tbx_strdup(names);
        c->flags = flags;
        if (c->text)
            radio_size(c);
    }
    return c;
}

/* The text area sits inside the brackets, so it's 2 narrower. */
tb_control *tb_new_field(tb_window *w, int row, int col, int cols, const char *text)
{
    if (cols < 3)
        cols = 3;
    tb_text *t = tb_new_text(w, row, col + 1, 1, cols - 2, TB_TEXT_SINGLE_LINE);
    if (!t)
        return NULL;
    if (text)
        tb_text_set(t, text, strlen(text));
    return tb_text_control(t);
}

tb_control *tb_new_password_field(tb_window *w, int row, int col, int cols)
{
    if (cols < 3)
        cols = 3;
    tb_text *t = tb_new_text(w, row, col + 1, 1, cols - 2, TB_TEXT_SINGLE_LINE | TB_TEXT_HIDDEN);
    return t ? tb_text_control(t) : NULL;
}

/* ---- Combo boxes and search boxes (Paul, 10 Dec 2026) ----
 * Both are one-line fields with a role. A combo box keeps its names; a
 * search box narrows a list to the rows holding what's typed. */

/* Where m (lower case already, or not: case is ignored) first is in s. */
const char *tbx_find_match(const char *s, const char *m)
{
    if (!s || !m || !*m)
        return NULL;
    for (; *s; s++) {
        const char *a = s, *b = m;
        while (*a && *b) {
            char x = *a, y = *b;
            if (x >= 'A' && x <= 'Z') x += 32;
            if (y >= 'A' && y <= 'Z') y += 32;
            if (x != y)
                break;
            a++, b++;
        }
        if (!*b)
            return s;
    }
    return NULL;
}

/* A field's words, without spaces at either end. */
static void field_words(tb_control *c, char *out, usize max)
{
    usize n = c->te ? tb_text_get(c->te, out, max - 1) : 0;
    if (n > max - 1)
        n = max - 1;
    out[n] = '\0';
    char *start = out;
    while (*start == ' ')
        start++;
    usize len = strlen(start);
    while (len && start[len - 1] == ' ')
        len--;
    memmove(out, start, len);
    out[len] = '\0';
}

tb_control *tb_new_combo(tb_window *w, int row, int col, int cols, const char *names)
{
    if (cols < 6)
        cols = 6;
    tb_text *t = tb_new_text(w, row, col + 1, 1, cols - 2, TB_TEXT_SINGLE_LINE);
    tb_control *c = t ? tb_text_control(t) : NULL;
    if (c) {
        c->role = TBC_ROLE_COMBO;
        c->names = tbx_strdup(names ? names : "");
    }
    return c;
}

/* The same in points: the box takes the field's ends and the mark. */
tb_control *tb_new_combo_at(tb_window *w, int x, int y, int width, int height, const char *names)
{
    tb_text *t = tb_new_text_at(w, x, y, width, height, TB_TEXT_SINGLE_LINE);
    tb_control *c = t ? tb_text_control(t) : NULL;
    if (c) {
        c->role = TBC_ROLE_COMBO;
        c->names = tbx_strdup(names ? names : "");
    }
    return c;
}

void tb_combo_names(tb_control *c, const char *names)
{
    if (!c || c->role != TBC_ROLE_COMBO)
        return;
    char *s = tbx_strdup(names ? names : "");
    if (!s)
        return;
    free(c->names);
    c->names = s;
    if (pop == c)
        pop = NULL;
    tbx_invalidate();
}

/* The names holding what's typed (all of them when nothing is). */
static void combo_match(tb_control *c)
{
    char typed[128], name[64];
    field_words(c, typed, sizeof(typed));
    int n = c->names && c->names[0] ? count_names(c->names) : 0;
    combo_n = 0;
    for (int i = 0; i < n && combo_n < COMBO_MOST; i++) {
        nth_name(c->names, i, name, sizeof(name));
        if (!typed[0] || tbx_find_match(name, typed))
            combo_map[combo_n++] = i;
    }
}

int tbc_combo_open(tb_control *c)
{
    if (pop == c) {                      /* its mark clicked again: shut */
        pop = NULL;
        tbx_invalidate();
        return 1;
    }
    combo_match(c);
    if (!combo_n) {
        print("\a");
        return 1;
    }
    pop = c;
    pop_pick = pop_top = 0;
    tbx_invalidate();
    return 1;
}

/* A search box's list: narrowed to the rows holding its words, or back
 * to all of them when it's empty. The chosen row stays chosen if it's
 * still shown. */
static void write_back(tb_control *l)
{
    for (int i = 0; l->full && i < l->count; i++)
        l->full[l->map[i]].picked = l->items[i].picked;
}

static void narrow(tb_control *l, int keep)
{
    int n = 0;
    for (int i = 0; i < l->full_count; i++) {
        if (!tbx_find_match(l->full[i].text ? l->full[i].text : "", l->matching))
            continue;
        if (n >= l->room) {
            int room = l->room ? l->room * 2 : 16;
            struct list_row *items = realloc(l->items, (usize)room * sizeof(*items));
            if (!items)
                break;
            l->items = items;
            l->room = room;
        }
        if (n >= l->map_room) {
            int room = l->map_room ? l->map_room * 2 : 16;
            int *map = realloc(l->map, (usize)room * sizeof(*map));
            if (!map)
                break;
            l->map = map;
            l->map_room = room;
        }
        l->items[n] = l->full[i];
        l->map[n++] = i;
    }
    l->count = n;
    l->full_value = keep;
    l->value = l->several && n ? 0 : -1;  /* several: value is only where the keys are */
    for (int i = 0; i < n; i++)
        if (l->map[i] == keep)
            l->value = i;
    if (l->top >= n || l->top > (l->value > 0 ? l->value : 0))
        l->top = 0;
    l->by_hand = false;
    l->last_click = 0;
    l->target = -1;
    tbx_invalidate();
}

static void unnarrow(tb_control *l)
{
    if (!l || !l->full)
        return;
    write_back(l);
    int keep = shown_choice(l);
    free(l->items);
    l->items = l->full;
    l->count = l->full_count;
    l->room = l->full_room;
    l->full = NULL;
    l->value = keep >= 0 ? keep : 0;
    l->top = 0;
    l->by_hand = false;
    l->last_click = 0;
    free(l->matching);
    l->matching = NULL;
    tbx_invalidate();
}

static void search_update(tb_control *l)
{
    if (!l || l->kind != TBC_LIST || !l->buddy)
        return;
    char typed[128];
    field_words(l->buddy, typed, sizeof(typed));
    if (!typed[0]) {
        unnarrow(l);
        return;
    }
    if (l->full && l->matching && strcmp(l->matching, typed) == 0)
        return;
    char *m = tbx_strdup(typed);
    if (!m)
        return;
    int keep;
    if (l->full) {
        write_back(l);
        keep = shown_choice(l);
    } else {                             /* the list's rows become `full` */
        keep = l->value;
        l->full = l->items;
        l->full_count = l->count;
        l->full_room = l->room;
        l->items = NULL;
        l->count = l->room = 0;
    }
    free(l->matching);
    l->matching = m;
    narrow(l, keep);
}

tb_control *tb_new_search(tb_window *w, int row, int col, int cols, tb_control *list)
{
    if (!list || list->kind != TBC_LIST || list->buddy)
        return NULL;
    if (cols < 8)
        cols = 8;
    /* The words start two cells in, past the magnifying glass. */
    tb_text *t = tb_new_text(w, row, col + 3, 1, cols - 4, TB_TEXT_SINGLE_LINE);
    tb_control *c = t ? tb_text_control(t) : NULL;
    if (c) {
        c->role = TBC_ROLE_SEARCH;
        c->buddy = list;
        list->buddy = c;
    }
    return c;
}

/* The same in points: the box takes the glass, the field's ends and the
 * clear button, the words three cells in, as above. */
tb_control *tb_new_search_at(tb_window *w, int x, int y, int width, int height, tb_control *list)
{
    if (!list || list->kind != TBC_LIST || list->buddy)
        return NULL;
    tb_text *t = tb_new_text_at(w, x, y, width, height, TB_TEXT_SINGLE_LINE);
    tb_control *c = t ? tb_text_control(t) : NULL;
    if (c) {
        c->role = TBC_ROLE_SEARCH;
        c->buddy = list;
        list->buddy = c;
        tb_move_at(c, x, y, width, height);     /* its cells again, past the glass */
    }
    return c;
}

void tbc_text_changed(tb_control *f)
{
    if (!f)
        return;
    if (f->role == TBC_ROLE_SEARCH) {
        search_update(f->buddy);
    } else if (f->role == TBC_ROLE_COMBO) {
        char typed[128];
        field_words(f, typed, sizeof(typed));
        combo_match(f);
        if (typed[0] && combo_n) {       /* typing opens it, narrowed */
            pop = f;
            pop_pick = pop_top = 0;
        } else if (pop == f) {
            pop = NULL;
        }
        tbx_invalidate();
    }
}

bool tbc_search_clear(tb_control *c)
{
    if (!c || c->role != TBC_ROLE_SEARCH || !c->te || tb_text_length(c->te) == 0)
        return false;
    tb_text_set(c->te, "", 0);
    tbc_text_changed(c);
    return true;
}

/* A click in the last cell: a combo box's mark opens its names; a search
 * box's clear button empties it. */
bool tbc_field_click(tb_control *c, int dc)
{
    if (!c || dc < c->at_columns - 1)
        return false;
    if (c->role == TBC_ROLE_COMBO) {
        tbc_combo_open(c);
        return true;
    }
    if (c->role == TBC_ROLE_SEARCH)
        return tbc_search_clear(c);
    return false;
}

/* The cells at a field's end that are a button, not text: a combo box's
 * mark, or a search box's clear button while it has words. */
int tbc_field_button_cells(const tb_control *c)
{
    if (c->role == TBC_ROLE_COMBO)
        return 1;
    if (c->role == TBC_ROLE_SEARCH && c->te && tb_text_length(c->te) > 0)
        return 1;
    return 0;
}

/* The window a drop-down's list is open over, or NULL. */
tb_window *tbc_dropdown_window(void)
{
    return pop && !pop->hidden ? pop->window : NULL;
}

/* Events from a narrowed list count its rows as the program does. */
void tbc_map_event(tb_event *e)
{
    tb_control *l = e->control;
    if (!l || l->kind != TBC_LIST || !l->full || e->item < 0 || e->item >= l->count)
        return;
    if (e->kind == TB_EVENT_SELECT || e->kind == TB_EVENT_CONTROL)
        e->item = l->map[e->item];
}

/* A narrowed list's chosen row in `full`, as the program counts it (-1: none). */
static int shown_choice(tb_control *l)
{
    if (l->value >= 0 && l->value < l->count)
        return l->map[l->value];
    return l->several ? -1 : l->full_value;
}

/* A narrowed list's program calls work on all its rows: `full` becomes
 * the list for the call, then it's narrowed again. */
struct shown { struct list_row *rows; int room, top; };

static bool begin_full(tb_control *l, struct shown *s)
{
    if (!l || l->kind != TBC_LIST || !l->full)
        return false;
    write_back(l);
    s->rows = l->items;
    s->room = l->room;
    s->top = l->top;
    int keep = shown_choice(l);
    if (keep < 0)
        keep = 0;
    l->items = l->full;
    l->count = l->full_count;
    l->room = l->full_room;
    l->full = NULL;
    l->value = keep;
    return true;
}

static void end_full(tb_control *l, struct shown *s)
{
    l->full = l->items;
    l->full_count = l->count;
    l->full_room = l->room;
    l->items = s->rows;
    l->room = s->room;
    l->count = 0;
    l->top = s->top;
    narrow(l, l->value);
}

/* ---- Drop-downs ---- */

void tbc_close_dropdown(void)
{
    pop = NULL;
    tbx_invalidate();
}

/* Names split by '|': "-" a separator, a leading '!' greys the item. On
 * the desktop the window server draws it as a real menu at the click; in
 * text, it's a drop-down list. */
static u32 context_off;                  /* bit n: item n is a separator or greyed */

bool tbc_context_choosable(int item)
{
    return item >= 0 && item < 32 && !((context_off >> item) & 1);
}

void tb_context_menu(const tb_event *click, const char *names)
{
    if (click->kind != TB_EVENT_CONTEXT)
        return;
    char clean[256];
    u32 greyed = 0;
    usize n = 0;
    int item = 0;
    bool start = true;
    context_off = 0;
    for (const char *p = names; *p && n < sizeof(clean) - 1; p++) {
        if (start && *p == '!') {
            greyed |= 1u << item;
            context_off |= 1u << item;
            start = false;
            continue;
        }
        if (start && *p == '-' && (p[1] == '|' || !p[1]))
            context_off |= 1u << item;
        start = *p == '|';
        if (start)
            item++;
        clean[n++] = *p;
    }
    clean[n] = 0;
    if (tbg_context_menu(click->window, clean, greyed))
        return;
    free(context.text);
    context.text = tbx_strdup(clean);
    context.window = click->window;
    context.at_row = click->rows - 1;
    context.at_column = click->columns;
    context.value = -1;
    pop = &context;
    pop_pick = pop_top = 0;
    pop_at_rows = 0;
    tbx_invalidate();
}

static int dropdown_count(tb_control *c)
{
    return c->text && c->text[0] ? count_names(c->text) : 0;
}

/* " name ▾ ": the widest name, a space either side, and the arrow. */
static void dropdown_size(tb_control *c)
{
    if (!c->fit)
        return;
    int widest = 4;                      /* "none" */
    for (int i = 0; i < dropdown_count(c); i++) {
        char name[64];
        nth_name(c->text, i, name, sizeof(name));
        int w = text_width(name, NULL);
        widest = w > widest ? w : widest;
    }
    c->columns = widest + 4;
}

tb_control *tb_new_dropdown(tb_window *w, int row, int col, int cols, const char *names)
{
    tb_control *c = tbc_new(w, TBC_DROPDOWN, row, col, 1, cols);
    if (c) {
        c->text = tbx_strdup(names ? names : "");
        c->fit = cols <= 0;
        dropdown_size(c);
    }
    return c;
}

void tb_dropdown_name(tb_control *c, char *out, usize max)
{
    if (!max)
        return;
    out[0] = '\0';
    if (c && c->kind == TBC_DROPDOWN && c->value < dropdown_count(c))
        nth_name(c->text, c->value, out, max);
}

int tbc_dropdown_open(tb_control *c, tb_event *e)
{
    (void)e;
    if (dropdown_count(c) == 0) {
        print("\a");
        return 1;
    }
    pop = c;
    pop_pick = c->value;
    pop_top = 0;
    tbx_invalidate();
    return 1;
}

#define DROPDOWN_ROWS 8

/* A combo box's name picked: it becomes the words in the field. */
static int combo_pick(tb_control *c, int pick, tb_event *e)
{
    pop = NULL;
    tbx_invalidate();
    if (pick < 0 || pick >= combo_n)
        return 1;
    char name[64];
    int i = combo_map[pick];
    nth_name(c->names, i, name, sizeof(name));
    tb_text_set(c->te, name, strlen(name));
    e->kind = TB_EVENT_CONTROL;
    e->control = c;
    e->window = c->window;
    e->item = i;
    return 2;
}

/* With a combo box's list open: the arrows move in it, Return picks, Esc
 * shuts it; anything else goes on to the field, so typing narrows it. */
static int combo_key(tb_control *c, int key, tb_event *e)
{
    int base = GS_KEY_BASE(key), n = combo_n;
    switch (base) {
    case GS_KEY_UP:        if (pop_pick > 0) pop_pick--; tbx_invalidate(); return 1;
    case GS_KEY_DOWN:      if (pop_pick < n - 1) pop_pick++; tbx_invalidate(); return 1;
    case GS_KEY_PAGE_UP:   pop_pick = 0; tbx_invalidate(); return 1;
    case GS_KEY_PAGE_DOWN: pop_pick = n - 1; tbx_invalidate(); return 1;
    case GS_KEY_TAB:
        pop = NULL;
        tbx_invalidate();
        return 0;
    }
    if (key == GS_KEY_ESCAPE) {
        pop = NULL;
        tbx_invalidate();
        return 1;
    }
    if (key == GS_KEY_RETURN)
        return combo_pick(c, pop_pick, e);
    return 0;
}

static int pop_count(tb_control *c)
{
    return c->role == TBC_ROLE_COMBO ? combo_n : dropdown_count(c);
}

int tbc_dropdown_key(int key, tb_event *e)
{
    if (!pop)
        return 0;
    tb_control *c = pop;
    if (c->hidden || c->disabled || (c != &context && tb_front_window() != c->window) || pop_count(c) == 0 ||
        (c->role == TBC_ROLE_COMBO && tbw_focus(c->window) != c)) {
        pop = NULL;
        tbx_invalidate();
        return 0;
    }
    if (c->role == TBC_ROLE_COMBO)
        return combo_key(c, key, e);
    int n = dropdown_count(c), base = GS_KEY_BASE(key);
    tbx_invalidate();
    switch (base) {
    case GS_KEY_UP:        if (pop_pick > 0) pop_pick--; return 1;
    case GS_KEY_DOWN:      if (pop_pick < n - 1) pop_pick++; return 1;
    case GS_KEY_HOME:
    case GS_KEY_PAGE_UP:   pop_pick = 0; return 1;
    case GS_KEY_END:
    case GS_KEY_PAGE_DOWN: pop_pick = n - 1; return 1;
    case GS_KEY_TAB:
        pop = NULL;
        return 0;                        /* closed: Tab moves on as usual */
    }
    if (key == GS_KEY_ESCAPE) {
        pop = NULL;
        return 1;
    }
    if (key == GS_KEY_RETURN || key == ' ') {
        pop = NULL;
        if (pop_pick == c->value || (c == &context && !tbc_context_choosable(pop_pick)))
            return 1;
        c->value = pop_pick;
        e->kind = c == &context ? TB_EVENT_CONTEXT_CHOICE : TB_EVENT_CONTROL;
        e->control = c;
        e->window = c->window;
        e->item = c->value;
        return 2;
    }
    if (key > ' ' && key < 127) {        /* the next name starting with it */
        for (int k = 1; k <= n; k++) {
            int i = (pop_pick + k) % n;
            char name[64];
            nth_name(c->text, i, name, sizeof(name));
            if ((name[0] | 0x20) == (key | 0x20)) {
                pop_pick = i;
                break;
            }
        }
        return 1;
    }
    return 1;                            /* anything else: ignored while open */
}

/* The open menu: under the drop-down (or above it, if there's no room),
 * a tick by the current choice, the highlight blue. */
void tbc_paint_dropdown_menu(tb_window *w)
{
    if (!pop || pop->hidden || w != pop->window || (pop != &context && w != tb_front_window()))
        return;
    tb_control *c = pop;
    bool combo = c->role == TBC_ROLE_COMBO;
    char typed[128];
    if (combo) {
        combo_match(c);                  /* its words may have changed since */
        field_words(c, typed, sizeof(typed));
        if (pop_pick >= combo_n)
            pop_pick = combo_n ? combo_n - 1 : 0;
    }
    int n = pop_count(c);
    if (!n)
        return;
    int screen_rows, screen_cols;
    tbx_size(&screen_rows, &screen_cols);
    int widest = 0;
    for (int i = 0; i < n; i++) {
        char name[64];
        nth_name(combo ? c->names : c->text, combo ? combo_map[i] : i, name, sizeof(name));
        int w = text_width(name, NULL);
        widest = w > widest ? w : widest;
    }
    int width = widest + 5;              /* "✓ name  " */
    if (width < c->columns)
        width = c->columns;
    int rows = n < DROPDOWN_ROWS ? n : DROPDOWN_ROWS;
    /* The window's edges, in cells from the drop-down's origin. */
    int first_row = -(c->oy / TBX_CELL_H), last_row = (screen_rows * TBX_CELL_H - c->oy) / TBX_CELL_H;
    int first_col = -(c->ox / TBX_CELL_W), last_col = (screen_cols * TBX_CELL_W - c->ox) / TBX_CELL_W;
    int top = c->at_row + 1;
    if (top + rows > last_row)
        top = c->at_row - rows;
    if (top < first_row)
        top = first_row;
    int left = c->at_column;
    if (left + width > last_col)
        left = last_col - width;
    if (left < first_col)
        left = first_col;
    if (pop_pick < pop_top)
        pop_top = pop_pick;
    if (pop_pick >= pop_top + rows)
        pop_top = pop_pick - rows + 1;

    tbp->cursor(-1, 0);
    tbp->origin((float)c->ox, (float)c->oy);
    pop_at_top = top;
    pop_at_left = left;
    pop_at_rows = rows;
    pop_at_width = width;
    tbx_match = combo && typed[0] ? typed : NULL;
    for (int r = 0; r < rows; r++) {
        int i = pop_top + r;
        char name[64];
        nth_name(combo ? c->names : c->text, combo ? combo_map[i] : i, name, sizeof(name));
        tbp->dropdown_item(top + r, left, width, name, !combo && i == c->value, i == pop_pick);
    }
    tbx_match = NULL;
    if (pop_top > 0)
        tbp->more(top, left + width - 1, false, true);
    if (pop_top + rows < n)
        tbp->more(top + rows - 1, left + width - 1, true, true);
    tbp->origin(0, 0);
}

/* Graphics: a click while a drop-down's menu is open picks the row clicked,
 * or anywhere else closes it. */
int tbc_dropdown_click(tb_window *w, int row, int col, int x, int y, tb_event *e)
{
    if (!pop)
        return 0;
    tb_control *c = pop;
    pop = NULL;
    tbx_invalidate();
    if (c->window == w)
        tbw_cell_from(c, row, col, x, y, &row, &col);
    if (c->window != w || row < pop_at_top || row >= pop_at_top + pop_at_rows ||
        col < pop_at_left || col >= pop_at_left + pop_at_width)
        return 1;                        /* closed */
    int pick = pop_top + (row - pop_at_top);
    if (c->role == TBC_ROLE_COMBO)
        return combo_pick(c, pick, e);
    if (pick == c->value || pick >= dropdown_count(c) || (c == &context && !tbc_context_choosable(pick)))
        return 1;
    c->value = pick;
    e->kind = c == &context ? TB_EVENT_CONTEXT_CHOICE : TB_EVENT_CONTROL;
    e->control = c;
    e->window = c->window;
    e->item = c->value;
    return 2;
}

bool tbc_field(tb_control *c)
{
    return c && c->kind == TBC_TEXT && (tb_text_get_flags(c->te) & TB_TEXT_SINGLE_LINE);
}

int tbc_button_width(tb_control *c)
{
    if (c->flags & TB_BUTTON_EDGE)
        return 1;
    bool deflt = tbw_default_button(c->window) == c || (c->flags & TB_BUTTON_DEFAULT);
    (void)deflt;                     /* every button is " name ", default or not */
    return text_width(c->text ? c->text : "", NULL) + 2;
}

int tbc_button_number(tb_control *c)
{
    int n = 0;
    for (tb_control *k = c->window->controls; k && k != c; k = k->next)
        n += k->kind == TBC_BUTTON;
    return n;
}

void tb_focus(tb_control *c)
{
    if (!c || c->hidden || !tbc_takes_keys(c))
        return;
    c->window->focus = c;
    if (tbc_field(c))
        tb_text_select_all(c->te);
    tbx_invalidate();
}

tb_control *tb_get_focus(tb_window *w)
{
    return w ? tbw_focus(w) : NULL;
}

/* A new list's headings and columns: as many as there are widths
 * before the closing 0, each `unit` to a cell (1: cells; a points list's
 * are in points, down to whole cells). */
static tb_control *set_up_list(tb_control *c, const char *headings, const int *widths, int unit)
{
    if (!c)
        return NULL;
    if (headings)
        c->headings = tbx_strdup(headings);
    c->sort_column = -1;
    c->target = -1;
    c->ncolumns = 1;
    if (widths) {
        int n = 0;
        while (n < 7 && widths[n] > 0)
            n++;
        for (int i = 0; i < n; i++)
            c->widths[i] = widths[i] / unit;
        c->ncolumns = n + 1;
    }
    return c;
}

tb_control *tb_new_list(tb_window *w, int row, int col, int rows, int cols,
                        const char *headings, const int *widths)
{
    return set_up_list(tbc_new(w, TBC_LIST, row, col, rows, cols), headings, widths, 1);
}

tb_control *tb_new_list_at(tb_window *w, int x, int y, int width, int height,
                           const char *headings, const int *widths)
{
    tb_control *c = set_up_list(tbc_new_at(w, TBC_LIST), headings, widths, TBX_CELL_W);
    if (c)
        tb_move_at(c, x, y, width, height);
    return c;
}

/* ---- Values ---- */

/* Several: just this row picked (none if it's past the end). */
static void pick_only(tb_control *l, int row)
{
    for (int i = 0; i < l->count; i++) {
        bool on = i == row;
        if (l->items[i].picked != on) {
            l->items[i].picked = on;
            tbx_invalidate();
        }
    }
    l->anchor = row;
}

int tb_get_value(tb_control *c)
{
    if (c && c->kind == TBC_LIST && c->full) {
        int v = shown_choice(c);
        return v >= 0 ? v : 0;
    }
    return c ? c->value : 0;
}

void tb_set_value(tb_control *c, int value)
{
    if (!c)
        return;
    struct shown sh;
    if (begin_full(c, &sh)) {
        tb_set_value(c, value);
        end_full(c, &sh);
        return;
    }
    if (c->kind == TBC_LIST) {
        c->last_click = 0;
        if (value >= c->count) value = c->count - 1;
        if (value < 0) value = 0;
        if (c->several)
            pick_only(c, value);
    } else if (c->kind == TBC_BAR) {
        if (value > 100) value = 100;
        if (value < 0) value = 0;
    } else if (c->kind == TBC_CHECK) {
        value = value != 0;
    } else if (c->kind == TBC_DROPDOWN) {
        int n = dropdown_count(c);
        if (value >= n) value = n - 1;
        if (value < 0) value = 0;
    } else if (c->kind == TBC_RADIO || c->kind == TBC_TABS) {
        int n = c->text ? count_names(c->text) : 1;
        if (value >= n) value = n - 1;
        if (value < 0) value = 0;
    }
    if (c->value != value) {
        c->value = value;
        tbx_invalidate();
    }
}

void tb_set_text(tb_control *c, const char *text)
{
    if (!c)
        return;
    if (c->kind == TBC_TEXT) {              /* a text field, or any text area */
        tb_text_set(c->te, text, strlen(text));
        if (c->role == TBC_ROLE_SEARCH)
            tbc_text_changed(c);
        return;
    }
    if (c->text && strcmp(c->text, text) == 0)
        return;
    char *s = tbx_strdup(text);
    if (s) {
        tbk_forget(c);                      /* new words: nothing picked */
        free(c->text);
        c->text = s;
        if (c->kind == TBC_BUTTON)
            c->columns = tbc_button_width(c);
        else if (c->kind == TBC_CHECK)
            c->columns = 4 + text_width(s, NULL);
        else if (c->kind == TBC_RADIO)
            radio_size(c);
        else if (c->kind == TBC_DROPDOWN) {
            dropdown_size(c);
            if (pop == c)
                pop = NULL;
            int n = dropdown_count(c);
            if (c->value >= n)
                c->value = n ? n - 1 : 0;
        }
        tbx_invalidate();
    }
}

usize tb_get_text(tb_control *c, char *out, usize max)
{
    if (!c)
        return 0;
    if (c->kind == TBC_TEXT)
        return tb_text_get(c->te, out, max);
    const char *s = c->text ? c->text : "";
    usize len = strlen(s);
    if (max) {
        usize n = len < max ? len : max;
        memcpy(out, s, n);
        if (n < max)
            out[n] = '\0';
    }
    return len;
}

void tb_set_colour(tb_control *c, int colour)
{
    if (c && c->colour != colour) {
        c->colour = colour;
        tbx_invalidate();
    }
}

void tb_show_control(tb_control *c, bool show)
{
    if (c && c->hidden == show) {
        c->hidden = !show;
        tbx_invalidate();
    }
}

void tb_place_control(tb_control *c, int row, int column, int rows, int columns)
{
    if (!c || c->row < 0)
        return;                      /* the title bar's and button row's stay put */
    if (c->kind == TBC_BUTTON)
        columns = c->columns;
    if (c->row == row && c->column == column && c->rows == rows && c->columns == columns)
        return;
    c->row = row;
    c->column = column;
    c->rows = rows;
    c->columns = columns;
    tbx_invalidate();
}

void tb_enable(tb_control *c, bool enabled)
{
    if (!c || c->disabled == !enabled)
        return;
    c->disabled = !enabled;
    tbx_invalidate();                /* tbw_focus moves the keys on if need be */
}

bool tb_is_enabled(tb_control *c)
{
    return c && !c->disabled;
}

bool tbc_takes_keys(tb_control *c)
{
    if (c->disabled)
        return false;
    return c->kind == TBC_LIST || c->kind == TBC_TEXT ||
           (c->kind == TBC_BUTTON && !(c->flags & TB_BUTTON_EDGE))
        || c->kind == TBC_CHECK || c->kind == TBC_RADIO || c->kind == TBC_DROPDOWN;
}

/* ---- Lists ---- */

void tb_list_double_click(tb_control *list, bool on)
{
    if (!list || list->kind != TBC_LIST)
        return;
    list->double_click = on;
    list->last_click = 0;
}

void tb_list_clickable_headers(tb_control *list, bool on)
{
    if (!list || list->kind != TBC_LIST || list->clickable_headers == on)
        return;
    list->clickable_headers = on;
}

void tb_list_set_sort(tb_control *list, int column, bool descending)
{
    if (!list || list->kind != TBC_LIST || column < -1 || column >= list->ncolumns)
        return;
    if (list->sort_column == column && list->sort_descending == descending)
        return;
    list->sort_column = column;
    list->sort_descending = descending;
    tbx_invalidate();
}

static int list_column_width(const tb_control *list, int column, int remaining)
{
    int width = column < list->ncolumns - 1 ? list->widths[column] : remaining;
    return width < remaining ? width : remaining;
}

int tbc_list_column_at(const tb_control *list, int offset)
{
    int pos = 1;                    /* left padding before the first cell */
    for (int i = list->left; i < list->ncolumns && pos < list->at_columns; i++) {
        pos += list_column_width(list, i, list->at_columns - pos);
        if (offset < pos)
            return i;
    }
    return -1;
}

void tb_list_set_count(tb_control *l, int n)
{
    if (!l || l->kind != TBC_LIST || n < 0)
        return;
    struct shown sh;
    if (begin_full(l, &sh)) {
        tb_list_set_count(l, n);
        end_full(l, &sh);
        return;
    }
    l->last_click = 0;
    if (n > l->room) {
        int room = l->room ? l->room : 16;
        while (room < n)
            room *= 2;
        struct list_row *items = realloc(l->items, (usize)room * sizeof(*items));
        if (!items)
            return;
        memset(items + l->room, 0, (usize)(room - l->room) * sizeof(*items));
        l->items = items;
        l->room = room;
    }
    for (int i = n; i < l->count; i++) {    /* rows no longer used */
        free(l->items[i].text);
        memset(&l->items[i], 0, sizeof(l->items[i]));
    }
    int was = l->count;
    l->count = n;
    if (l->value >= n)
        l->value = n ? n - 1 : 0;
    if (l->several && (n < was || was == 0))
        pick_only(l, l->value);
    if (l->target >= n)
        l->target = -1;
    tbx_invalidate();
}

void tb_list_set_row(tb_control *l, int row, const char *cells)
{
    if (!l || l->kind != TBC_LIST || row < 0)
        return;
    struct shown sh;
    if (begin_full(l, &sh)) {
        tb_list_set_row(l, row, cells);
        end_full(l, &sh);
        return;
    }
    if (row >= l->count)
        tb_list_set_count(l, row + 1);
    if (row >= l->count)
        return;
    struct list_row *r = &l->items[row];
    if (r->text && strcmp(r->text, cells) == 0)
        return;
    char *s = tbx_strdup(cells);
    if (s) {
        free(r->text);
        r->text = s;
        l->last_click = 0;
        tbx_invalidate();
    }
}

void tb_list_set_colour(tb_control *l, int row, int column, int colour)
{
    struct shown sh;
    if (begin_full(l, &sh)) {
        tb_list_set_colour(l, row, column, colour);
        end_full(l, &sh);
        return;
    }
    if (!l || l->kind != TBC_LIST || row < 0 || row >= l->count || column < 0 || column >= 8)
        return;
    if (l->items[row].colour[column] != colour) {
        l->items[row].colour[column] = (u8)colour;
        tbx_invalidate();
    }
}

void tb_list_icons(tb_control *l, bool on)
{
    if (l && l->kind == TBC_LIST && l->icons != on) {
        l->icons = on;
        tbx_invalidate();
    }
}

void tb_list_icon_grid(tb_control *list, bool on)
{
    if (!list || list->kind != TBC_LIST || list->icon_grid == on ||
        !tb_has(TB_FEATURE_PICTURES))
        return;
    list->icon_grid = on;
    list->last_click = 0;
    list->top = list->value > 0 ? list->value : 0;
    tbx_invalidate();
}

void tb_list_pick_several(tb_control *l, bool on)
{
    if (!l || l->kind != TBC_LIST || l->several == on)
        return;
    l->several = on;
    pick_only(l, on ? l->value : -1);
    tbx_invalidate();
}

bool tb_list_picked(tb_control *l, int row)
{
    if (l && l->kind == TBC_LIST && l->full) {
        if (row < 0 || row >= l->full_count)
            return false;
        write_back(l);
        return l->several ? l->full[row].picked : shown_choice(l) == row;
    }
    if (!l || l->kind != TBC_LIST || row < 0 || row >= l->count)
        return false;
    return l->several ? l->items[row].picked : row == l->value;
}

void tb_list_pick(tb_control *l, int row, bool on)
{
    struct shown sh;
    if (begin_full(l, &sh)) {
        tb_list_pick(l, row, on);
        end_full(l, &sh);
        return;
    }
    if (!l || l->kind != TBC_LIST || !l->several || row < 0 || row >= l->count ||
        l->items[row].picked == on)
        return;
    l->items[row].picked = on;
    tbx_invalidate();
}

int tb_list_picked_count(tb_control *l)
{
    int n = 0;
    if (l && l->kind == TBC_LIST && l->full) {
        write_back(l);
        for (int i = 0; i < l->full_count; i++)
            n += l->several ? l->full[i].picked : shown_choice(l) == i;
        return n;
    }
    for (int i = 0; l && l->kind == TBC_LIST && i < l->count; i++)
        n += tb_list_picked(l, i);
    return n;
}

/* ---- Rows as shown (tb_private.h): for the Toolbox's own clicks, keys
 * and painting, which see a narrowed list's shown rows. ---- */

bool tbc_row_picked(tb_control *l, int row)
{
    if (!l || l->kind != TBC_LIST || row < 0 || row >= l->count)
        return false;
    return l->several ? l->items[row].picked : row == l->value;
}

void tbc_row_pick(tb_control *l, int row, bool on)
{
    if (!l || l->kind != TBC_LIST || !l->several || row < 0 || row >= l->count ||
        l->items[row].picked == on)
        return;
    l->items[row].picked = on;
    tbx_invalidate();
}

int tbc_rows_picked(tb_control *l)
{
    int n = 0;
    for (int i = 0; l && l->kind == TBC_LIST && i < l->count; i++)
        n += tbc_row_picked(l, i);
    return n;
}

void tbc_row_choose(tb_control *l, int row)
{
    if (!l || l->kind != TBC_LIST) {
        tb_set_value(l, row);
        return;
    }
    l->last_click = 0;
    if (row >= l->count) row = l->count - 1;
    if (row < 0) row = 0;
    if (l->several)
        pick_only(l, row);
    if (l->value != row) {
        l->value = row;
        tbx_invalidate();
    }
}

void tb_list_drags(tb_control *l, bool on)
{
    if (l && l->kind == TBC_LIST)
        l->drags = on;
}

int tbc_grid_columns(const tb_control *list)
{
    if (!list->icon_grid || !tb_has(TB_FEATURE_PICTURES) || list->at_rows < TBC_TILE_ROWS)
        return 0;
    return (list->at_columns - 1) / TBC_TILE_COLUMNS;
}

/* ---- Icons where they're put (tb_list_free_places) ---- */

void tb_list_free_places(tb_control *l, bool on)
{
    if (l && l->kind == TBC_LIST && l->free_places != on) {
        l->free_places = on;
        l->top = 0;
        tbx_invalidate();
    }
}

bool tbc_free_places(const tb_control *l)
{
    return l->free_places && tbc_grid_columns(l) > 0;
}

/* The list's place in the surface and its size, in points: where it was
 * last painted, or, before that, where it will be. */
static void list_area(const tb_control *l, int *x0, int *y0, int *w, int *h)
{
    if (l->at_rows > 0 && l->at_columns > 0) {
        *x0 = l->ox + l->at_column * 8;
        *y0 = l->oy + l->at_row * 16;
        *w = l->at_columns * 8;
        *h = l->at_rows * 16;
        return;
    }
    int rows = 0, cols = 0;
    if (l->window)
        tb_content_size(l->window, &rows, &cols);
    *x0 = l->ox + l->column * 8;
    *y0 = l->oy + l->row * 16;
    *w = (l->columns > 0 ? l->columns : cols - l->column) * 8;
    *h = (l->rows > 0 ? l->rows : rows - l->row) * 16;
}

/* A place kept inside the list (from its top left). */
static void inside(const tb_control *l, int *x, int *y)
{
    int x0, y0, w, h;
    list_area(l, &x0, &y0, &w, &h);
    if (*x > w - TBC_TILE_W) *x = w - TBC_TILE_W;
    if (*y > h - TBC_TILE_H) *y = h - TBC_TILE_H;
    if (*x < 0) *x = 0;
    if (*y < 0) *y = 0;
}

void tb_list_place(tb_control *l, int row, int x, int y)
{
    if (!l || l->kind != TBC_LIST || row < 0 || row >= l->count)
        return;
    struct list_row *r = &l->items[row];
    if (!r->placed || r->px != x || r->py != y)
        tbx_invalidate();
    r->placed = true;
    r->px = x;
    r->py = y;
}

void tb_list_place_under(tb_control *l, int row, int x, int y)
{
    if (!l || l->kind != TBC_LIST)
        return;
    int x0, y0, w, h;
    list_area(l, &x0, &y0, &w, &h);
    x -= x0 + TBC_TILE_W / 2;                /* the icon's middle, under the point */
    y -= y0 + 24;
    inside(l, &x, &y);
    tb_list_place(l, row, x, y);
}

void tb_list_clear_places(tb_control *l)
{
    for (int n = 0; l && l->kind == TBC_LIST && n < l->count; n++)
        l->items[n].placed = false;
    tbx_invalidate();
}

bool tb_list_place_of(tb_control *l, int row, int *x, int *y)
{
    if (!l || l->kind != TBC_LIST || row < 0 || row >= l->count || !l->items[row].placed)
        return false;
    *x = l->items[row].px;
    *y = l->items[row].py;
    return true;
}

/* A row's place as drawn, from the list's top left. */
static void drawn_place(const tb_control *l, int n, int *x, int *y)
{
    *x = l->items[n].px;
    *y = l->items[n].py;
    inside(l, x, y);
}

bool tb_list_free_spot(tb_control *l, int *x, int *y)
{
    *x = *y = 0;
    if (!l || l->kind != TBC_LIST)
        return false;
    int x0, y0, w, h;
    list_area(l, &x0, &y0, &w, &h);
    for (int ty = 0; ty == 0 || ty + TBC_TILE_H <= h; ty += TBC_TILE_H)
        for (int tx = 0; tx == 0 || tx + TBC_TILE_W <= w; tx += TBC_TILE_W) {
            bool free = true;
            for (int n = 0; n < l->count && free; n++) {
                if (!l->items[n].placed)
                    continue;
                int px, py;
                drawn_place(l, n, &px, &py);
                free = px - tx >= TBC_TILE_W || tx - px >= TBC_TILE_W ||
                       py - ty >= TBC_TILE_H || ty - py >= TBC_TILE_H;
            }
            if (free) {
                *x = tx;
                *y = ty;
                return true;
            }
        }
    return false;
}

void tbc_tile_at(tb_control *l, int n, int *x, int *y)
{
    int x0, y0, w, h;
    list_area(l, &x0, &y0, &w, &h);
    drawn_place(l, n, x, y);
    *x += x0;
    *y += y0;
}

/* Picked tiles are drawn last, on top, so they're found first. */
int tbc_free_row_at(tb_control *l, int x, int y)
{
    for (int pass = 0; pass < 2; pass++)
        for (int n = l->count - 1; n >= 0; n--) {
            if (tbc_row_picked(l, n) != (pass == 0))
                continue;
            int tx, ty;
            tbc_tile_at(l, n, &tx, &ty);
            if (x >= tx && x < tx + TBC_TILE_W && y >= ty && y < ty + TBC_TILE_H)
                return n;
        }
    return -1;
}

int tbc_free_step(tb_control *l, int from, int base)
{
    if (from < 0 || from >= l->count)
        return l->count ? 0 : from;
    int fx, fy, best = from, score = 0;
    drawn_place(l, from, &fx, &fy);
    for (int n = 0; n < l->count; n++) {
        int x, y;
        drawn_place(l, n, &x, &y);
        int dx = x - fx, dy = y - fy, along, across;
        if (base == GS_KEY_RIGHT || base == GS_KEY_LEFT) {
            along = base == GS_KEY_RIGHT ? dx : -dx;
            across = dy < 0 ? -dy : dy;
        } else {
            along = base == GS_KEY_DOWN ? dy : -dy;
            across = dx < 0 ? -dx : dx;
        }
        if (n == from || along <= 0)
            continue;
        if (best == from || along + 2 * across < score) {
            best = n;
            score = along + 2 * across;
        }
    }
    return best;
}

void tbc_free_move_picked(tb_control *l, int dx, int dy)
{
    for (int n = 0; n < l->count; n++)
        if (tbc_row_picked(l, n)) {
            int x, y;
            drawn_place(l, n, &x, &y);
            x += dx;
            y += dy;
            inside(l, &x, &y);
            tb_list_place(l, n, x, y);
        }
}

/* ---- Renaming in place ---- */

static void cell_text(const char *cells, int n, char *out, usize max);

static struct {
    tb_control *list, *field;
    int row;
    char text[256];                      /* the words, once it's ended */
} renaming;

bool tb_list_renaming(void)
{
    return renaming.field != NULL;
}

/* A field over a list, at its cells `r`, `c` (from its origin), `cols`
 * wide with its ends: in a points window placed in points; in a cell
 * window in the window's cells, where it's painted less where it was
 * put being the window's top and left margins. */
static tb_control *field_over(tb_control *l, int r, int c, int cols, const char *name)
{
    if (l->window->points)
        return tb_new_field_at(l->window, l->ox + c * TBX_CELL_W, l->oy + r * TBX_CELL_H,
                               cols * TBX_CELL_W, TBX_CELL_H, name);
    return tb_new_field(l->window, r - (l->at_row - l->row), c - (l->at_column - l->column), cols, name);
}

bool tb_list_rename(tb_control *l, int row)
{
    if (!l || l->kind != TBC_LIST || row < 0 || row >= l->count || renaming.field)
        return false;
    int r, c, cols;
    int tiles = tbc_grid_columns(l);
    if (tiles > 0 && l->free_places) {   /* under the icon, wherever it is */
        int x, y;
        tbc_tile_at(l, row, &x, &y);
        r = (y - l->oy + (TBC_TILE_ROWS - 1) * 16 + 8) / 16;
        c = (x - l->ox + 4) / 8;
        cols = TBC_TILE_COLUMNS;
    } else if (tiles > 0) {              /* under the icon, across its tile */
        int n = row - l->top;
        if (n < 0 || n >= (l->at_rows / TBC_TILE_ROWS) * tiles)
            return false;
        r = l->at_row + (n / tiles) * TBC_TILE_ROWS + TBC_TILE_ROWS - 1;
        c = l->at_column + (n % tiles) * TBC_TILE_COLUMNS;
        cols = TBC_TILE_COLUMNS;
    } else {                             /* the name column, after the icon */
        int first = l->headings ? 1 : 0;
        int n = row - l->top;
        if (n < 0 || n >= l->at_rows - first)
            return false;
        int icon = l->icons && tb_has(TB_FEATURE_PICTURES) ? 2 : 0;
        l->left = 0;                     /* the name column back in sight */
        tbx_invalidate();
        r = l->at_row + first + n;
        c = l->at_column + icon;
        cols = list_column_width(l, 0, l->at_columns - 1) - icon + 1;
        if (cols < 8)
            cols = 8;
    }
    char name[256];
    cell_text(l->items[row].text, 0, name, sizeof(name));
    if (tiles > 0) {                     /* wide enough for the name, centred on the tile */
        int want = (int)strlen(name) + 4;
        if (want > 2 * TBC_TILE_COLUMNS)
            want = 2 * TBC_TILE_COLUMNS;
        if (want > cols) {
            c -= (want - cols) / 2;
            cols = want;
        }
        if (c + cols > l->at_column + l->at_columns)
            c = l->at_column + l->at_columns - cols;
        if (c < l->at_column)
            c = l->at_column;
    }
    tb_control *f = field_over(l, r, c, cols, name);
    if (!f)
        return false;
    renaming.list = l;
    renaming.field = f;
    renaming.row = row;
    renaming.text[0] = 0;
    tb_focus(f);
    tb_text_select_all(f->te);
    tbx_invalidate();
    return true;
}

usize tb_list_renamed(char *out, usize size)
{
    strlcpy(out, renaming.text, size);
    return strlen(out);
}

/* Ends it: the words kept, the field gone, the list given the keys back. */
static int rename_end(bool keep, tb_event *e)
{
    tb_control *l = renaming.list, *f = renaming.field;
    tb_get_text(f, renaming.text, sizeof(renaming.text));
    renaming.field = NULL;
    renaming.list = NULL;
    tb_dispose_control(f);
    tb_focus(l);
    tbx_invalidate();
    e->kind = TB_EVENT_RENAME;
    e->window = l->window;
    e->control = l;
    e->item = renaming.row;
    e->how = keep ? 1 : 0;
    return 2;
}

int tbc_rename_key(tb_window *w, int key, tb_event *e)
{
    if (!renaming.field || renaming.field->window != w)
        return 0;
    if (key == GS_KEY_RETURN || key == GS_KEY_ESCAPE)
        return rename_end(key == GS_KEY_RETURN, e);
    return 0;
}

int tbc_rename_click(tb_window *w, int row, int col, int x, int y, tb_event *e)
{
    tb_control *f = renaming.field;
    if (!f)
        return 0;
    if (f->window == w)
        tbw_cell_from(f, row, col, x, y, &row, &col);
    if (f->window == w && row >= f->at_row && row < f->at_row + f->at_rows &&
        col >= f->at_column - 1 && col < f->at_column + f->at_columns + 1)
        return 0;                        /* in the field: placing the caret */
    return rename_end(true, e);
}

void tbc_rename_forget(tb_window *w, tb_control *c)
{
    if (!renaming.field)
        return;
    if ((w && renaming.field->window == w) || c == renaming.field || c == renaming.list) {
        renaming.field = NULL;           /* going anyway: no event */
        renaming.list = NULL;
    }
}

void tb_list_link_badge(tb_control *list, int row, bool on)
{
    struct shown sh;
    if (begin_full(list, &sh)) {
        tb_list_link_badge(list, row, on);
        end_full(list, &sh);
        return;
    }
    if (list && list->kind == TBC_LIST && row >= 0 && row < list->count &&
        list->items[row].link_badge != on) {
        list->items[row].link_badge = on;
        tbx_invalidate();
    }
}

void tb_list_set_icon(tb_control *l, int row, const struct ink_picture *icon)
{
    struct shown sh;
    if (begin_full(l, &sh)) {
        tb_list_set_icon(l, row, icon);
        end_full(l, &sh);
        return;
    }
    if (!l || l->kind != TBC_LIST || row < 0 || row >= l->count)
        return;
    if (l->items[row].icon != icon) {
        l->items[row].icon = icon;
        tbx_invalidate();
    }
}

/* ---- Painting ---- */

/* Copies the n-th |-separated part of `cells` into out. */
static void cell_text(const char *cells, int n, char *out, usize max)
{
    const char *s = cells ? cells : "";
    for (int i = 0; i < n && s; i++) {
        s = strchr(s, '|');
        if (s)
            s++;
    }
    usize len = 0;
    if (s)
        while (s[len] && s[len] != '|')
            len++;
    if (len >= max)
        len = max - 1;
    if (s)
        memcpy(out, s, len);
    out[len] = '\0';
}

/* ---- Sliding sideways (desktop-spec, "Sideways scrolling") ----
 * A list wider than it's painted slides a column at a time (question 76):
 * `left` columns are off the left edge. The last column counts as wide as
 * its longest words, heading included. */

static int cells_in(const char *s)
{
    int n = 0;
    for (; *s; s++)
        if (((u8)*s & 0xc0) != 0x80)
            n++;
    return n;
}

static int last_column_width(const tb_control *l)
{
    /* A list made with widths has one more column than widths, for the
     * last cell of each row; a row with no more cells leaves it empty, and
     * then it takes no room at all. Otherwise a one-column list whose
     * width is the whole view would always look one column too wide. */
    int last = l->ncolumns - 1, most = 0;
    char text[128];
    if (l->headings) {
        cell_text(l->headings, last, text, sizeof(text));
        int n = cells_in(text);
        if (n > 0)
            most = n + 2;                /* room for the sort mark */
    }
    for (int i = 0; i < l->count; i++) {
        cell_text(l->items[i].text, last, text, sizeof(text));
        int n = cells_in(text);
        if (n > 0)
            n++;                         /* a cell of padding after the words */
        if (n > most)
            most = n;
    }
    return most;
}

/* The most columns that may be off the left in `cols`: none if it all
 * fits, else the fewest that let the rest fit. */
/* Cells across all the columns, as if the list were wide enough. */
static int list_full_width(const tb_control *l)
{
    /* Rows start one cell in from the left edge and each column draws one
     * cell fewer than its width, so the widths add up to the room a row
     * needs: no extra cell on top. */
    int width = last_column_width(l);
    for (int i = 0; i < l->ncolumns - 1; i++)
        width += l->widths[i];
    return width;
}

static int list_left_most(const tb_control *l, int cols)
{
    if (l->ncolumns < 2 || tbc_grid_columns(l) > 0)
        return 0;
    int width = list_full_width(l);
    int k = 0;
    while (k < l->ncolumns - 1 && width > cols)
        width -= l->widths[k++];
    return k;
}

bool tbc_list_wheel_across(tb_control *l, int steps)
{
    int most = list_left_most(l, l->at_columns);
    int left = l->left + steps;
    if (left > most)
        left = most;
    if (left < 0)
        left = 0;
    if (left == l->left)
        return false;
    l->left = left;
    return true;
}

/* Cells off the left with `k` columns slid off (all the way: the end). */
static u64 list_off(const tb_control *l, int k, int most, int cols)
{
    if (k >= most) {
        int full = list_full_width(l);
        return full > cols ? (u64)(full - cols) : 0;
    }
    u64 off = 0;
    for (int i = 0; i < k; i++)
        off += (u64)l->widths[i];
    return off;
}

bool tbc_list_left_cells(tb_control *l, u64 cells, int dir)
{
    int cols = l->at_columns, most = list_left_most(l, cols);
    if (most <= 0)
        return false;
    int k = 0;
    u64 best = ~0ull;
    for (int i = 0; i <= most; i++) {
        u64 off = list_off(l, i, most, cols);
        u64 d = off > cells ? off - cells : cells - off;
        if (d < best) {
            best = d;
            k = i;
        }
    }
    if (dir > 0 && k <= l->left)
        k = l->left + 1;
    if (dir < 0 && k >= l->left)
        k = l->left - 1;
    if (k > most)
        k = most;
    if (k < 0)
        k = 0;
    if (k == l->left)
        return false;
    l->left = k;
    tbx_invalidate();
    return true;
}

static void paint_row(tb_control *l, int row, int col, int cols, const char *cells,
                      const u8 *colours, const struct ink_picture *icon, int look)
{
    int icon_look = look;
    look &= ~TBP_LINK_BADGE;
    tbp->list_row(row, col, cols, look);
    int x = col + 1;
    int end = col + cols;
    for (int i = l->left; i < l->ncolumns && x < end; i++) {
        char text[128];
        cell_text(cells, i, text, sizeof(text));
        int width = list_column_width(l, i, end - x);
        int used = 0;                       /* the icon's room, in the first column */
        if (i == 0 && l->icons) {
            used = tbp->list_icon(row, x, icon, icon_look);
            if (used > width)
                used = width;
        }
        int mark = look == TBP_ROW_HEADING && i == l->sort_column && width > used + 1;
        tbp->list_cell(row, x + used, width - used - 1 - mark, text,
                       colours ? colours[i] : 0, look);
        if (mark)
            tbp->more(row, x + width - 2, l->sort_descending, false);
        x += width;
    }
}

static bool has_keys(tb_control *c);

/* Scrolled by the wheel, and the highlight hasn't moved since: the view
 * stays where it was put, rather than following the highlight. */
static bool held_by_hand(tb_control *l)
{
    if (l->by_hand && l->value != l->hand_value)
        l->by_hand = false;
    return l->by_hand;
}

/* ---- The scroll pill (Paul's choices, 7 Dec 2026) ----
 * A slim pill over the right edge of a list or text area that has more
 * than shows. It shows when the view moves (wheel or keys) and when the
 * area is first painted or its content changes (a new folder), stays a
 * second, then fades. Graphics only: text is drawn as before. */

#define PILL_SHOW_MS 1000
#define PILL_FADE_MS 300
#define PILL_FRAME_MS 33
static u64 pill_wake;                   /* when a pill next needs painting, or 0 */

static void pill_wake_at(u64 t)
{
    if (!pill_wake || t < pill_wake)
        pill_wake = t;
}

u64 tbc_pill_wait(void)
{
    if (!pill_wake)
        return TB_FOREVER;
    u64 now = gs_uptime();
    return pill_wake > now ? pill_wake - now : 0;
}

void tbc_pill_tick(void)
{
    if (pill_wake && gs_uptime() >= pill_wake) {
        pill_wake = 0;
        tbx_invalidate();
    }
}

/* Shows, stays, fades: either pill, by its own note of what it showed. */
static int fade(bool held, bool *seen, u64 *at, u64 *was_view, u64 *was_content,
                u64 view, u64 content)
{
    if (!tbx_graphics)
        return 0;
    u64 now = gs_uptime();
    if (held) {
        *seen = true;                       /* held showing: the pointer, or the system key */
        *was_view = view;
        *was_content = content;
        *at = now;
        return 255;
    }
    if (!*seen || view != *was_view || content != *was_content) {
        *seen = true;
        *was_view = view;
        *was_content = content;
        *at = now;
    }
    u64 age = now - *at;
    if (age >= PILL_SHOW_MS + PILL_FADE_MS)
        return 0;
    if (age < PILL_SHOW_MS) {
        pill_wake_at(*at + PILL_SHOW_MS);
        return 255;
    }
    pill_wake_at(now + PILL_FRAME_MS);
    return (int)(255 * (PILL_SHOW_MS + PILL_FADE_MS - age) / PILL_FADE_MS);
}

int tbc_pill_alpha(tb_control *c, u64 view, u64 content)
{
    bool held = c->pill_hover || (c->window && c->window->pills_glow);
    return fade(held, &c->pill_seen, &c->pill_at, &c->pill_view, &c->pill_content, view, content);
}

int tbc_xpill_alpha(tb_control *c, u64 view, u64 content)
{
    bool held = c->xpill_hover || (c->window && c->window->pills_glow);
    return fade(held, &c->xpill_seen, &c->xpill_at, &c->xpill_view, &c->xpill_content, view, content);
}

void tbc_xpill_draw(tb_control *c, int row, int col, int rows, int cols, u64 total, u64 first,
                    u64 shown, int alpha)
{
    c->xpill_row = row;
    c->xpill_col = col;
    c->xpill_rows = rows;
    c->xpill_cols = cols;
    c->xpill_total = total;
    c->xpill_first = first;
    c->xpill_shown = shown;
    if (alpha <= 0 || !tbx_graphics)
        return;
    bool glow = c->window && c->window->pills_glow;
    struct tbc_xpill_place p;
    if (tbc_xpill_place(c, glow, &p))
        tbp->scroll_pill(p.x, p.y, p.len, p.h, alpha, glow ? tbs_glow_colour() : 0);
}

void tbc_pill_draw(tb_control *c, int row, int col, int rows, int cols, u64 total, u64 first,
                   u64 shown, int alpha)
{
    c->pill_row = row;                  /* for the mouse and the window server's strips */
    c->pill_col = col;
    c->pill_rows = rows;
    c->pill_cols = cols;
    c->pill_total = total;
    c->pill_first = first;
    c->pill_shown = shown;
    if (alpha <= 0 || !tbx_graphics)
        return;
    bool glow = c->window && c->window->pills_glow;
    struct tbc_pill_place p;
    if (tbc_pill_place(c, glow, &p))
        tbp->scroll_pill(p.x, p.y, p.w, p.len, alpha, glow ? tbs_glow_colour() : 0);
}
/* Row `n` (a row of icons in an icon grid) at the top, as far as the
 * last at the bottom: the pill's drag and paging. Stays put, as the wheel. */
void tbc_list_top_line(tb_control *l, u64 n)
{
    int tiles = tbc_grid_columns(l);
    int step = tiles > 0 ? tiles : 1;
    int lines = tiles > 0 ? l->at_rows / TBC_TILE_ROWS : l->at_rows - (l->headings ? 1 : 0);
    int total = tiles > 0 ? l->count / tiles + (l->count % tiles != 0) : l->count;
    if (lines < 1)
        return;
    int top = n > (u64)total ? total : (int)n;
    if (top > total - lines)
        top = total - lines;
    if (top < 0)
        top = 0;
    if (l->top != top * step)
        tbx_invalidate();
    l->top = top * step;
    l->by_hand = true;
    l->hand_value = l->value;
}

/* The wheel: `steps` rows down (up if less than 0), or rows of icons. */
bool tbc_list_wheel(tb_control *l, int steps)
{
    int tiles = tbc_grid_columns(l);
    int lines, total, step;
    if (tiles > 0) {
        lines = l->at_rows / TBC_TILE_ROWS;
        total = l->count / tiles + (l->count % tiles != 0);
        step = tiles;
        steps = steps > 0 ? 1 : -1;       /* a row of icons is tall: one at a time */
    } else {
        lines = l->at_rows - (l->headings ? 1 : 0);
        total = l->count;
        step = 1;
    }
    if (lines < 1)
        return false;
    int was = l->top;
    int top = l->top / step + steps;
    if (top > total - lines)
        top = total - lines;
    if (top < 0)
        top = 0;
    l->top = top * step;
    l->by_hand = true;
    l->hand_value = l->value;
    if (l->top == was)
        return false;
    tbx_invalidate();
    return true;
}

static void paint_grid(tb_control *list, int row, int col, int tiles)
{
    int lines = list->at_rows / TBC_TILE_ROWS;
    int total = list->count / tiles + (list->count % tiles != 0);
    int top = list->top / tiles;
    int selected = list->value / tiles;
    if (!held_by_hand(list) && list->value >= 0 && selected < top)
        top = selected;
    if (!held_by_hand(list) && list->value >= 0 && selected - top >= lines)
        top = selected - lines + 1;
    if (top > total - lines)
        top = total > lines ? total - lines : 0;
    list->top = top * tiles;

    bool keys = has_keys(list);
    int n = list->top;
    for (int dy = 0; dy < lines && n < list->count; dy++) {
        for (int dx = 0; dx < tiles && n < list->count; dx++, n++) {
            const struct list_row *item = &list->items[n];
            char name[256];
            cell_text(item->text, 0, name, sizeof(name));
            int look = list->disabled ? TBP_ROW_GREY : TBP_ROW_PLAIN;
            if (tbc_row_picked(list, n))
                look = list->disabled ? TBP_ROW_GREY_CHOSEN :
                       keys ? TBP_ROW_CHOSEN : TBP_ROW_CHOSEN_AWAY;
            if (n == list->target && !list->disabled)
                look = TBP_ROW_TARGET;
            tbp->grid_item(row + dy * TBC_TILE_ROWS, col + dx * TBC_TILE_COLUMNS,
                           TBC_TILE_COLUMNS, name, item->icon, look | (item->link_badge ? TBP_LINK_BADGE : 0));
        }
    }
    int right = col + list->at_columns - 1;
    if (top > 0)
        tbp->more(row, right, false, false);
    if (n < list->count)
        tbp->more(row + lines * TBC_TILE_ROWS - 1, right, true, false);
    tbc_pill_draw(list, row, col, lines * TBC_TILE_ROWS, list->at_columns, (u64)total, (u64)top,
                  (u64)lines, tbc_pill_alpha(list, (u64)list->top, (u64)lines << 32 | (u64)list->count));
}

/* Tiles where they're put: any with no place yet given the first free
 * spot, then the rest drawn and the picked ones over them. */
static void paint_free(tb_control *list)
{
    list->top = 0;
    for (int n = 0; n < list->count; n++)
        if (!list->items[n].placed) {
            int x, y;
            tb_list_free_spot(list, &x, &y);
            tb_list_place(list, n, x, y);
        }
    bool keys = has_keys(list);
    for (int pass = 0; pass < 2; pass++)
        for (int n = 0; n < list->count; n++) {
            bool picked = tbc_row_picked(list, n);
            if (picked != (pass == 1))
                continue;
            const struct list_row *item = &list->items[n];
            char name[256];
            cell_text(item->text, 0, name, sizeof(name));
            int look = list->disabled ? TBP_ROW_GREY : TBP_ROW_PLAIN;
            if (picked)
                look = list->disabled ? TBP_ROW_GREY_CHOSEN :
                       keys ? TBP_ROW_CHOSEN : TBP_ROW_CHOSEN_AWAY;
            if (n == list->target && !list->disabled)
                look = TBP_ROW_TARGET;
            int x, y;
            tbc_tile_at(list, n, &x, &y);
            tbp->grid_item_at((float)x, (float)y, (float)TBC_TILE_W, name, item->icon,
                              look | (item->link_badge ? TBP_LINK_BADGE : 0));
        }
}

static void paint_list(tb_control *l, int row, int col, int rows, int cols)
{
    search_update(l);                    /* its search box's words may have changed */
    tbx_match = l->full ? l->matching : NULL;
    int tiles = tbc_grid_columns(l);
    if (tiles > 0 && l->free_places && tbp->grid_item_at) {
        paint_free(l);
        return;
    }
    if (tiles > 0) {
        paint_grid(l, row, col, tiles);
        return;
    }
    int first = row;
    if (tbp->list_frame)
        tbp->list_frame(row, col, rows, cols);
    int most = list_left_most(l, cols);      /* a narrower window, or the window widened */
    if (l->left > most)
        l->left = most;
    if (l->headings) {
        paint_row(l, row, col, cols, l->headings, NULL, NULL, TBP_ROW_HEADING);
        first++;
        rows--;
    }
    if (rows <= 0)
        return;
    /* Scroll so the highlight shows. (Inside the Toolbox a list's
     * value can be -1: nothing chosen, as in Standard File's sidebar.) */
    if (!held_by_hand(l) && l->value >= 0 && l->value < l->top)
        l->top = l->value;
    if (!held_by_hand(l) && l->value >= l->top + rows)
        l->top = l->value - rows + 1;
    if (l->top > l->count - rows)
        l->top = l->count - rows > 0 ? l->count - rows : 0;
    if (l->top < 0)
        l->top = 0;
    /* The highlight is blue on the list with the keys, grey on another. */
    bool keys = has_keys(l);
    for (int i = 0; i < rows; i++) {
        int n = l->top + i;
        if (n >= l->count)
            break;
        bool chosen = tbc_row_picked(l, n);
        if (l->disabled)
            paint_row(l, first + i, col, cols, l->items[n].text, NULL, l->items[n].icon,
                      chosen ? TBP_ROW_GREY_CHOSEN : TBP_ROW_GREY);
        else
            paint_row(l, first + i, col, cols, l->items[n].text, l->items[n].colour,
                      l->items[n].icon, (l->items[n].link_badge ? TBP_LINK_BADGE : 0) | (n == l->target ? TBP_ROW_TARGET :
                      !chosen ? TBP_ROW_PLAIN : keys ? TBP_ROW_CHOSEN : TBP_ROW_CHOSEN_AWAY));
    }
    /* More above or below: small arrows on the right. */
    if (l->top > 0)
        tbp->more(first, col + cols - 1, false, false);
    if (l->top + rows < l->count)
        tbp->more(first + rows - 1, col + cols - 1, true, false);
    tbc_pill_draw(l, first, col, rows, cols, (u64)l->count, (u64)l->top, (u64)rows,
                  tbc_pill_alpha(l, (u64)l->top, (u64)rows << 32 | (u64)l->count));
    /* Wider than it shows: the pill along the bottom, in cells. */
    u64 full = most > 0 ? (u64)list_full_width(l) : 0;
    u64 off = most > 0 ? list_off(l, l->left, most, cols) : 0;
    tbc_xpill_draw(l, first, col, rows, cols, full, off, (u64)cols,
                   most > 0 ? tbc_xpill_alpha(l, (u64)l->left, (u64)cols << 32 | full) : 0);
}

static void paint_tabs(tb_control *c, int row, int col, int cols)
{
    const char *s = c->text;
    int x = col, n = 0;
    while (*s && x < col + cols) {
        const char *bar = strchr(s, '|');
        usize len = bar ? (usize)(bar - s) : strlen(s);
        char name[64];
        if (len >= sizeof(name))
            len = sizeof(name) - 1;
        memcpy(name, s, len);
        name[len] = '\0';
        x += tbp->tab(row, x, col + cols - x, name, n == c->value, c->disabled);
        x += 2;
        n++;
        s = bar ? bar + 1 : s + len;
    }
}

static bool has_keys(tb_control *c)
{
    return tb_front_window() == c->window && tbw_focus(c->window) == c;
}

/* A control's state for drawing: has the keys, greyed out. */
static int state_of(tb_control *c, bool lit)
{
    return (lit ? TBP_LIT : 0) | (c->disabled ? TBP_GREYED : 0);
}

static void paint_button(tb_control *c, int row, int col, int cols)
{
    tbp->button(row, col, cols, c->text ? c->text : "",
                state_of(c, has_keys(c)) | (tbw_default_button(c->window) == c ? TBP_DEFAULT : 0) |
                (tbw_button_held(c) ? TBP_PRESSED : 0) | (tbw_button_hover(c) ? TBP_HOVER : 0) | style_of(c));
}

static void paint_check(tb_control *c, int row, int col, int cols)
{
    tbp->choice(row, col, cols, false, c->value, c->text ? c->text : "", state_of(c, has_keys(c)));
}

static void paint_radio(tb_control *c, int row, int col, int rows, int cols)
{
    if (!c->text)
        return;
    bool focus = has_keys(c), down = c->flags & TB_RADIO_DOWN;
    int n = count_names(c->text), x = col;
    /* A strip behind the set, if the theme draws one: as wide as its
     * choices (each 4 cells more than its name, a cell between). */
    int strip = 0, span = 0, widest = 0;
    for (int i = 0; i < n; i++) {
        char name[64];
        nth_name(c->text, i, name, sizeof(name));
        int w = 4 + text_width(name, NULL);
        span += w + (i ? 1 : 0);
        widest = w > widest ? w : widest;
    }
    /* Only a set laid out across: down the screen, each choice is a
     * round mark beside its name (Paul, 10 Dec 2026). */
    (void)widest;
    if (!down && tbp->radio_set && tbp->radio_set(row, col, 1, span < cols ? span : cols, state_of(c, false)))
        strip = TBP_STRIP;
    for (int i = 0; i < n; i++) {
        char name[64];
        nth_name(c->text, i, name, sizeof(name));
        bool on = i == c->value;
        int r = down ? row + i : row, at = down ? col : x;
        if (down && i >= rows)
            break;
        int room = col + cols - at;
        if (room <= 0)
            break;
        x += tbp->choice(r, at, room, true, on, name, state_of(c, focus && on) | strip) + 1;
    }
}

/* A closed drop-down: a block like a button, the choice and an arrow. */
static void paint_dropdown(tb_control *c, int row, int col, int cols)
{
    c->at_row = row;
    c->at_column = col;
    char name[64];
    bool none = dropdown_count(c) == 0;
    if (none)
        strlcpy(name, "none", sizeof(name));
    else
        nth_name(c->text, c->value, name, sizeof(name));
    tbp->dropdown(row, col, cols, name, state_of(c, has_keys(c) || pop == c) | (none ? TBP_NONE : 0));
}

/* A text field: the TextEdit area, with its block a space wider each side. */
static void paint_field(tb_control *c, int row, int col, int cols)
{
    int look = TBP_FIELD | (has_keys(c) ? TBP_KEYS : 0) | (c->disabled ? TBP_AREA_GREYED : 0);
    int ends_col = col, ends_cols = cols, words = cols;
    if (c->role == TBC_ROLE_COMBO) {     /* its mark in the last cell */
        look |= TBP_COMBO;
        words = cols - 1;
    } else if (c->role == TBC_ROLE_SEARCH) {   /* the glass in two cells to the left */
        look |= TBP_SEARCH;
        ends_col = col - 2;
        ends_cols = cols + 2;
        if (c->te && tb_text_length(c->te) > 0) {
            look |= TBP_CLEAR;
            words = cols - 1;
        }
    }
    tbp->field_ends(row, ends_col, ends_cols, look);
    tbt_paint(c->te, row, col, 1, words);
}

void tbc_paint_at(tb_control *c)
{
    float x = (float)c->x, y = (float)c->y, w = (float)c->width, h = (float)c->height;
    switch (c->kind) {
    case TBC_LABEL:
        tbp->label_at(x, y, w, h, c->text, c->colour, c->disabled);
        break;
    case TBC_BUTTON:
        tbp->button_at(x, y, w, h, c->text ? c->text : "",
                       state_of(c, has_keys(c)) | (tbw_default_button(c->window) == c ? TBP_DEFAULT : 0) |
                       (tbw_button_held(c) ? TBP_PRESSED : 0) | (tbw_button_hover(c) ? TBP_HOVER : 0) | style_of(c));
        break;
    default:                                 /* the rest in its cells, from its origin */
        tbp->origin((float)c->ox, (float)c->oy);
        tbc_paint(c, 0, 0, c->rows, c->columns);
        tbp->origin(0, 0);
        break;
    }
}

void tbc_paint(tb_control *c, int row, int col, int rows, int cols)
{
    c->at_row = row;
    c->at_column = col;
    c->at_rows = rows;
    c->at_columns = cols;
    switch (c->kind) {
    case TBC_LABEL:
        tbk_paint_line(c, 0, c->text ? (int)strlen(c->text) : 0);   /* any picked part */
        tbp->label(row, col, cols, c->text, c->colour, c->disabled);
        tbx_pick_from = tbx_pick_to = 0;
        break;
    case TBC_TABS:
        paint_tabs(c, row, col, cols);
        break;
    case TBC_LIST:
        paint_list(c, row, col, rows, cols);
        tbx_match = NULL;
        break;
    case TBC_BAR:
        tbp->bar(row, col, cols, c->value, c->colour);
        break;
    case TBC_TEXT:
        if (tbc_field(c))
            paint_field(c, row, col, cols);
        else
            tbt_paint(c->te, row, col, rows, cols);
        break;
    case TBC_BUTTON:
        if (c->flags & TB_BUTTON_EDGE)
            tbp->edge_tab(row, col, rows, c->text && c->text[0] == '<');
        else
            paint_button(c, row, col, cols);
        break;
    case TBC_CHECK:
        paint_check(c, row, col, cols);
        break;
    case TBC_RADIO:
        paint_radio(c, row, col, rows, cols);
        break;
    case TBC_DROPDOWN:
        paint_dropdown(c, row, col, cols);
        break;
    }
}

/* A button's look (TB_BUTTON_STYLE_): plain, go or toolbar. */
void tb_set_button_style(tb_control *c, int style)
{
    if (!c || c->kind != TBC_BUTTON || c->style == style)
        return;
    c->style = style;
    tbx_invalidate();
}
