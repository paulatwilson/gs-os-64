/* The Toolbox's alerts, text version: a centred box over everything.
 *
 *   ┌────────────────────────────────────┐
 *   │ strip in the alert's colour        │
 *   │                                    │
 *   │  !   Stop Shell 2 and everything   │
 *   │      running in it?                │
 *   │                                    │
 *   │              [ Stop ]  [< Keep >]  │
 *   └────────────────────────────────────┘
 *
 * The last button is the default, shown [< like this >]. The highlighted
 * button is the one Return presses: the default to begin with, moved by
 * Left, Right and Tab. Esc cancels. */

#include "tb_private.h"

#define MAX_BUTTONS 4

static struct {
    bool up;
    int kind;
    const char *message;
    char names[MAX_BUTTONS][24];
    int count, current;
} alert;

static const int kind_colour[3] = { TB_BLUE, TB_YELLOW, TB_RED };
static const char *const kind_sign[3] = { "i", "!", "x" };

/* Breaks the message into lines of at most `width` columns, at spaces.
 * Returns the number of lines; with `paint`, draws them too. */
static int wrap(const char *msg, int width, int row, int col, bool paint)
{
    int lines = 0;
    const char *s = msg;
    while (*s) {
        /* Find how much fits. */
        const char *p = s, *last_space = NULL, *end = s;
        int w = 0;
        while (*p && *p != '\n') {
            const char *q = p;
            u32 ch = tbx_utf8_next(&q);
            int cw = tbx_char_width(ch);
            if (w + cw > width)
                break;
            if (ch == ' ')
                last_space = p;
            w += cw;
            p = q;
            end = p;
        }
        if (*p && *p != '\n' && last_space)
            end = last_space;       /* break at the last space */
        if (end == s)               /* one long word: cut it */
            end = p > s ? p : s + 1;
        if (paint) {
            char line[256];
            usize n = (usize)(end - s) < sizeof(line) - 1 ? (usize)(end - s) : sizeof(line) - 1;
            memcpy(line, s, n);
            line[n] = '\0';
            tbx_text(row + lines, col, width, line, TB_DEFAULT, TB_DEFAULT, 0);
        }
        lines++;
        s = end;
        while (*s == ' ')
            s++;
        if (*s == '\n')
            s++;
    }
    return lines;
}

static int button_width(int i)
{
    int w = 0;
    for (const char *s = alert.names[i]; *s;)
        w += tbx_char_width(tbx_utf8_next(&s));
    return w + 2;                    /* " name " */
}

void tba_paint(void)
{
    if (!alert.up)
        return;
    tbx_cursor(-1, 0);
    int rows, cols;
    tbx_size(&rows, &cols);

    int buttons = 0;
    for (int i = 0; i < alert.count; i++)
        buttons += button_width(i) + 2;
    int width = 44;
    if (buttons + 4 > width)
        width = buttons + 4;
    if (width > cols - 2)
        width = cols - 2;
    int text_width = width - 10;
    if (text_width < 4)
        text_width = 4;
    int lines = wrap(alert.message, text_width, 0, 0, false);
    int height = lines + 6;
    if (height > rows)
        height = rows;
    int top = (rows - height) / 2, left = (cols - width) / 2;

    tbx_fill(top, left, height, width, ' ', TB_DEFAULT, TB_DEFAULT, 0);
    tbx_box(top, left, height, width, TB_WHITE);
    int colour = kind_colour[alert.kind];
    tbx_fill(top + 1, left + 1, 1, width - 2, ' ', TB_DEFAULT, colour, 0);
    tbx_text(top + 3, left + 3, 1, kind_sign[alert.kind], colour, TB_DEFAULT, TB_BOLD);
    wrap(alert.message, text_width, top + 3, left + 7, true);

    /* Buttons, on the right, the default last. */
    int x = left + width - 2 - buttons + 2;
    int row = top + height - 2;
    for (int i = 0; i < alert.count; i++) {
        char b[40];
        snprintf(b, sizeof(b), " %s ", alert.names[i]);
        /* Blocks, as in dialogs: the one with the keys white, the
         * default (the last) blue, the others grey. */
        bool current = i == alert.current, deflt = i == alert.count - 1;
        x += tbx_text(row, x, button_width(i), b, current || deflt ? TB_BLACK : TB_WHITE,
                      current ? TB_WHITE : deflt ? TB_BLUE : TB_DARK_GREY, 0);
        x += 2;
    }
}

int tb_alert(int kind, const char *message, const char *buttons)
{
    if (kind < TB_NOTE || kind > TB_STOP)
        kind = TB_NOTE;
    alert.kind = kind;
    alert.message = message;
    alert.count = 0;
    const char *s = buttons && *buttons ? buttons : "OK";
    while (*s && alert.count < MAX_BUTTONS) {
        const char *bar = strchr(s, '|');
        usize len = bar ? (usize)(bar - s) : strlen(s);
        if (len >= sizeof(alert.names[0]))
            len = sizeof(alert.names[0]) - 1;
        memcpy(alert.names[alert.count], s, len);
        alert.names[alert.count][len] = '\0';
        alert.count++;
        s = bar ? bar + 1 : s + len;
    }
    alert.current = alert.count - 1;
    alert.up = true;
    tbx_invalidate();
    print("\a");                     /* the beep, a nod to the Apple II */

    int result = -1;
    tbe_modal_start();
    for (;;) {
        tbx_paint_and_send();
        int key = tbe_modal_key(TB_FOREVER);
        if (key < 0)
            break;                   /* being stopped */
        if (key == 0)
            continue;
        int base = GS_KEY_BASE(key);
        if (key == GS_KEY_REDRAW) {
            tbe_redraw();
        } else if (key == GS_KEY_ESCAPE) {
            break;
        } else if (key == GS_KEY_RETURN) {
            result = alert.current;
            break;
        } else if (base == GS_KEY_LEFT || (base == GS_KEY_TAB && (key & GS_KEY_SHIFT))) {
            alert.current = (alert.current + alert.count - 1) % alert.count;
        } else if (base == GS_KEY_RIGHT || base == GS_KEY_TAB) {
            alert.current = (alert.current + 1) % alert.count;
        } else if (key > ' ' && key < 127) {
            /* A button's first letter presses it. */
            int k = key | 0x20, found = -1;
            for (int i = 0; i < alert.count && found < 0; i++)
                if ((alert.names[i][0] | 0x20) == k)
                    found = i;
            if (found >= 0) {
                result = found;
                break;
            }
        }
        tbx_invalidate();
    }
    tbe_modal_end();
    alert.up = false;
    tbx_invalidate();
    return result;
}
