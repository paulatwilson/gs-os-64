/* libgs screen: drawing anywhere on the screen, and reading special keys.
 *
 * For full-screen programs such as an editor. The screen today is a
 * terminal on the other end of a serial line, so these send it the
 * standard "escape codes" (ESC [ ...) that move the cursor, clear and so
 * on, and turn the codes it sends for arrow keys back into single keys.
 *
 * Rows and columns count from 1: row 1 is the top line, column 1 the
 * left edge. */

#include "gs.h"

void gs_screen_size(int *rows, int *columns)
{
    int s = gs_console(GS_CONSOLE_SIZE, 0);
    *rows = s > 0 ? GS_SIZE_ROWS(s) : 24;
    *columns = s > 0 ? GS_SIZE_COLUMNS(s) : 80;
}

int gs_full_screen(bool on)
{
    if (!on) {
        print(C_RESET "\x1b[?25h");       /* the system then puts back what was there */
        return gs_console(GS_CONSOLE_FULL_SCREEN, 0);
    }
    int err = gs_console(GS_CONSOLE_FULL_SCREEN, 1);
    if (err == GS_OK)
        gs_clear_screen();
    return err;
}

void gs_move_to(int row, int column)   { printf("\x1b[%d;%dH", row, column); }
void gs_clear_screen(void)             { print("\x1b[2J\x1b[H"); }
void gs_clear_line(void)               { print("\x1b[K"); }
void gs_show_cursor(bool show)         { print(show ? "\x1b[?25h" : "\x1b[?25l"); }

/* ---- Keys ----
 *
 * Special keys arrive as several characters: ESC [ A for up, ESC [ 5 ~
 * for Page Up, and so on (some terminals send ESC O A instead). They
 * come in a quick burst, so after an ESC we wait a moment for the rest.
 * If nothing follows, it was the Esc key itself.
 *
 * Shift, Alt and Ctrl held with a special key are sent as a second
 * number, the xterm way: ESC [ 1 ; 2 D is Shift-Left, ESC [ 5 ; 5 ~ is
 * Ctrl-Page Up. The number is 1 plus 1 for Shift, 2 for Alt, 4 for Ctrl.
 * Shift-Tab arrives as ESC [ Z. */

#define FOLLOW_MS 40

static int tilde_key(int n)
{
    switch (n) {
    case 1: case 7: return GS_KEY_HOME;
    case 2:         return GS_KEY_INSERT;
    case 3:         return GS_KEY_DELETE;
    case 4: case 8: return GS_KEY_END;
    case 5:         return GS_KEY_PAGE_UP;
    case 6:         return GS_KEY_PAGE_DOWN;
    default:        return 0;
    }
}

static int letter_key(int c)
{
    switch (c) {
    case 'A': return GS_KEY_UP;
    case 'B': return GS_KEY_DOWN;
    case 'C': return GS_KEY_RIGHT;
    case 'D': return GS_KEY_LEFT;
    case 'H': return GS_KEY_HOME;
    case 'F': return GS_KEY_END;
    case 'Z': return GS_KEY_TAB | GS_KEY_SHIFT;
    default:  return 0;
    }
}

/* The xterm modifier number as GS_KEY_ bits. */
static int modifiers(int m)
{
    if (m < 2)
        return 0;
    m -= 1;
    return ((m & 1) ? GS_KEY_SHIFT : 0) | ((m & 2) ? GS_KEY_ALT : 0) | ((m & 4) ? GS_KEY_CTRL : 0);
}

static int with(int key, int mods)
{
    return key ? key | mods : 0;
}

static int escape_sequence(void)
{
    int c = gs_read_key(FOLLOW_MS);
    if (c < 0)
        return GS_KEY_ESCAPE;              /* just Esc */
    if (c == 'O') {
        c = gs_read_key(FOLLOW_MS);
        return c > 0 ? letter_key(c) : 0;
    }
    if (c != '[')
        return 0;                          /* Esc then a key: not one we know */

    /* ESC [ numbers ; numbers, then a final letter or ~. */
    int first = 0, second = 0, number = 0, count = 0;
    for (;;) {
        c = gs_read_key(FOLLOW_MS);
        if (c <= 0)
            return 0;
        if (c >= '0' && c <= '9') {
            number = number * 10 + (c - '0');
        } else if (c == ';') {
            if (count++ == 0)
                first = number;
            number = 0;
        } else {
            if (count == 0)
                first = number;
            else if (count == 1)
                second = number;
            int mods = modifiers(second);
            return c == '~' ? with(tilde_key(first), mods) : with(letter_key(c), mods);
        }
    }
}

int gs_get_key(u64 timeout_ms)
{
    int c = gs_read_key(timeout_ms);
    switch (c) {
    case GS_ERR_NO_KEY: return 0;
    case 0:    return GS_KEY_CTRL_SPACE;
    case 0x1b: return escape_sequence();
    case 127:  return GS_KEY_BACKSPACE;    /* terminals differ: some send 8, some 127 */
    case '\n': return GS_KEY_RETURN;
    default:   return c;                   /* a key, or an error (being stopped) */
    }
}
