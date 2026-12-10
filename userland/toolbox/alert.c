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

static int alert_held = -1;        /* a button held down with the pointer, or -1 */
static bool alert_held_over;
static u64 alert_held_at;

static struct {
    bool up;
    int kind;
    const char *message;
    char names[MAX_BUTTONS][24];
    int count, current;
    int button_row, button_x[MAX_BUTTONS];   /* where they were last painted, for clicks */
    struct tbk_line lines[TBK_LINES];        /* the message's lines, last painted (pick.c) */
    int line_count;
} alert;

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
            if (lines < TBK_LINES) {           /* kept, so its words can be picked */
                alert.lines[lines] = (struct tbk_line){ row + lines, col, width, (int)(s - msg), (int)n };
                alert.line_count = lines + 1;
            }
            tbk_paint_line(&alert, (int)(s - msg), (int)n);
            tbp->message(row + lines, col, width, line);
            tbx_pick_from = tbx_pick_to = 0;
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

/* The box's size on a screen of rows by cols, and the room for the
 * message and the buttons. */
static void measure(int rows, int cols, int *height, int *width, int *text_width, int *buttons)
{
    *buttons = 0;
    for (int i = 0; i < alert.count; i++)
        *buttons += button_width(i) + 2;
    *width = 44;
    if (*buttons + 4 > *width)
        *width = *buttons + 4;
    if (*width > cols - 2)
        *width = cols - 2;
    *text_width = *width - 10;
    if (*text_width < 4)
        *text_width = 4;
    int lines = wrap(alert.message, *text_width, 0, 0, false);
    *height = lines + 6;
    if (*height > rows)
        *height = rows;
}

void tba_paint(void)
{
    if (!alert.up)
        return;
    tbp->cursor(-1, 0);
    int rows, cols;
    tbx_size(&rows, &cols);
    int height, width, text_width, buttons;
    measure(rows, cols, &height, &width, &text_width, &buttons);
    int top = (rows - height) / 2, left = (cols - width) / 2;

    tbp->alert_box(top, left, height, width, alert.kind);
    wrap(alert.message, text_width, top + 3, left + 7, true);

    /* Buttons, on the right, the default last. */
    int x = left + width - 2 - buttons + 2;
    int row = top + height - 2;
    alert.button_row = row;
    for (int i = 0; i < alert.count; i++) {
        /* As in dialogs: the default is the last. */
        int state = (i == alert.current ? TBP_LIT : 0) | (i == alert.count - 1 ? TBP_DEFAULT : 0) |
                    (i == alert_held && alert_held_over ? TBP_PRESSED : 0) |
                    (tbx_pointer.on && tbx_pointer.alert &&
                     tba_click(tbx_pointer.y / TBX_CELL_H, tbx_pointer.x / TBX_CELL_W) == i ? TBP_HOVER : 0);
        alert.button_x[i] = x;
        x += tbp->button(row, x, button_width(i), alert.names[i], state);
        x += 2;
    }
}

/* The message's lines as last painted, for picking its words. */
int tba_lines(const char **text, struct tbk_line *lines, int room)
{
    *text = alert.up ? alert.message : NULL;
    if (!alert.up || !alert.message)
        return 0;
    int n = alert.line_count < room ? alert.line_count : room;
    memcpy(lines, alert.lines, (usize)n * sizeof(lines[0]));
    return n;
}

bool tba_up(void)
{
    return alert.up;
}

/* Graphics: the alert's own window is the box (its edge a margin). */
void tba_size(int *rows, int *cols)
{
    int text_width, buttons;
    measure(40, 72, rows, cols, &text_width, &buttons);
}

int tba_click(int row, int col)
{
    if (!alert.up || row != alert.button_row)
        return -1;
    for (int i = 0; i < alert.count; i++)
        if (col >= alert.button_x[i] && col < alert.button_x[i] + button_width(i))
            return i;
    return -1;
}

int tb_alert(int kind, const char *message, const char *buttons)
{
    if (kind < TB_NOTE || kind > TB_STOP)
        kind = TB_NOTE;
    /* Stop alerts are kept in the system log too (design-notes, Alerts;
     * Paul's choice, 7 Dec 2026). The log says which program it was. */
    if (kind == TB_STOP && message)
        gs_log_warning("Stop alert: %s", message);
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
    alert.line_count = 0;
    alert.up = true;
    tbx_invalidate();
    print("\a");                     /* the beep, a nod to the Apple II */

    int result = -1;
    alert_held = -1;
    tbe_modal_start();
    for (;;) {
        tbx_paint_and_send();
        struct tbx_input in;
        tbe_modal_wait(TB_FOREVER, &in);
        if (in.kind == TBX_STOPPING)
            break;                   /* being stopped */
        if (in.kind == TBX_CLOSE && in.window == NULL)
            break;                   /* its close box: as Esc */
        if (in.kind == TBX_CLICK && in.window == NULL) {
            int b = tba_click(in.row, in.col);
            if (b >= 0) {                /* lit while held; chosen when let go over it */
                alert_held = b;
                alert_held_over = true;
                alert_held_at = gs_uptime();
                tbx_invalidate();
                continue;
            }
            if (!tbk_press(&alert, alert.message, alert.lines, alert.line_count, in.x, in.y, in.mods))
                tbk_clear();                 /* its words can be picked and copied (pick.c) */
            tbx_invalidate();
            continue;
        }
        if ((in.kind == TBX_MOVED || in.kind == TBX_LET_GO) && alert_held >= 0) {
            bool over = tba_click(in.y / TBX_CELL_H, in.x / TBX_CELL_W) == alert_held;
            if (in.kind == TBX_LET_GO) {
                int b = alert_held;
                u64 shown = gs_uptime() - alert_held_at;
                if (over && shown < 90) {    /* a quick click: seen pressed a moment */
                    tbx_invalidate();
                    tbx_paint_and_send();
                    gs_sleep(90 - shown);
                }
                alert_held = -1;
                tbx_invalidate();
                if (over) {
                    result = b;
                    break;
                }
            } else if (over != alert_held_over) {
                alert_held_over = over;
                tbx_invalidate();
            }
            continue;
        }
        if ((in.kind == TBX_MOVED || in.kind == TBX_LET_GO) && tbk_held()) {
            tbk_drag(in.x, in.y);
            if (in.kind == TBX_LET_GO)
                tbk_let_go();
            tbx_invalidate();
            continue;
        }
        if (in.kind == TBX_CONTEXT && in.window == NULL) {   /* a right click: Copy, Select All */
            if (tbk_right_click(&alert, alert.message, alert.lines, alert.line_count, in.x, in.y)) {
                tb_event click;
                memset(&click, 0, sizeof(click));
                click.kind = TB_EVENT_CONTEXT;
                click.rows = in.row;
                click.columns = in.col;
                click.x = in.x;
                click.y = in.y;
                tb_context_menu(&click, tbk_any() ? "Copy|-|Select All" : "!Copy|-|Select All");
            }
            tbx_invalidate();
            continue;
        }
        if (in.kind == TBX_CONTEXT_CHOICE && in.window == NULL) {
            if (tbc_context_choosable(in.col) && tbk_owns(&alert)) {
                if (in.col == 0)
                    tbk_copy();
                else if (in.col == 2)
                    tbk_select_all();
            }
            tbx_invalidate();
            continue;
        }
        if (in.kind == TBX_KEY && tbk_key(in.key))
            continue;                        /* Copy, with its words picked */
        if (in.kind != TBX_KEY && in.kind != TBX_REDRAW)
            continue;
        int key = in.key;
        int base = GS_KEY_BASE(key);
        if (in.kind == TBX_REDRAW) {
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
    tbk_forget(&alert);
    alert.up = false;
    tbx_invalidate();
    return result;
}
