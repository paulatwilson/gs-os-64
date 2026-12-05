/* windowserver: owns the screen, the keyboard and the pointer.
 *
 * Phase 4, stage 3: the first piece. Later it stacks every program's
 * windows and hands each click and key to the right one; it never draws
 * what's inside a window (desktop-spec.md, "Who draws"). For now:
 *
 *   - init starts it once the startup screen has faded. It takes the
 *     screen and fills it with our dark grey.
 *   - It takes the keyboard and pointer (GS_CALL_INPUT) and shows the
 *     pointer, black with a white edge (Paul's choice), drawn with Ink
 *     and shown by the display as the hardware pointer.
 *   - The pointer follows a tablet (is at) or a mouse (moved by).
 *   - Keys become letters through the keyboard layout (libgs keyboard.h),
 *     and are printed in grey on the system console, with clicks, until
 *     the graphical login can take them.
 *   - It makes key repeats itself: a held key repeats after a pause, then
 *     steadily (Paul's choice: repeats are the window server's, from each
 *     person's settings; the defaults for now, as nobody is logged in).
 *   - It lends the screen to GS/Term, the CLI on the screen (Paul's
 *     choice): GS/Term asks through the letterbox, the window server hides
 *     the pointer and steps aside, but keeps the keyboard and types each
 *     key into the front console as the serial line would (letters as
 *     UTF-8, arrows as ESC [ A and so on). When GS/Term gives the screen
 *     back (it ends, or crashes), the screen's bell rings and it takes it
 *     back. If someone else has the screen when it starts, it waits for
 *     it the same way.
 *   - It sleeps on its bells (gs_bell_wait): input, the letterbox and the
 *     screen each ring their own, so it wakes only when there's something
 *     to do, or a key repeat is due.
 *
 * With no screen (make run-text) it ends at once and isn't started
 * again. */

#include "gs.h"
#include "ink.h"
#include "keyboard.h"
#include "windowserver.h"

#define BACKGROUND      INK_HEX(0x1C1C24)
#define REPEAT_DELAY_MS 500           /* hold this long before a key repeats */
#define REPEAT_EVERY_MS 33            /* then about 30 a second */
/* Bells (gs_bell_wait): one sleep covers everything it waits for. */
#define BELL_INPUT  0                  /* keys, moves and clicks have come */
#define BELL_BOX    1                  /* a letter in the letterbox */
#define BELL_SCREEN 2                  /* the screen has been given back */

static struct gs_screen_info screen;
static ink_canvas canvas;
static bool have_screen;               /* false while it's lent (or someone else had it first) */
static bool have_pointer;              /* a mouse or tablet is there */

/* ---- The pointer ----
 * A classic arrow, in points with its tip at 0,0: the black arrow, and
 * the same outline pushed out by one point all round for its white edge
 * (worked out once, with sharp corners kept sharp). Straight up and
 * across edges sit on whole points, so they stay crisp. */
static const float arrow[][2] = {
    { 0, 0 }, { 0, 16 }, { 4, 12 }, { 7, 18 }, { 9, 17 }, { 6, 11 }, { 11, 11 },
};
static const float edge[][2] = {
    { -1, -2.41f }, { -1, 18.41f }, { 3.73f, 13.69f }, { 6.55f, 19.34f }, { 10.34f, 17.45f },
    { 7.62f, 12 }, { 13.41f, 12 },
};
#define TIP_X 2                       /* where the tip sits in the picture, in points */
#define TIP_Y 3

static u32 pointer_pixels[GS_POINTER_SIZE * GS_POINTER_SIZE];

static void outline(ink_path *p, const float (*pts)[2], int n)
{
    ink_move_to(p, TIP_X + pts[0][0], TIP_Y + pts[0][1]);
    for (int i = 1; i < n; i++)
        ink_line_to(p, TIP_X + pts[i][0], TIP_Y + pts[i][1]);
    ink_close(p);
}

static bool make_pointer(void)
{
    ink_canvas pc;
    int scale = (int)screen.scale;
    memset(pointer_pixels, 0, sizeof(pointer_pixels));     /* see-through */
    ink_canvas_init(&pc, pointer_pixels, GS_POINTER_SIZE, GS_POINTER_SIZE, GS_POINTER_SIZE, scale);
    ink_path *p = ink_new_path();
    if (!p)
        return false;
    outline(p, edge, 7);
    ink_fill_path(&pc, p, INK_HEX(0xFFFFFF));
    ink_clear_path(p);
    outline(p, arrow, 7);
    ink_fill_path(&pc, p, INK_HEX(0x000000));
    ink_dispose_path(p);

    /* Ink mixes into see-through dots as premultiplied colour (a half-
     * covered white dot is 50% grey, 50% solid). The display wants
     * straight colour, so undo that: the dot becomes white, 50% solid. */
    for (int i = 0; i < GS_POINTER_SIZE * GS_POINTER_SIZE; i++) {
        u32 c = pointer_pixels[i], a = c >> 24;
        if (a == 0 || a == 255)
            continue;
        u32 out = a << 24;
        for (int shift = 0; shift < 24; shift += 8) {
            u32 v = ((c >> shift) & 0xff) * 255 / a;
            out |= (v > 255 ? 255 : v) << shift;
        }
        pointer_pixels[i] = out;
    }
    int err = gs_screen_pointer(pointer_pixels, (u32)(TIP_X * scale), (u32)(TIP_Y * scale));
    if (err) {
        printf(C_RED "  [windowserver] can't show the pointer: %s" C_RESET "\n", gs_error_text(err));
        return false;
    }
    return true;
}

/* ---- Where the pointer is ---- */

static i64 at_x, at_y;                 /* in dots */

static void move_pointer(i64 x, i64 y)
{
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= screen.width) x = screen.width - 1;
    if (y >= screen.height) y = screen.height - 1;
    if (x == at_x && y == at_y)
        return;
    at_x = x;
    at_y = y;
    if (have_screen)
        gs_screen_pointer_at((u32)x, (u32)y);
}

/* ---- Keys ---- */

static gs_keyboard *layout;
static struct gs_typing typing;
static u32 mods;                       /* GS_MOD_... held, and Caps Lock */
static u8 mod_keys;                    /* which of the 8 modifier keys (0xE0 to 0xE7) are down */

/* Work out mods from the modifier keys down, so letting go of one
 * Shift while the other is held still counts as Shift. */
static void update_mods(void)
{
    u32 m = mods & GS_MOD_CAPS;
    for (u16 k = 0; k < 8; k++)
        if (mod_keys & (1u << k))
            m |= gs_key_modifier((u16)(0xe0 + k));
    mods = m;
}
static u16 held;                       /* the key repeating, 0 if none */
static u64 next_repeat;
static u32 repeats;

static const char *button_name(u16 b)
{
    switch (b) {
    case 1: return "left";
    case 2: return "right";
    case 3: return "middle";
    default: return "other";
    }
}

/* A key went down, or repeated: type it. Only a key's first press is
 * printed; repeats are counted and reported when it's let go. */
/* The bytes a terminal sends for a key that isn't a letter, as the
 * serial line would bring them (xterm's codes, which gs_get_key reads):
 * arrows ESC [ A, with modifiers ESC [ 1 ; m A; Delete ESC [ 3 ~. */
static int terminal_bytes(u16 code, u32 m, char *b)
{
    int x = 1 + (m & GS_MOD_SHIFT ? 1 : 0) + (m & GS_MOD_ALT ? 2 : 0) + (m & GS_MOD_CTRL ? 4 : 0);
    char letter = 0;
    int tilde = 0;
    switch (code) {
    case 0x52: letter = 'A'; break;              /* Up */
    case 0x51: letter = 'B'; break;              /* Down */
    case 0x4f: letter = 'C'; break;              /* Right */
    case 0x50: letter = 'D'; break;              /* Left */
    case 0x4a: letter = 'H'; break;              /* Home */
    case 0x4d: letter = 'F'; break;              /* End */
    case 0x49: tilde = 2; break;                 /* Insert */
    case 0x4c: tilde = 3; break;                 /* Delete */
    case 0x4b: tilde = 5; break;                 /* Page Up */
    case 0x4e: tilde = 6; break;                 /* Page Down */
    case GS_USB_ESCAPE:    b[0] = 0x1b; return 1;
    case GS_USB_BACKSPACE: b[0] = 0x7f; return 1;   /* as a Mac's Terminal sends it */
    case GS_USB_TAB:
        if (m & GS_MOD_SHIFT) { memcpy(b, "\x1b[Z", 3); return 3; }
        b[0] = '\t';
        return 1;
    default:
        return 0;
    }
    if (letter)
        return x > 1 ? snprintf(b, 16, "\x1b[1;%d%c", x, letter) : snprintf(b, 16, "\x1b[%c", letter);
    return x > 1 ? snprintf(b, 16, "\x1b[%d;%d~", tilde, x) : snprintf(b, 16, "\x1b[%d~", tilde);
}

/* While the screen is lent, keys go to the front console. */
static void type_into_console(u16 code, const u32 *out, int n)
{
    char b[16];
    int len = 0;
    if (mods & GS_MOD_CTRL) {
        /* Ctrl and a letter is its control code (Ctrl-C is 3), Ctrl-Space 0. */
        if (code >= 0x04 && code <= 0x1d && !(mods & (GS_MOD_ALT | GS_MOD_SYSTEM)))
            b[len++] = (char)(code - 0x04 + 1);
        else if (code == GS_USB_SPACE)
            b[len++] = 0;
        else
            len = terminal_bytes(code, mods, b);
    } else if ((len = terminal_bytes(code, mods, b)) == 0) {
        for (int i = 0; i < n && len < 12; i++)
            len += gs_utf8(out[i], b + len);
    }
    if (len)
        gs_console_type(b, (u32)len);
}

static void key(u16 code, bool repeat)
{
    u32 out[2];
    int n = gs_keyboard_type(layout, &typing, code, mods, out);
    if (!have_screen) {
        type_into_console(code, out, n);
        return;
    }
    if (repeat)
        return;
    char name[16], text[16] = "";
    for (int i = 0; i < n; i++) {
        char b[5];
        u32 c = out[i];
        if (c == '\r') { strlcat(text, "\\r", sizeof(text)); continue; }
        if (c == '\t') { strlcat(text, "\\t", sizeof(text)); continue; }
        gs_utf8(c, b);
        strlcat(text, b, sizeof(text));
    }
    if (n)
        printf(C_GREY "  [windowserver] key %s (0x%02x) types \"%s\"" C_RESET "\n",
               gs_key_name(code, name, sizeof(name)), code, text);
    else if (typing.dead)
        printf(C_GREY "  [windowserver] key %s (0x%02x): an accent, waiting for its letter" C_RESET "\n",
               gs_key_name(code, name, sizeof(name)), code);
    else
        printf(C_GREY "  [windowserver] key %s (0x%02x)" C_RESET "\n",
               gs_key_name(code, name, sizeof(name)), code);
}

static void handle(const struct gs_input_event *e)
{
    switch (e->kind) {
    case GS_INPUT_AT:
        /* 0 is the left (top) edge of the screen, 65535 the right (bottom). */
        move_pointer(((i64)e->x * screen.width + 32767) / 65535, ((i64)e->y * screen.height + 32767) / 65535);
        break;
    case GS_INPUT_MOVE:
        /* One mouse step is one dot for now; speed and acceleration
         * come with the Mouse panel. */
        move_pointer(at_x + e->x, at_y + e->y);
        break;
    case GS_INPUT_BUTTON_DOWN:
    case GS_INPUT_BUTTON_UP:
        if (!have_screen)
            break;                    /* GS/Term has no use for clicks yet */
        printf(C_GREY "  [windowserver] %s button %s at %ld, %ld" C_RESET "\n", button_name(e->code),
               e->kind == GS_INPUT_BUTTON_DOWN ? "down" : "up", at_x, at_y);
        break;
    case GS_INPUT_WHEEL:
        if (!have_screen)
            break;
        printf(C_GREY "  [windowserver] wheel %d across, %d down" C_RESET "\n", (int)e->x, (int)e->y);
        break;
    case GS_INPUT_KEY_DOWN:
        if (e->code == GS_USB_CAPS_LOCK) {
            mods ^= GS_MOD_CAPS;
            if (have_screen)
                printf(C_GREY "  [windowserver] Caps Lock %s" C_RESET "\n", mods & GS_MOD_CAPS ? "on" : "off");
            break;
        }
        if (gs_key_is_modifier(e->code)) {
            mod_keys |= (u8)(1u << (e->code - 0xe0));
            update_mods();
            break;
        }
        key(e->code, false);
        held = e->code;               /* the newest key is the one that repeats */
        repeats = 0;
        next_repeat = gs_uptime() + REPEAT_DELAY_MS;
        break;
    case GS_INPUT_KEY_UP:
        if (gs_key_is_modifier(e->code) && e->code != GS_USB_CAPS_LOCK) {
            mod_keys &= (u8)~(1u << (e->code - 0xe0));
            update_mods();
        }
        if (e->code == held) {
            if (repeats && have_screen)
                printf(C_GREY "  [windowserver] it repeated %u times" C_RESET "\n", repeats);
            held = 0;
        }
        break;
    }
}

/* Take the screen (back): our grey, and the pointer where it was. If
 * someone else has it, ask for the screen's bell when they give it back. */
static void take_screen(void)
{
    int err = gs_screen_open(&screen);
    if (err == GS_ERR_BUSY) {
        gs_screen_bell(BELL_SCREEN);
        err = gs_screen_open(&screen);         /* in case it came free just then */
        if (err == GS_ERR_BUSY)
            return;
    }
    if (err) {
        printf(C_RED "  [windowserver] can't use the screen: %s" C_RESET "\n", gs_error_text(err));
        return;
    }
    have_screen = true;
    ink_canvas_init(&canvas, (u32 *)screen.pixels, (int)screen.width, (int)screen.height,
                    (int)(screen.row_bytes / 4), (int)screen.scale);
    ink_fill(&canvas, BACKGROUND);
    int x, y, w, h;
    if (ink_take_changed(&canvas, &x, &y, &w, &h))
        gs_screen_show((u32)x, (u32)y, (u32)w, (u32)h);
    if (have_pointer) {
        if (at_x < 0)
            move_pointer(screen.width / 2, screen.height / 2);
        else
            gs_screen_pointer_at((u32)at_x, (u32)at_y);
        make_pointer();
    }
}

/* GS/Term asked: step aside, and be rung when it gives the screen back. */
static void lend_screen(void)
{
    if (!have_screen)
        return;
    gs_screen_close();                         /* hides the pointer too */
    have_screen = false;
    gs_screen_bell(BELL_SCREEN);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    /* Is there a screen at all? (Another program may have it: then wait.) */
    int err = gs_screen_open(&screen);
    if (err == GS_ERR_NOT_FOUND)
        return 0;                      /* no screen: text only, nothing to do */
    if (err && err != GS_ERR_BUSY) {
        printf(C_RED "  [windowserver] can't use the screen: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }
    if (!err)
        gs_screen_close();             /* take_screen opens it properly */

    int box = gs_box_open(WINDOWSERVER_BOX, GS_POST_SYSTEM);
    if (box < 0)
        printf(C_RED "  [windowserver] can't open its letterbox: %s" C_RESET "\n", gs_error_text(box));
    else
        gs_box_bell(box, BELL_BOX);

    struct gs_input_info info = { 0, 0 };
    int input = gs_input_open(&info);
    if (input && input != GS_ERR_NOT_FOUND)
        printf(C_RED "  [windowserver] can't use the keyboard and pointer: %s" C_RESET "\n",
               gs_error_text(input));
    if (!input)
        gs_input_bell(BELL_INPUT);
    have_pointer = !input && (info.devices & (GS_INPUT_HAS_MOUSE | GS_INPUT_HAS_TABLET));
    at_x = at_y = -1;

    char why[120];
    layout = gs_keyboard_open(GS_KEYBOARD_DEFAULT, why, sizeof(why));
    if (!layout)
        printf(C_RED "  [windowserver] can't use the \"%s\" keyboard layout: %s" C_RESET "\n",
               GS_KEYBOARD_DEFAULT, why);

    take_screen();

    struct gs_input_event events[32];
    for (;;) {
        /* Sleep until something rings, or the next key repeat is due. */
        u64 now = gs_uptime(), wait = GS_FOREVER;
        if (held)
            wait = next_repeat > now ? next_repeat - now : 0;
        u32 rang = gs_bell_wait(GS_BELL(BELL_INPUT) | GS_BELL(BELL_BOX) | GS_BELL(BELL_SCREEN), wait);

        if (rang & GS_BELL(BELL_INPUT)) {
            int n;
            while ((n = gs_input_collect(events, 32, 0)) > 0)
                for (int i = 0; i < n; i++)
                    handle(&events[i]);
        }

        /* Repeats due. If we fell behind, skip the missed ones rather
         * than typing a burst. */
        now = gs_uptime();
        if (held && now >= next_repeat) {
            key(held, true);
            repeats++;
            next_repeat += REPEAT_EVERY_MS;
            if (next_repeat <= now)
                next_repeat = now + REPEAT_EVERY_MS;
        }

        /* Letters: GS/Term asking for the screen. */
        if (rang & GS_BELL(BELL_BOX)) {
            struct gs_message m;
            int len;
            while ((len = gs_box_collect(box, &m, 0)) >= 0) {
                if (len < (int)sizeof(struct windowserver_message))
                    continue;                  /* not one of ours */
                struct windowserver_message w;
                memcpy(&w, m.data, sizeof(w));
                if (w.kind == WINDOWSERVER_LEND_SCREEN && m.from_user == GS_UID_SYSTEM)
                    lend_screen();
            }
        }

        /* The screen has been given back. */
        if ((rang & GS_BELL(BELL_SCREEN)) && !have_screen)
            take_screen();
    }
}
