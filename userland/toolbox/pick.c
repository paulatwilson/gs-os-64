/* Picking plain text: labels and alert messages (Paul, 9 Dec 2026).
 *
 * Text areas and fields are TextEdit's. Everything else that's words,
 * a label in a window or dialog and an alert's message, can be picked
 * with the mouse and copied too, in every Toolbox program, as on any
 * modern system:
 *
 *   - the pointer is an I-beam over it (graphics.c sends where);
 *   - a drag picks letters, a double click a word, a triple click all
 *     of it; Shift-click stretches what's picked;
 *   - the system key and C copies it (before the program's own menus,
 *     since it was the last thing clicked), and a right click gives
 *     Copy and Select All;
 *   - a click anywhere else lets it go.
 *
 * One piece of text is picked at a time, anywhere in the program. Its
 * owner is the label (a tb_control) or the alert; the text is kept as a
 * copy, so Copy still works if the owner changes. The lines are where
 * the text was painted, in cells of the window's surface; positions
 * are byte offsets into the text. Graphics only: in text there's no
 * mouse. */

#include "tb_private.h"
#include "windowserver.h"              /* struct ws_text_area */

static struct {
    const void *owner;                   /* NULL: nothing picked */
    char *text;
    struct tbk_line lines[TBK_LINES];
    int count;
    int anchor, end;                     /* the picked bytes: between these */
    int unit, u0, u1;                    /* 1 letters, 2 words, 3 all: what a drag keeps */
    bool held;                           /* a press that started here is held */
    u64 click_time;
    int clicks, click_at;
} pk;

/* The byte nearest x (points in the surface) on line l. */
static int offset_on(const struct tbk_line *l, int x)
{
    int dx = x - l->col * 8;
    const char *s = pk.text + l->start, *end = s + l->len;
    int best = l->start;
    float last = 0;
    while (s < end) {
        const char *q = s;
        tbx_utf8_next(&q);
        if (q > end)
            q = end;
        float w = tbg_text_width(pk.text + l->start, (usize)(q - (pk.text + l->start)));
        if (dx < (last + w) / 2)
            return best;
        best = (int)(q - pk.text);
        last = w;
        s = q;
    }
    return best;
}

/* The byte nearest a point, over the whole text: above its first line is
 * its start, below its last its end. */
static int offset_at(int x, int y)
{
    if (pk.count == 0)
        return 0;
    int row = y < 0 ? -1 : y / 16;
    if (row < pk.lines[0].row)
        return pk.lines[0].start;
    const struct tbk_line *last = &pk.lines[pk.count - 1];
    if (row > last->row)
        return last->start + last->len;
    for (int i = 0; i < pk.count; i++)
        if (pk.lines[i].row == row)
            return offset_on(&pk.lines[i], x);
    return last->start + last->len;
}

static int kind_of(char c)
{
    if (c == ' ' || c == '\t' || c == '\n')
        return 0;
    if (strchr("\"'`()[]{}<>|,;", c))
        return 2;
    return 1;                            /* letters, digits, and any non-ASCII byte */
}

/* The word (unit 2) or all (unit 3) around byte i. */
static void unit_range(int i, int unit, int *from, int *to)
{
    int n = (int)strlen(pk.text);
    if (unit >= 3 || n == 0) {
        *from = 0;
        *to = n;
        return;
    }
    if (i >= n)
        i = n - 1;
    int k = kind_of(pk.text[i]), a = i, b = i + 1;
    if (k != 2) {
        while (a > 0 && kind_of(pk.text[a - 1]) == k)
            a--;
        while (b < n && kind_of(pk.text[b]) == k)
            b++;
    }
    while (a > 0 && ((u8)pk.text[a] & 0xc0) == 0x80)   /* whole letters */
        a--;
    *from = a;
    *to = b;
}

static void set(int anchor, int end)
{
    if (pk.anchor != anchor || pk.end != end)
        tbx_invalidate();
    pk.anchor = anchor;
    pk.end = end;
}

void tbk_clear(void)
{
    if (pk.owner)
        tbx_invalidate();
    pk.owner = NULL;
    pk.held = false;
    pk.anchor = pk.end = 0;
}

void tbk_forget(const void *owner)
{
    if (owner && owner == pk.owner)
        tbk_clear();
}

/* Is (x, y) on the words of these lines? */
static bool over(const char *text, const struct tbk_line *lines, int count, int x, int y)
{
    for (int i = 0; i < count; i++) {
        const struct tbk_line *l = &lines[i];
        if (y / 16 != l->row || y < 0 || x < l->col * 8 - 4)   /* a little before it too */
            continue;
        float w = tbg_text_width(text + l->start, (usize)l->len);
        if (w > l->cols * 8)
            w = (float)(l->cols * 8);
        if (x < l->col * 8 + w + 2)
            return true;
    }
    return false;
}

/* Takes this text as the one to pick from (a copy, and where it is). */
static bool take(const void *owner, const char *text, const struct tbk_line *lines, int count)
{
    if (count > TBK_LINES)
        count = TBK_LINES;
    if (pk.owner != owner || !pk.text || strcmp(pk.text, text) != 0) {
        char *copy = tbx_strdup(text);
        if (!copy)
            return false;
        free(pk.text);
        pk.text = copy;
        pk.anchor = pk.end = 0;
        pk.clicks = 0;
    }
    memcpy(pk.lines, lines, (usize)count * sizeof(lines[0]));
    pk.count = count;
    pk.owner = owner;
    return true;
}

bool tbk_press(const void *owner, const char *text, const struct tbk_line *lines, int count,
               int x, int y, int mods)
{
    if (!text || !*text || !over(text, lines, count, x, y))
        return false;
    bool same = owner == pk.owner;
    if (!take(owner, text, lines, count))
        return false;
    int p = offset_at(x, y);
    pk.held = true;
    if ((mods & 1) && same) {            /* Shift-click: stretch from the anchor */
        pk.unit = 1;
        pk.u0 = pk.u1 = pk.anchor;
        set(pk.anchor, p);
        return true;
    }
    u64 now = gs_uptime();
    bool again = pk.clicks > 0 && now - pk.click_time <= 500 &&
                 p - pk.click_at <= 2 && pk.click_at - p <= 2;
    pk.clicks = again && pk.clicks < 3 ? pk.clicks + 1 : 1;
    pk.click_time = now;
    pk.click_at = p;
    pk.unit = pk.clicks;
    if (pk.unit == 1) {
        pk.u0 = pk.u1 = p;
    } else {
        int byte = p;                    /* the letter under the pointer */
        int k = offset_at(x - 4, y);
        if (k < p)
            byte = k;
        unit_range(byte, pk.unit, &pk.u0, &pk.u1);
    }
    set(pk.u0, pk.u1);
    tbx_invalidate();
    return true;
}

bool tbk_held(void)
{
    return pk.held && pk.owner;
}

void tbk_drag(int x, int y)
{
    if (!tbk_held())
        return;
    int p = offset_at(x, y);
    if (pk.unit <= 1) {
        set(pk.u0, p);
        return;
    }
    int u0, u1;
    unit_range(p, pk.unit, &u0, &u1);
    if (u0 >= pk.u0)
        set(pk.u0, u1 > pk.u1 ? u1 : pk.u1);
    else
        set(pk.u1, u0);
}

void tbk_let_go(void)
{
    pk.held = false;
}

bool tbk_any(void)
{
    return pk.owner && pk.anchor != pk.end;
}

bool tbk_owns(const void *owner)
{
    return owner && owner == pk.owner;
}

/* A right click on this text: if it's on nothing picked, the word under
 * the pointer is picked first, as on a Mac. Returns false if the click
 * isn't on the text. */
bool tbk_right_click(const void *owner, const char *text, const struct tbk_line *lines,
                     int count, int x, int y)
{
    if (!text || !*text || !over(text, lines, count, x, y))
        return false;
    bool had = owner == pk.owner && tbk_any();
    if (!take(owner, text, lines, count))
        return false;
    int p = offset_at(x, y);
    int from = pk.anchor < pk.end ? pk.anchor : pk.end, to = pk.anchor < pk.end ? pk.end : pk.anchor;
    if (!had || p < from || p > to) {
        int k = offset_at(x - 4, y);
        unit_range(k < p ? k : p, 2, &from, &to);
        set(from, to);
    }
    pk.held = false;
    return true;
}

void tbk_select_all(void)
{
    if (pk.owner && pk.text)
        set(0, (int)strlen(pk.text));
}

void tbk_copy(void)
{
    if (!tbk_any())
        return;
    int from = pk.anchor < pk.end ? pk.anchor : pk.end, to = pk.anchor < pk.end ? pk.end : pk.anchor;
    struct gs_scrap_kind k = { "TXT", pk.text + from, (u64)(to - from) };
    gs_scrap_put(&k, 1);                 /* a label or alert is never too big */
}

/* For painting a line of owner's text that starts at byte `start` and is
 * `len` long: the picked part of it, as byte offsets into the line, in
 * tbx_pick_from and tbx_pick_to (both 0: none). */
int tbx_pick_from, tbx_pick_to;

void tbk_paint_line(const void *owner, int start, int len)
{
    tbx_pick_from = tbx_pick_to = 0;
    if (!tbk_any() || owner != pk.owner)
        return;
    int from = pk.anchor < pk.end ? pk.anchor : pk.end, to = pk.anchor < pk.end ? pk.end : pk.anchor;
    from -= start;
    to -= start;
    if (from < 0)
        from = 0;
    if (to > len)
        to = len;
    if (from < to) {
        tbx_pick_from = from;
        tbx_pick_to = to;
    }
}

/* The Copy shortcut, the system key and C: taken here if something is
 * picked, before any menu. Returns true if used. */
bool tbk_key(int key)
{
    if (!tbk_any())
        return false;
    int letter = key & 0xff;
    /* Dialogs and alerts get the system key's letters as Ctrl keys
     * (tbe_modal_wait), so Ctrl-C (3) is Copy there too. */
    if (((key & TBX_COMMAND) && (letter == 'C' || letter == 'c')) || key == 3) {
        tbk_copy();
        return true;
    }
    return false;
}

/* Where the I-beam goes over these lines (for ws_text_areas), in the
 * Toolbox's real points. Returns how many were added. */
int tbk_areas(const char *text, const struct tbk_line *lines, int count,
              struct ws_text_area *out, int room)
{
    int n = 0;
    if (!text)
        return 0;
    for (int i = 0; i < count && n < room; i++) {
        const struct tbk_line *l = &lines[i];
        float w = tbg_text_width(text + l->start, (usize)l->len);
        if (w > l->cols * 8)
            w = (float)(l->cols * 8);
        if (w < 1)
            continue;
        out[n++] = (struct ws_text_area){ (u16)tbx_real(l->col * 8), (u16)tbx_real(l->row * 16),
                                          (u16)tbx_real((int)(w + 2.5f)), (u16)tbx_real(16) };
    }
    return n;
}
