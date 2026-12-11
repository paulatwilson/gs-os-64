/* windowserver: owns the screen, the keyboard and the pointer.
 *
 * Phase 4. Later it stacks every program's windows and hands each click
 * and key to the right one; it never draws what's inside a window
 * (desktop-spec.md, "Who draws"). For now:
 *
 *   - init starts it straight after the startup screen. It waits for the
 *     screen to be given back, then fills it with our dark grey.
 *   - It takes the keyboard and pointer (GS_CALL_INPUT) and shows the
 *     pointer, black with a white edge (Paul's choice), drawn with Ink
 *     and shown by the display as the hardware pointer. The pointer is
 *     always its own, even while another program has the screen.
 *   - The pointer follows a tablet (is at) or a mouse (moved by).
 *   - Keys become letters through the keyboard layout (libgs keyboard.h).
 *   - It makes key repeats itself: a held key repeats after a pause, then
 *     steadily (Paul's choice: repeats are the window server's, from each
 *     person's settings; the defaults for now).
 *   - It lends the screen to one system program at a time
 *     (windowserver.h): GS/Term, the CLI on the screen, which gets keys
 *     typed into the front console as the serial line would (letters as
 *     UTF-8, arrows as ESC [ A and so on), with the pointer hidden; and
 *     the login screen, which gets keys and clicks in its letterbox, with
 *     the pointer still shown. When the borrower gives the screen back
 *     (it ends, or crashes), the screen's bell rings and it takes it back.
 *     A borrower asking while the startup screen still has the screen is
 *     given it as soon as it's free, so the grey never shows.
 *   - With the screen its own and nobody borrowing, keys and clicks are
 *     printed in grey on the system console.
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
#include "loginwindow.h"
#include "names.h"
#include "icons.h"
#include "settings.h"
#include "math.h"
#include "date.h"
#include "timezone.h"
#include "windowserver/gpu.h"
#include <string.h>

#define BACKGROUND      INK_HEX(0x1C1C24)
#define REPEAT_DELAY_MS 500           /* hold this long before a key repeats */
#define REPEAT_EVERY_MS 33            /* then about 30 a second */
#define SWITCHER_TINY       10.0f
/* Bells (gs_bell_wait): one sleep covers everything it waits for. */
#define BELL_INPUT  0                  /* keys, moves and clicks have come */
#define BELL_BOX    1                  /* a letter in the letterbox */
#define BELL_SCREEN 2                  /* the screen has been given back */

static struct gs_screen_info screen;
static ink_canvas canvas;
static bool have_screen;               /* false while it's lent (or someone else had it first) */
static bool have_pointer;              /* a mouse or tablet is there */
static bool pointer_shown;

/* The borrower (windowserver.h). */
enum { LEND_NONE, LEND_WAITING, LEND_GIVEN };
static int lend;                       /* LEND_WAITING: asked, the screen isn't free yet */
static char lend_box[GS_BOX_NAME];
/* One asking while it's lent (a screen saver, as the login screen ends) is next. */
static bool next_waiting;
static char next_box[GS_BOX_NAME];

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

/* The person's pointer size (System Settings, Display; Paul, 8 Dec 2026):
 * Normal, or Large at 1.4 times, the most that keeps the arrow inside the
 * display's 64-dot pointer at 2 dots a point. Everything in the picture
 * is in points times this. */
#define POINTER_LARGE 1.4f
static float pointer_k = 1.0f;

static void outline(ink_path *p, const float (*pts)[2], int n)
{
    float k = pointer_k;
    ink_move_to(p, (TIP_X + pts[0][0]) * k, (TIP_Y + pts[0][1]) * k);
    for (int i = 1; i < n; i++)
        ink_line_to(p, (TIP_X + pts[i][0]) * k, (TIP_Y + pts[i][1]) * k);
    ink_close(p);
}

/* Its sign while dragging (question 61): none, a "no" sign, or a + to
 * say it will copy: a small badge below the arrow's right. */
enum { SIGN_NONE, SIGN_NO, SIGN_COPY };
static int pointer_sign;

#define SIGN_X (TIP_X + 17.0f)            /* the badge's middle, in points */
#define SIGN_Y (TIP_Y + 21.0f)
#define SIGN_R 6.0f

static void draw_sign(ink_canvas *pc, ink_path *p, int sign)
{
    if (sign == SIGN_NONE)
        return;
    /* The badge keeps its size; with a Large pointer it moves out with
     * the arrow, as far as the picture allows. */
    float room = (float)GS_POINTER_SIZE / (screen.scale ? (float)screen.scale : 1.0f) - SIGN_R - 1.5f;
    float sx = SIGN_X * pointer_k, sy = SIGN_Y * pointer_k;
    sx = sx < room ? sx : room;
    sy = sy < room ? sy : room;
    ink_circle(pc, sx, sy, SIGN_R + 1, INK_HEX(0xFFFFFF));
    ink_circle(pc, sx, sy, SIGN_R, sign == SIGN_NO ? INK_HEX(0xd83a3a) : INK_HEX(0x2f9e4a));
    ink_path *line = ink_new_path();
    if (!line)
        return;
    if (sign == SIGN_NO) {               /* a bar across, as a no-entry sign */
        ink_move_to(line, sx - 3.5f, sy);
        ink_line_to(line, sx + 3.5f, sy);
    } else {                             /* a + */
        ink_move_to(line, sx - 3.5f, sy);
        ink_line_to(line, sx + 3.5f, sy);
        ink_move_to(line, sx, sy - 3.5f);
        ink_line_to(line, sx, sy + 3.5f);
    }
    ink_clear_path(p);
    ink_stroke(p, line, 1.6f, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(pc, p, INK_HEX(0xFFFFFF));
    ink_dispose_path(line);
}

/* Its shape: the arrow, or the I-beam over a place to type (a window's
 * text areas, windowserver.h). The I-beam is black with a white edge,
 * as the arrow is, held at the middle of its stem. Points in the
 * picture; the stem is one point wide, on whole points. */
enum { SHAPE_ARROW, SHAPE_IBEAM, SHAPE_HAND, SHAPE_WAIT,
       SHAPE_RESIZE };                    /* over a window's grip, or dragging it: a theme's resize-nwse */
static int pointer_shape;
static const float ibeam[][2] = {
    { 5, 3 }, { 12, 3 }, { 12, 4 }, { 9, 4 }, { 9, 20 }, { 12, 20 },
    { 12, 21 }, { 5, 21 }, { 5, 20 }, { 8, 20 }, { 8, 4 }, { 5, 4 },
};
static const float ibeam_edge[][2] = {
    { 4, 2 }, { 13, 2 }, { 13, 5 }, { 10, 5 }, { 10, 19 }, { 13, 19 },
    { 13, 22 }, { 4, 22 }, { 4, 19 }, { 7, 19 }, { 7, 5 }, { 4, 5 },
};
/* The pointing hand, over something to click (a path's parts in an info
 * bar): white with a black edge, as the Mac's, held at the fingertip.
 * Rounded pieces in points, run together: x, y, w, h, corner. */
static const float hand[][5] = {
    { 4, 1, 4, 12, 2 },                   /* the index finger, up, on the left */
    { 3, 10, 13, 9, 3.5f },               /* the palm */
    { 8, 8, 2.8f, 5, 1.4f },              /* three fingers curled, to its right */
    { 10.6f, 8.5f, 2.8f, 5, 1.4f },
    { 13.2f, 9, 2.8f, 5, 1.4f },
    { 0.5f, 11.5f, 4, 5, 2 },             /* the thumb, low on the left */
};
/* The lines between the curled fingers, so they read as fingers. */
static const float knuckle_lines[][2] = { { 10.6f, 9.0f }, { 13.2f, 9.5f } };
#define HAND_X 6.0f
#define HAND_Y 1.0f

static void hand_shape(ink_path *p, float grow)
{
    float k = pointer_k;
    for (usize i = 0; i < sizeof(hand) / sizeof(hand[0]); i++)
        ink_add_round_rect(p, (hand[i][0] - grow) * k, (hand[i][1] - grow) * k,
                           (hand[i][2] + 2 * grow) * k, (hand[i][3] + 2 * grow) * k,
                           (hand[i][4] + grow) * k);
}

#define IBEAM_X 8.5f                      /* where it's held, in points */
#define IBEAM_Y 12.0f

static void polygon(ink_path *p, const float (*pts)[2], int n)
{
    float k = pointer_k;
    ink_move_to(p, pts[0][0] * k, pts[0][1] * k);
    for (int i = 1; i < n; i++)
        ink_line_to(p, pts[i][0] * k, pts[i][1] * k);
    ink_close(p);
}

/* ---- The pointer theme (docs/theme-format-spec.md, "Pointers") ----
 * The person's, from System/Themes/Pointers (Soft unless they've picked
 * another), edged in their colour (Paul, 10 Dec 2026). NULL: the built-in
 * black arrow, I-beam and hand, above. Read with the settings
 * (read_pointer_theme). */
static ink_picture *pointer_theme;
static ink_picture *wait_pics[6];        /* the theme again, --wait each rainbow colour */
static char pointer_theme_read[160];     /* what it was read with: name, mode, colour */
#define WAIT_EVERY_MS  80                /* a frame of the wait watch */
#define WAIT_STEP_MS   250               /* its ring's next colour */
#define WAIT_LONG_MS   1000              /* the long hand's turn */
#define WAIT_SHORT_MS  12000             /* the short hand's */
#define THEMED_PAD 1.0f                  /* points round a themed pointer, for its edge */

/* Draw the theme's piece for this job (or its arrow) at the top left,
 * pointer_k times its size, but no bigger than the display's pointer
 * holds. *hx, *hy: its hot spot, in points on the picture. */
static bool themed_pointer(ink_canvas *pc, const char *name, float *hx, float *hy)
{
    int k = ink_find_piece(pointer_theme, name, NULL, pc->scale);
    if (k < 0)
        k = ink_find_piece(pointer_theme, "arrow", NULL, pc->scale);
    float w, h, x, y;
    if (k < 0 || !ink_piece_point(pointer_theme, k, false, &x, &y))
        return false;
    ink_piece_size(pointer_theme, k, &w, &h);
    float room = (float)GS_POINTER_SIZE / (float)(pc->scale > 0 ? pc->scale : 1);
    float big = w > h ? w : h, kk = pointer_k;
    if ((THEMED_PAD + big) * kk > room)
        kk = room / (THEMED_PAD + big);
    ink_draw_piece(pc, pointer_theme, k, THEMED_PAD * kk, THEMED_PAD * kk, w * kk, h * kk, 1.0f);
    *hx = (THEMED_PAD + x) * kk;
    *hy = (THEMED_PAD + y) * kk;
    return true;
}

/* The wait watch (theme-format-spec.md, "The wait pointer"): its ring
 * stepping through the rainbow, its hands turning, drawn at its size
 * (the canvas zoomed) so the hands turn about the watch's middle. */
static bool themed_wait(ink_canvas *pc, float *hx, float *hy)
{
    u64 now = gs_uptime();
    ink_picture *pic = wait_pics[(now / WAIT_STEP_MS) % 6];
    if (!pic)
        pic = pointer_theme;
    int k = ink_find_piece(pic, "wait", NULL, pc->scale);
    float w, h, x, y;
    if (k < 0 || !ink_piece_point(pic, k, false, &x, &y))
        return false;
    ink_piece_size(pic, k, &w, &h);
    float room = (float)GS_POINTER_SIZE / (float)(pc->scale > 0 ? pc->scale : 1);
    float big = w > h ? w : h, kk = pointer_k;
    if ((THEMED_PAD + big) * kk > room)
        kk = room / (THEMED_PAD + big);
    pc->zoom = kk;
    ink_draw_piece(pc, pic, k, THEMED_PAD, THEMED_PAD, w, h, 1.0f);
    static const char *const hands[2] = { "wait-hand-short", "wait-hand-long" };
    float turn[2] = { (float)(now % WAIT_SHORT_MS) * 360.0f / WAIT_SHORT_MS,
                      (float)(now % WAIT_LONG_MS) * 360.0f / WAIT_LONG_MS };
    for (int i = 0; i < 2; i++) {
        int hand = ink_find_piece(pic, hands[i], NULL, pc->scale);
        float px, py;
        if (hand >= 0 && ink_piece_point(pic, hand, true, &px, &py))
            ink_draw_piece_turned(pc, pic, hand, THEMED_PAD + px, THEMED_PAD + py, turn[i], 1.0f);
    }
    pc->zoom = 1;
    *hx = (THEMED_PAD + x) * kk;
    *hy = (THEMED_PAD + y) * kk;
    return true;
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
    bool beam = pointer_shape == SHAPE_IBEAM && pointer_sign == SIGN_NONE;
    bool pointing = pointer_shape == SHAPE_HAND && pointer_sign == SIGN_NONE;
    float hx = 0, hy = 0;
    bool waiting = pointer_shape == SHAPE_WAIT && pointer_sign == SIGN_NONE;
    bool sizing = pointer_shape == SHAPE_RESIZE && pointer_sign == SIGN_NONE;
    /* A drag's sign, when the theme draws it as a pointer of its own (the
       full set, 10 Dec 2026: copy and no); otherwise a badge on the arrow. */
    const char *signed_piece = pointer_sign == SIGN_COPY ? "copy" : pointer_sign == SIGN_NO ? "no" : NULL;
    if (signed_piece && (!pointer_theme || ink_find_piece(pointer_theme, signed_piece, NULL, pc.scale) < 0))
        signed_piece = NULL;
    const char *job = signed_piece ? signed_piece : pointing ? "hand" : beam ? "text" :
                      sizing ? "resize-nwse" : "arrow";
    bool themed = pointer_theme && (waiting ? themed_wait(&pc, &hx, &hy) :
                                    themed_pointer(&pc, job, &hx, &hy));
    if (themed) {
        if (!pointing && !beam && !waiting && !sizing && !signed_piece)
            draw_sign(&pc, p, pointer_sign);
    } else if (pointing) {
        hand_shape(p, 1.0f);
        ink_fill_path(&pc, p, INK_HEX(0x000000));
        ink_clear_path(p);
        hand_shape(p, 0.0f);
        ink_fill_path(&pc, p, INK_HEX(0xFFFFFF));
        for (usize i = 0; i < sizeof(knuckle_lines) / sizeof(knuckle_lines[0]); i++)
            ink_rect(&pc, (knuckle_lines[i][0] - 0.4f) * pointer_k, knuckle_lines[i][1] * pointer_k,
                     0.8f * pointer_k, 3.5f * pointer_k, INK_HEX(0x000000));
    } else if (beam) {
        polygon(p, ibeam_edge, 12);
        ink_fill_path(&pc, p, INK_HEX(0xFFFFFF));
        ink_clear_path(p);
        polygon(p, ibeam, 12);
        ink_fill_path(&pc, p, INK_HEX(0x000000));
    } else {
        outline(p, edge, 7);
        ink_fill_path(&pc, p, INK_HEX(0xFFFFFF));
        ink_clear_path(p);
        outline(p, arrow, 7);
        ink_fill_path(&pc, p, INK_HEX(0x000000));
        draw_sign(&pc, p, pointer_sign);
    }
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
    float k = pointer_k * (float)scale;
    int err = themed ? gs_screen_pointer(pointer_pixels, (u32)(hx * (float)scale), (u32)(hy * (float)scale))
            : pointing ? gs_screen_pointer(pointer_pixels, (u32)(HAND_X * k), (u32)(HAND_Y * k))
            : beam ? gs_screen_pointer(pointer_pixels, (u32)(IBEAM_X * k), (u32)(IBEAM_Y * k))
                   : gs_screen_pointer(pointer_pixels, (u32)(TIP_X * k), (u32)(TIP_Y * k));
    pointer_shown = !err;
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
    if (pointer_shown)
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

/* ---- Sending keys and clicks to the borrower ----
 * Gathered while handling one wake-up, then posted in as few letters as
 * fit. Pointer moves are merged: only the latest position goes. */
static struct ws_event outbox[64];
static int out_count;
static bool moved;

static bool sending(void)
{
    return lend == LEND_GIVEN;
}

static void queue(u8 kind, u16 code, const u32 *chars, int n)
{
    if (out_count == (int)(sizeof(outbox) / sizeof(outbox[0])))
        return;                       /* more than a wake-up's worth: the rest is dropped */
    struct ws_event *e = &outbox[out_count++];
    memset(e, 0, sizeof(*e));
    e->kind = kind;
    e->code = code;
    e->mods = mods;
    for (int i = 0; i < n && i < 2; i++)
        e->chars[e->count++] = chars[i];
    e->x = (i32)at_x;
    e->y = (i32)at_y;
}

static void send_events(void)
{
    if (moved && sending())
        queue(WS_MOVED, 0, NULL, 0);
    moved = false;
    for (int done = 0; done < out_count;) {
        struct windowserver_events letter;
        letter.kind = WINDOWSERVER_EVENTS;
        letter.count = 0;
        while (done < out_count && letter.count < WS_EVENTS_MAX)
            letter.events[letter.count++] = outbox[done++];
        u32 size = (u32)(2 * sizeof(u32) + letter.count * sizeof(struct ws_event));
        int err = gs_box_post(lend_box, &letter, size);
        if (err && err != GS_ERR_BOX_FULL)
            break;                    /* it's gone: the screen's bell will say so */
    }
    out_count = 0;
}


/* ==== The desktop: windows (Phase 4 stage 6, desktop-spec.md) ====
 *
 * In a desktop session (login posts WINDOWSERVER_DESKTOP) the window
 * server keeps the screen: the dark desktop, the slim menu bar with the
 * badge menu, and programs' windows stacked on it. It draws each
 * window's frame; the inside is the program's picture, copied from its
 * share (windowserver.h). Paul's choices: the window server draws the
 * frame; a new window goes where its program suggests, else where that
 * program's window was last, else cascaded; a click on a window at the
 * back brings it forward, acting at once only on the frame. */

#define BAR            INK_HEX(0x2a2a34)
#define PANEL          INK_HEX(0x2c2c38)
#define EDGE           INK_HEX(0x4a4a5c)
#define TEXT           INK_HEX(0xe6e6ee)
#define GREY_TEXT      INK_HEX(0x8a8a96)
#define WHITE          INK_HEX(0xffffff)
#define HIGHLIGHT      INK_HEX(0x009ddc)

/* Text Size (Paul, 8 Dec 2026): the person's choice, from their settings
 * (read_settings). The frame, its bars and the menus, and the words in
 * them, grow with it as the Toolbox's windows do: 1, 1.25 or 1.5. The
 * menu bar keeps its height (WS_DESKTOP_BAR_POINTS: the Toolbox and
 * Scout lay out round it); its words grow inside it. */
static float wz = 1.0f;
#define ZI(points) ((i32)((points) * wz + 0.5f))

#define FONT_PATH      "System/Fonts/Ada.64"
#define SMALL          (13.0f * wz)
#define BAR_H          WS_DESKTOP_BAR_POINTS
#define BADGE_X        20.0f
#define BADGE_UNIT     0.225f
#define CLOCK_RIGHT    (14.0f * wz)
#define MENU_X         6.0f              /* the badge menu's left edge */
#define MENU_MIN_W     (150.0f * wz)
#define ITEM_H         (24.0f * wz)
#define SEP_H          (9.0f * wz)       /* a separator's row */
#define MENU_PAD       (5.0f * wz)
#define MENU_TEXT_IN   (26.0f * wz)      /* an item's words, from the menu's left edge */
#define MENU_TICK_IN   (10.0f * wz)      /* its tick */
#define MORE_H         (14.0f * wz)      /* "more above" / "more below" rows of a tall menu */
#define TITLES_X       (42.0f * wz)      /* the first menu title on the bar */
#define TITLE_PAD      (9.0f * wz)       /* either side of a title */
#define SHORTCUT_UNIT  (0.12f * wz)      /* the badge drawn by a shortcut's letter */
/* The frame (docs/designs.html, Window), in points. */
#define TITLE_H        ZI(28)            /* the title bar */
#define BAR_TEXT_H     ZI(16)            /* the info bar, and the key bar */
#define CORNER         (8.0f * wz)       /* the window's rounded corners */
#define BOX            (14.0f * wz)      /* close, full-screen and tuck boxes */
#define BOX_IN         (12.0f * wz)      /* from the frame's side */
#define BOX_TOP        (8.0f * wz)       /* from the frame's top */
#define BOX_GAP        (6.0f * wz)       /* between the full-screen and tuck boxes */
#define PEEK_AT        4                 /* points from the top: the title bar slides down */
#define PEEK_PUSH_AT   12                /* catch a fast push before the host window edge */
#define PEEK_MS        250               /* after the pointer has rested there this long */
#define PEEK_GRACE     8                 /* points below the title bar that still count as on it */
#define PEEK_AWAY_MS   200               /* out in the grace, this long before it slides up */
#define PEEK_DOWN_MS   200               /* the slide down, eased out */
#define PEEK_UP_MS     140               /* the slide up, eased in */
#define PEEK_EVERY_MS  16                /* a frame of either slide */
#define TITLE_SIZE     (12.0f * wz)      /* a window's title */
#define BAR_WORDS_SIZE (11.0f * wz)      /* the info and key bars' words */
#define STRIPES_IN     (34.0f * wz)      /* pinstripes start this far in from each side */
#define TITLE_BAR      INK_HEX(0x383848)
#define TEXT_BAR       INK_HEX(0x32323f)
#define BAR_WORDS      INK_HEX(0xa8a8b8)
#define DIM_BOX        INK_HEX(0x6a6a80)
#define CASCADE        24                /* points between cascaded windows */
#define GRIP           ZI(16)            /* the resize grip's corner, points square */
#define MIN_INSIDE_W   ZI(120)           /* no narrower: the boxes and some title fit */
#define KEEP_SHOWING   40                /* points of a title bar kept on the screen */

#define BELL_GONE      3                 /* a program with windows has ended */

#define MAX_WINDOWS    32

struct window {
    bool used;
    int  task;
    /* Is its program answering? A WS_PING goes with a letter at most once
     * a second; its answer (WINDOWSERVER_PONG) clears ping_at. Unanswered
     * for BUSY_MS: the wait watch over it. */
    u64  ping_at, pong_at;
    gs_id uid;
    u32  number;                         /* the program's own number */
    char box[GS_BOX_NAME];
    char title[WS_TITLE_MAX];
    char program[24];
    char switcher_name[64];
    ink_picture *switcher_icon;
    ink_picture *switcher_card_icon;
    u32 switcher_file_kind;
    char switcher_file_path[GS_MESSAGE_MAX - 12];
    u8 app_id[16];
    char keep[64];                       /* its name in Windows.ini: the program's, or "program: key" */
    i32  x, y;                           /* the frame's top left, in dots */
    u32  w, h;                           /* the inside, in dots */
    int  shares[2];
    u32 *pics[2];
    u32  pw, ph;                         /* the pictures' size, in dots (w, h until resized) */
    int  shown;                          /* the picture on screen, -1 until the first SHOW */
    /* Resizing (windowserver.h, "Resizing"): a new pair waits here until
     * its first SHOW; the old pair stays on the screen till then. */
    int  next_shares[2];
    u32 *next_pics[2];
    u32  next_w, next_h;
    u32  pair;                           /* PICTURES letters had: WS_FREE's x */
    /* A picture shown over, handed back (WS_FREE) once the screen has
     * been drawn with the new one (send_frees), so a program drawing as
     * soon as a picture is free is paced by the screen: 1 + which, or 0. */
    u8   free_due;
    u32  free_pair;
    /* WS_FREEs its letterbox was too full for (bit k: picture k, of
     * free_pair): posted again until they go. A lost one left both
     * pictures busy for good, and the window never drew again. */
    u8   free_owed;
    struct ws_size_rules rules;          /* step_w 0: not resizable */
    /* The size from Windows.ini, in steps, until its rules come (-1: none). */
    i32  restore_w, restore_h;
    i32  restore_x, restore_y;           /* where it was left, in dots: it goes back there with
                                            its size, as its first size may not fit there */
    bool restore_full;                   /* it was left full-screen: back so with its first rules */
    /* Full-screen (windowserver.h, ws_full_screen): its place and size
     * before, to go back to. */
    bool full_screen;
    bool tucked;                         /* tucked away in the switcher, by its tuck box */
    bool tucking;                        /* its frame is travelling to the switcher */
    u64 tuck_at;
    i32 tuck_x, tuck_y, tuck_w, tuck_h;
    bool peek_copy;                      /* peek_frame's copy of the front window */
    i32  full_x, full_y;
    u32  full_w, full_h;
    bool modal;                          /* a dialog: its program's other windows wait */
    bool alert;                          /* no title bar */
    bool desktop_layer;
    int  hosted;                         /* shown inside another's window (ws_host): its index + 1, or 0 */
    char info[WS_TEXT_MAX];              /* the info bar's words, "" for none */
    char keys[WS_TEXT_MAX];              /* the key bar's */
    i32  parent;                         /* a dialog's: the program's number for its window, or -1 */
    struct bar *bar;                     /* its menus, or NULL (windowserver.h, "Menus") */
    u32  text_count;                     /* where the pointer is an I-beam (ws_text_areas) */
    struct ws_text_area text_areas[WS_TEXT_AREAS_MAX];
    u32  strip_count;                    /* where its scroll pills are (Scroll strips) */
    struct ws_text_area strips[WS_TEXT_AREAS_MAX];
};

static bool desktop;                     /* a desktop session is on */
static struct ws_desktop person;
static ink_font *font;
static struct window windows[MAX_WINDOWS];
static int order[MAX_WINDOWS], order_count;   /* shown windows, back to front */
static int front = -1;                   /* the window keys go to */
static bool switcher_visible;
static int switcher_hover = -1, switcher_expanded = -1;
static bool switcher_target, switcher_animating;
static float switcher_from, switcher_progress;
static u64 switcher_anim_at;
static u64 switcher_hold_until;
static int desktop_layer = -1;           /* outside the ordinary window stack */
static i32 cascade_x, cascade_y;         /* points */

static int scale(void) { return (int)screen.scale; }
static i32 pts(i32 points) { return points * scale(); }

/* ---- Damage: what to draw again ---- */

static i32 dmg_x0, dmg_y0, dmg_x1, dmg_y1;
static bool dmg;

static void damage(i32 x, i32 y, i32 w, i32 h)
{
    if (w <= 0 || h <= 0)
        return;
    if (!dmg) {
        dmg_x0 = x; dmg_y0 = y; dmg_x1 = x + w; dmg_y1 = y + h;
        dmg = true;
        return;
    }
    if (x < dmg_x0) dmg_x0 = x;
    if (y < dmg_y0) dmg_y0 = y;
    if (x + w > dmg_x1) dmg_x1 = x + w;
    if (y + h > dmg_y1) dmg_y1 = y + h;
}

static i32 info_h(const struct window *w) { return w->info[0] && !w->full_screen && !w->hosted ? pts(BAR_TEXT_H) : 0; }
static i32 keys_h(const struct window *w) { return w->keys[0] && !w->full_screen && !w->hosted ? pts(BAR_TEXT_H) : 0; }
static i32 frame_w(const struct window *w) { return (i32)w->w; }
static i32 title_h(const struct window *w) { return w->alert || w->desktop_layer || w->full_screen || w->hosted ? 0 : pts(TITLE_H); }
static i32 frame_h(const struct window *w) { return title_h(w) + info_h(w) + (i32)w->h + keys_h(w); }
static i32 inside_x(const struct window *w) { return w->x; }
static i32 inside_y(const struct window *w) { return w->y + title_h(w) + info_h(w); }
static bool resizable(const struct window *w) { return w->rules.step_w && w->rules.step_h; }

/* The glow under each window (Paul's choice, 7 Dec 2026): like LEDs
 * under something, in the person's own colour, just enough to tell
 * windows apart, and no more (Paul, 7 Dec 2026: "really really subtle").
 * It spreads GLOW points round the frame, dropped GLOW_DROP
 * points so more of it shows below. */
#define GLOW        6
#define GLOW_DROP   2
#define GLOW_LAYERS 4
/* Points of the inside kept with the frame's top and bottom pieces on the
 * GPU: past the rounded corners (CORNER) and the grip (14). */
#define CHROME_PAD  16

/* A window's frame and its glow, in dots. */
static void window_area(const struct window *w, i32 *x, i32 *y, i32 *fw, i32 *fh)
{
    i32 g = w->full_screen ? 0 : pts(GLOW);
    *x = w->x - g;
    *y = w->y - g + (g ? pts(GLOW_DROP) : 0);
    *fw = frame_w(w) + 2 * g;
    *fh = frame_h(w) + 2 * g;
}

static void damage_window(const struct window *w)
{
    i32 x, y, fw, fh;
    window_area(w, &x, &y, &fw, &fh);
    damage(x, y, fw, fh);
    damage(w->x, w->y, frame_w(w), frame_h(w));
}

/* ---- Hosting (windowserver.h, ws_host): a window inside another's ---- */

#define HOSTINGS 8
static struct hosting {
    bool used;
    int  host;                           /* the host window's index */
    int  task;                           /* the guest program */
    i32  x, y, w, h;                     /* the pane, in points from the host's inside */
    bool design;                         /* the guest is told it's in Design */
    bool hidden;                         /* kept, but not shown (ws_host design 2) */
} hostings[HOSTINGS];

static void set_size(struct window *w, u32 nw, u32 nh);
static void keep_on_screen(const struct window *w, i32 *x, i32 *y, bool whole_window);
static int find_window(int task, u32 number);
static int tell(struct window *w, u8 kind, u16 code, i32 x, i32 y, const u32 *chars, int n);

static struct hosting *hosting_for(int host, int task)
{
    for (int k = 0; k < HOSTINGS; k++)
        if (hostings[k].used && hostings[k].host == host && hostings[k].task == task)
            return &hostings[k];
    return NULL;
}

static int guest_of(int host)
{
    for (int i = 0; i < MAX_WINDOWS; i++)
        if (windows[i].used && windows[i].hosted == host + 1)
            return i;
    return -1;
}

/* Its frame looks like the front window's while its guest has the keys. */
static bool looks_front(int i)
{
    return i == front || (front >= 0 && windows[front].hosted == i + 1);
}

/* Window `top` to the top of the stack, then every guest just above its
 * host, so a host and its guest always move as one. */
static void guests_above_hosts(int top)
{
    int was[MAX_WINDOWS], n = order_count, k = 0;
    memcpy(was, order, sizeof(was));
    if (top >= 0) {
        int at = -1;
        for (int j = 0; j < n; j++)
            if (was[j] == top)
                at = j;
        if (at >= 0) {
            for (int j = at; j < n - 1; j++)
                was[j] = was[j + 1];
            was[n - 1] = top;
        }
    }
    for (int j = 0; j < n; j++) {
        int i = was[j];
        int h = windows[i].hosted - 1;
        bool host_shown = false;
        for (int q = 0; q < n && h >= 0; q++)
            host_shown |= was[q] == h;
        if (h >= 0 && host_shown)
            continue;                    /* placed with its host */
        order[k++] = i;
        int g = guest_of(i);
        for (int q = 0; q < n && g >= 0; q++)
            if (was[q] == g)
                order[k++] = g;
    }
    order_count = k;
}

/* Guests follow their hosts: where the pane is now. */
static void sync_guests(void)
{
    for (int i = 0; i < MAX_WINDOWS; i++) {
        struct window *w = &windows[i];
        if (!w->used || !w->hosted)
            continue;
        const struct window *h = &windows[w->hosted - 1];
        const struct hosting *p = hosting_for(w->hosted - 1, w->task);
        if (!p)
            continue;
        i32 x = inside_x(h) + pts(p->x), y = inside_y(h) + pts(p->y);
        bool tucked = h->tucked || p->hidden;
        if (x != w->x || y != w->y || w->tucked != tucked) {
            damage_window(w);
            w->x = x;
            w->y = y;
            w->tucked = tucked;
            damage_window(w);
        }
    }
}

static void host_window(int g, struct hosting *p)
{
    struct window *w = &windows[g];
    damage_window(w);
    w->hosted = p->host + 1;
    w->full_screen = false;
    w->tucked = windows[p->host].tucked || p->hidden;
    w->x = inside_x(&windows[p->host]) + pts(p->x);
    w->y = inside_y(&windows[p->host]) + pts(p->y);
    set_size(w, (u32)pts(p->w), (u32)pts(p->h));
    damage_window(w);
    guests_above_hosts(-1);
    tell(w, WS_HOSTED, p->design ? 2 : 1, 0, 0, NULL, 0);
}

/* It gets its frame back, kept on the screen. */
static void unhost(int g)
{
    struct window *w = &windows[g];
    damage_window(w);
    w->hosted = 0;
    tell(w, WS_HOSTED, 0, 0, 0, NULL, 0);
    w->y -= title_h(w) + info_h(w);
    keep_on_screen(w, &w->x, &w->y, true);
    damage_window(w);
}

/* Window `i` is going: a host lets its guest go, and its rectangles. */
static void hosting_gone(int i)
{
    int g = guest_of(i);
    if (g >= 0)
        unhost(g);
    for (int k = 0; k < HOSTINGS; k++)
        if (hostings[k].used && hostings[k].host == i)
            hostings[k].used = false;
}

/* A guest's first ordinary window, the first time it's shown. */
static void host_if_asked(int i)
{
    struct window *w = &windows[i];
    if (w->modal || w->alert || w->desktop_layer || w->hosted)
        return;
    for (int k = 0; k < HOSTINGS; k++)
        if (hostings[k].used && hostings[k].task == w->task && guest_of(hostings[k].host) < 0) {
            host_window(i, &hostings[k]);
            return;
        }
}

/* WINDOWSERVER_HOST: only the program that started the guest may. */
static void host_message(int from_task, const struct ws_host *m)
{
    int host = find_window(from_task, m->window);
    if (host < 0 || windows[host].hosted || windows[host].desktop_layer)
        return;
    static struct gs_task_info list[64];
    int n = gs_tasks(list, 64);
    bool starter = false;
    for (int k = 0; k < n; k++)
        if (list[k].id == m->guest_task && list[k].starter == from_task && from_task > 0)
            starter = true;
    if (!starter)
        return;
    struct hosting *p = hosting_for(host, m->guest_task);
    int g = guest_of(host);
    if (m->design & 2) {                 /* hidden, kept where it was */
        if (p && !p->hidden) {
            p->hidden = true;
            if (g >= 0 && windows[g].task == m->guest_task) {
                damage_window(&windows[g]);
                windows[g].tucked = true;
            }
        }
        return;
    }
    if (m->w <= 0 || m->h <= 0) {        /* let it go */
        if (p)
            p->used = false;
        if (g >= 0 && windows[g].task == m->guest_task)
            unhost(g);
        return;
    }
    if (!p) {
        for (int k = 0; k < HOSTINGS && !p; k++)
            if (!hostings[k].used)
                p = &hostings[k];
        if (!p)
            return;
    }
    *p = (struct hosting){ true, host, m->guest_task, m->x, m->y, m->w, m->h, m->design != 0, false };
    if (g >= 0 && windows[g].task == m->guest_task) {
        host_window(g, p);                /* moved or resized pane */
        return;
    }
    for (int i = 0; i < MAX_WINDOWS && g < 0; i++)
        if (windows[i].used && windows[i].task == m->guest_task && windows[i].shown >= 0) {
            host_if_asked(i);
            g = guest_of(host);
        }
}

/* ---- Drawing ---- */

static float whole(float v) { return floorf(v + 0.5f); }

static float middle(float y, float size)
{
    float ascent = size * 0.75f, descent = size * 0.25f;
    if (font)
        ink_font_metrics(font, size, &ascent, &descent, NULL);
    return whole(y + (ascent - descent) / 2);
}

/* Frame Times (temporary, for measuring speed; desktop-spec, "Speed"):
 * the bar shows how many times a second the screen was drawn again, and
 * on average how long drawing it here took and how long showing it took
 * (copying it to the display), with the slowest, over the last second.
 * Turned on in System Settings, Desktop (GS_SET_FRAME_TIMES). */
static bool timing;
static u64 t_since, t_draw, t_show, t_worst, t_last;
static u32 t_frames;
static char timing_text[96];

/* Drawing with the GPU (docs/gpu-spec.md, step 3; windowserver/gpu.c):
 * on when there's a GPU, unless switched off in System Settings, Graphics
 * (GS_SET_DRAW_WITH_GPU; Paul, 7 Dec 2026), so Frame Times can compare
 * the two. gpu_on also goes off by itself if the GPU's drawing fails;
 * gpu_wanted is the setting, so only a change to it turns it back on. */
static bool gpu_on = true;
static bool gpu_wanted = true;
static int gpu_there = -1;               /* -1: not asked yet */
static bool gpu_showing;                 /* the screen shows the GPU's picture */
static u32 backdrop_version;             /* counts the desktop pictures drawn */

static bool gpu_available(void)
{
    if (gpu_there < 0) {
        struct gs_gpu_info g;
        gpu_there = gs_gpu_info(&g) == GS_OK && g.kind == GS_GPU_VIRGL;
    }
    return gpu_there == 1;
}

/* ---- Menus: the bar and the open menu (windowserver.h, "Menus") ----
 *
 * The bar shows the badge, then the front window's menus, with no
 * program name (Paul's choice A, question 32). Menu 0 is the badge's
 * own; a program's menus are 1 on. While the front window is a dialog or
 * alert, the bar shows the menus of the window it belongs to, greyed out
 * (question 34). Every menu opens by a click (and stays open) or by
 * pressing, dragging and letting go; from the keyboard, with the system
 * key and Space (Ctrl-Alt-Space too), or Ctrl-Space in a Toolbox program
 * (question 19). Shortcuts are shown as a tiny badge and the letter
 * (question 35). */

struct bar {                             /* a window's menus, copied from the program's share */
    u32  number;                         /* the description's number */
    u8  *data;                           /* the copy, checked */
    int  nmenus, nitems;
    struct ws_menu_entry *menus;         /* in `data` */
    struct ws_menu_entry_item *items;
};

struct item {                            /* an item as shown */
    const char *text;
    int  shortcut;
    int  flags;                          /* WS_ITEM_... */
};

/* The badge menu (Paul, 8 Dec 2026): About, About <App Name> while an
 * app is in front (9 Dec 2026, names-spec "About the app"), a line, the
 * switch to the other mode, a line, then Log Out, Restart and Shut Down.
 * "-" is a line; NULL isn't shown. */
enum { BADGE_ABOUT, BADGE_ABOUT_APP, BADGE_SWITCH = 3, BADGE_LOG_OUT = 5, BADGE_RESTART,
       BADGE_SHUT_DOWN, BADGE_ITEMS };
static const char *badge_name(int i);

static int open_menu = -1;               /* -1 none, 0 the badge's, 1 on the bar's, CONTEXT_MENU */
static int open_item = -1;               /* the highlighted item, or -1 */
static int open_top;                     /* the first item shown, if it scrolls */
static int open_owner = -1;              /* the window whose menu is open */

/* The right-click menu (windowserver.h, "A right-click menu"): open_menu
 * CONTEXT_MENU, open_owner the window it belongs to. */
#define CONTEXT_MENU 1000
static char context_names[WS_CONTEXT_NAMES_MAX];
static const char *context_text[WS_CONTEXT_ITEMS_MAX];
static int context_flags[WS_CONTEXT_ITEMS_MAX], context_n;
static u32 context_number;
static float context_x, context_y;       /* where it opens (points) */
static i32 right_x, right_y;             /* the last secondary click (dots) */
static int right_window = -1;            /* ...the window told of it: only it may answer */

/* Where the open menu was last drawn (points), for clicks. */
static bool drawn;
static float drawn_x, drawn_y, drawn_w, drawn_h;
static int drawn_n;
static float drawn_ys[WS_MENU_ITEMS_MAX];    /* each item's top, -1 if not shown */

static int find_window(int task, u32 number);

/* The window whose menus the bar shows, or -1; `greyed` while it has a
 * dialog or alert up. */
static int bar_window(bool *greyed)
{
    *greyed = false;
    int i = front;
    for (int depth = 0; i >= 0 && windows[i].modal && depth < 8; depth++) {
        *greyed = true;
        i = windows[i].parent >= 0 ? find_window(windows[i].task, (u32)windows[i].parent) : -1;
    }
    if (i < 0 && *greyed) {              /* the window it belonged to has gone: the program's newest */
        for (int k = order_count - 1; k >= 0 && i < 0; k--)
            if (windows[order[k]].task == windows[front].task && windows[order[k]].bar)
                i = order[k];
    }
    return i >= 0 && windows[i].bar ? i : -1;
}

static int menu_count(void)              /* menus on the bar, besides the badge's */
{
    bool greyed;
    int w = bar_window(&greyed);
    return w >= 0 ? windows[w].bar->nmenus : 0;
}

static const char *bar_text(const struct bar *b, u32 at)
{
    return (const char *)b->data + at;
}

/* Menu m's items, as shown. */
static int get_items(int m, struct item *out)
{
    if (m == CONTEXT_MENU) {
        for (int i = 0; i < context_n; i++)
            out[i] = (struct item){ context_text[i], 0, context_flags[i] };
        return context_n;
    }
    if (m == 0) {
        int n = 0;
        for (int i = 0; i < BADGE_ITEMS; i++) {
            const char *name = badge_name(i);
            if (name)
                out[n++] = (struct item){ name[0] == '-' ? "" : name, 0,
                                          name[0] == '-' ? WS_ITEM_SEPARATOR : 0 };
        }
        return n;
    }
    bool greyed;
    int w = bar_window(&greyed);
    if (w < 0 || m < 1 || m > windows[w].bar->nmenus)
        return 0;
    const struct bar *b = windows[w].bar;
    const struct ws_menu_entry *e = &b->menus[m - 1];
    for (u32 k = 0; k < e->count; k++) {
        const struct ws_menu_entry_item *it = &b->items[e->first + k];
        out[k] = (struct item){ bar_text(b, it->text), it->shortcut,
                                it->flags | (greyed ? WS_ITEM_DISABLED : 0) };
    }
    return (int)e->count;
}

static bool selectable(const struct item *it)
{
    return !(it->flags & (WS_ITEM_DISABLED | WS_ITEM_SEPARATOR));
}

static float item_h(const struct item *it)
{
    return it->flags & WS_ITEM_SEPARATOR ? SEP_H : ITEM_H;
}

/* Menu m's title on the bar (points): its highlight's left and width.
 * False if it isn't there (or doesn't fit beside the name and clock). */
static bool title_at(int m, float *x, float *w)
{
    if (m == 0) {
        *x = BADGE_X - 13;
        *w = 26;
        return true;
    }
    bool greyed;
    int i = bar_window(&greyed);
    if (i < 0 || !font)
        return false;
    const struct bar *b = windows[i].bar;
    float at = TITLES_X - TITLE_PAD;
    float limit = (float)screen.width / scale() - 300;   /* room for the name and the clock */
    for (int k = 0; k < b->nmenus && k < m; k++) {
        float tw = whole(ink_text_width(font, SMALL, bar_text(b, b->menus[k].title))) + 2 * TITLE_PAD;
        if (at + tw > limit)
            return false;
        if (k == m - 1) {
            *x = at;
            *w = tw;
            return true;
        }
        at += tw;
    }
    return false;
}

/* The next selectable item of menu m from `from`, going `by`, wrapping
 * round; -1 if none. */
static int step_item(int m, int from, int by)
{
    static struct item items[WS_MENU_ITEMS_MAX];
    int n = get_items(m, items);
    for (int k = 1; k <= n; k++) {
        int i = ((from + by * k) % n + n) % n;
        if (selectable(&items[i]))
            return i;
    }
    return -1;
}

/* Lays out the open menu: its place and size (points), and each item's
 * top (ys, -1 for those scrolled out of sight). A menu taller than the
 * screen scrolls, keeping the highlighted item in sight, with a row for
 * "more above" and "more below". */
static void lay_out(const struct item *items, int n, float *x, float *y, float *w, float *h,
                    float *ys, bool *more_up, bool *more_down)
{
    float text = 0;
    bool keys = false;
    for (int i = 0; i < n; i++) {
        if (items[i].flags & WS_ITEM_SEPARATOR)
            continue;
        float tw = font ? ink_text_width(font, SMALL, items[i].text) : 0;
        if (tw > text)
            text = tw;
        keys |= items[i].shortcut != 0;
    }
    float width = whole(MENU_TEXT_IN + text + (keys ? 48 : 18));
    if (width < MENU_MIN_W)
        width = MENU_MIN_W;
    float sw = (float)screen.width / scale(), sh = (float)screen.height / scale();
    if (open_menu == CONTEXT_MENU) {
        /* At the click, to its right and below; flipped if it won't fit. */
        float full = 2 * MENU_PAD;
        for (int i = 0; i < n; i++)
            full += item_h(&items[i]);
        float cx = context_x + 1, cy = context_y + 1;
        if (cx + width > sw - 4)
            cx = context_x - width - 1;
        if (cy + full > sh - 4)
            cy = context_y - full - 1;
        if (cx < 4)
            cx = 4;
        if (cy < BAR_H + 2)
            cy = BAR_H + 2;
        *x = whole(cx);
        *y = whole(cy);
        *w = width;
        *h = full;
        *more_up = *more_down = false;
        open_top = 0;
        float at = *y + MENU_PAD;
        for (int i = 0; i < n; i++) {
            ys[i] = at;
            at += item_h(&items[i]);
        }
        return;
    }
    float tx = MENU_X, tw;
    if (open_menu > 0 && !title_at(open_menu, &tx, &tw))
        tx = TITLES_X;
    if (tx + width > sw - 4)
        tx = sw - 4 - width;
    if (tx < 4)
        tx = 4;
    *x = tx;
    *w = width;
    *y = BAR_H + 2;

    float full = 2 * MENU_PAD, room = sh - *y - 6;
    for (int i = 0; i < n; i++)
        full += item_h(&items[i]);
    *more_up = *more_down = false;
    if (full <= room) {
        open_top = 0;
        float at = *y + MENU_PAD;
        for (int i = 0; i < n; i++) {
            ys[i] = at;
            at += item_h(&items[i]);
        }
        *h = full;
        return;
    }
    /* Too tall: it scrolls. */
    *h = room;
    if (open_top > n - 1)
        open_top = n - 1;
    if (open_top < 0)
        open_top = 0;
    if (open_item >= 0 && open_item < open_top)
        open_top = open_item;
    float first = *y + MENU_PAD + MORE_H, end = *y + room - MENU_PAD - MORE_H;
    for (;;) {
        int last = open_top - 1;
        float at = first;
        for (int i = 0; i < n; i++) {
            ys[i] = -1;
            if (i >= open_top && last == i - 1 && at + item_h(&items[i]) <= end) {
                ys[i] = at;
                at += item_h(&items[i]);
                last = i;
            }
        }
        if (open_item > last && open_top < open_item) {
            open_top++;                  /* bring the highlighted item into sight */
            continue;
        }
        *more_up = open_top > 0;
        *more_down = last < n - 1;
        return;
    }
}

static void draw_bar(ink_canvas *c, float ox, float oy, float sw)
{
    ink_rect(c, -ox, -oy, sw, BAR_H, BAR);
    if (open_menu == 0)
        ink_round_rect(c, BADGE_X - 13 - ox, 2 - oy, 26, BAR_H - 4, 5, HIGHLIGHT & 0x59ffffff);
    ink_badge(c, BADGE_X - ox, BAR_H / 2.0f - oy, BADGE_UNIT);
    if (!font)
        return;
    /* The front window's menus. */
    bool greyed;
    int bw = bar_window(&greyed);
    for (int m = 1; bw >= 0 && m <= windows[bw].bar->nmenus; m++) {
        float tx, tw;
        if (!title_at(m, &tx, &tw))
            break;
        const struct bar *b = windows[bw].bar;
        if (open_menu == m)
            ink_round_rect(c, tx - ox, 2 - oy, tw, BAR_H - 4, 5, HIGHLIGHT & 0x59ffffff);
        ink_text(c, font, SMALL, tx + TITLE_PAD - ox, middle(BAR_H / 2.0f, SMALL) - oy,
                 bar_text(b, b->menus[m - 1].title), greyed ? GREY_TEXT : open_menu == m ? WHITE : TEXT);
    }
    static const char *days[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    static const char *months[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    struct gs_local_time l;                 /* the computer's time zone */
    gs_local_time(gs_time(), &l);
    char text[48];
    snprintf(text, sizeof(text), "%s %d %s  %02d:%02d", days[l.weekday], l.when.day,
             months[l.when.month - 1], l.when.hour, l.when.minute);
    float tw = ink_text_width(font, SMALL, text);
    ink_text(c, font, SMALL, whole(sw - CLOCK_RIGHT - tw) - ox, middle(BAR_H / 2.0f, SMALL) - oy, text, TEXT);
    /* The person's name, left of the clock. */
    char name[40];
    strlcpy(name, person.name, sizeof(name));
    if (name[0] >= 'a' && name[0] <= 'z')
        name[0] = (char)(name[0] - 'a' + 'A');
    float nw = ink_text_width(font, SMALL, name);
    ink_text(c, font, SMALL, whole(sw - CLOCK_RIGHT - tw - 20 - nw) - ox, middle(BAR_H / 2.0f, SMALL) - oy,
             name, GREY_TEXT);
    if (timing && timing_text[0]) {
        float fw = ink_text_width(font, SMALL, timing_text);
        ink_text(c, font, SMALL, whole(sw - CLOCK_RIGHT - tw - 40 - nw - fw) - ox,
                 middle(BAR_H / 2.0f, SMALL) - oy, timing_text, HIGHLIGHT);
    }
}

/* A small triangle pointing up or down: "more" in a tall menu. */
static void more_mark(ink_canvas *c, float cx, float cy, bool down)
{
    ink_path *p = ink_new_path();
    if (!p)
        return;
    float d = down ? 1 : -1;
    ink_move_to(p, cx - 4, cy - 2 * d);
    ink_line_to(p, cx + 4, cy - 2 * d);
    ink_line_to(p, cx, cy + 3 * d);
    ink_close(p);
    ink_fill_path(c, p, GREY_TEXT);
    ink_dispose_path(p);
}

/* The open menu, as in the designs (System menu): a dark rounded panel
 * with a thin edge, the highlight a blue rounded bar, separators grey
 * lines; ticks on the left, shortcuts on the right as the tiny badge
 * and the letter; greyed items in grey. */
static void draw_open(ink_canvas *c, float ox, float oy)
{
    drawn = false;
    if (open_menu < 0)
        return;
    static struct item items[WS_MENU_ITEMS_MAX];
    int n = get_items(open_menu, items);
    float x, y, w, h;
    bool up, down;
    lay_out(items, n, &x, &y, &w, &h, drawn_ys, &up, &down);
    drawn = true;
    drawn_x = x; drawn_y = y; drawn_w = w; drawn_h = h; drawn_n = n;

    ink_round_rect(c, x - ox, y - oy, w, h, 8, EDGE);
    ink_round_rect(c, x + 1 - ox, y + 1 - oy, w - 2, h - 2, 7, PANEL);
    for (int i = 0; i < n; i++) {
        float iy = drawn_ys[i];
        if (iy < 0)
            continue;
        const struct item *it = &items[i];
        if (it->flags & WS_ITEM_SEPARATOR) {
            ink_rect(c, x + 8 - ox, iy + SEP_H / 2 - 0.4f - oy, w - 16, 0.8f, EDGE);
            continue;
        }
        bool lit = i == open_item && selectable(it);
        if (lit)
            ink_round_rect(c, x + 5 - ox, iy - oy, w - 10, ITEM_H, 4, HIGHLIGHT);
        if (!font)
            continue;
        ink_colour col = it->flags & WS_ITEM_DISABLED ? GREY_TEXT : lit ? WHITE : TEXT;
        float base = middle(iy + ITEM_H / 2, SMALL) - oy;
        if (it->flags & WS_ITEM_TICKED)
            ink_text(c, font, SMALL, x + MENU_TICK_IN - ox, base, "\xe2\x9c\x93", col);
        ink_text(c, font, SMALL, x + MENU_TEXT_IN - ox, base, it->text, col);
        if (it->shortcut) {
            char letter[2] = { (char)it->shortcut, 0 };
            float lw = ink_text_width(font, SMALL, letter);
            float lx = whole(x + w - 14 - lw);
            ink_text(c, font, SMALL, lx - ox, base, letter, col);
            float bx = lx - 4 - 36 * SHORTCUT_UNIT, by = iy + ITEM_H / 2;
            ink_badge(c, bx - ox, by - oy, SHORTCUT_UNIT);
            if (it->flags & WS_ITEM_DISABLED)     /* faded, like the words */
                ink_rect(c, bx - 6 - ox, by - 6 - oy, 12, 12, PANEL & 0x9effffff);
        }
    }
    if (up)
        more_mark(c, x + w / 2 - ox, y + MENU_PAD + MORE_H / 2 - oy, false);
    if (down)
        more_mark(c, x + w / 2 - ox, y + h - MENU_PAD - MORE_H / 2 - oy, true);
}

/* The bar and the open menu, before and after a change. */
static void damage_open(void)
{
    damage(0, 0, (i32)screen.width, pts(BAR_H));
    if (drawn)
        damage(pts((i32)drawn_x) - scale(), pts((i32)drawn_y) - scale(), pts((i32)drawn_w) + 3 * scale(),
               pts((i32)drawn_h) + 3 * scale());
    if (open_menu >= 0) {
        static struct item items[WS_MENU_ITEMS_MAX];
        static float ys[WS_MENU_ITEMS_MAX];
        int n = get_items(open_menu, items);
        float x, y, w, h;
        bool up, down;
        lay_out(items, n, &x, &y, &w, &h, ys, &up, &down);
        damage(pts((i32)x) - scale(), pts((i32)y) - scale(), pts((i32)w) + 3 * scale(), pts((i32)h) + 3 * scale());
    }
}

/* A ring: the round rectangle less one `width` inside it. */
static void ring(ink_canvas *c, float x, float y, float w, float h, float r, float width,
                 ink_colour colour)
{
    ink_path *outer = ink_new_path(), *inner = ink_new_path();
    if (outer && inner) {
        ink_add_round_rect(outer, x, y, w, h, r);
        ink_add_round_rect(inner, x + width, y + width, w - 2 * width, h - 2 * width,
                           r > width ? r - width : 0);
        ink_fill_cut(c, outer, inner, colour);
    }
    ink_dispose_path(outer);
    ink_dispose_path(inner);
}

/* A rectangle with its top (or bottom) corners rounded: plain rectangles
 * (quick) with a small rounded piece at each corner. */
static void top_round_rect(ink_canvas *c, float x, float y, float w, float h, float r, ink_colour col)
{
    ink_rect(c, x + r, y, w - 2 * r, r, col);
    ink_rect(c, x, y + r, w, h - r, col);
    ink_round_rect(c, x, y, 2 * r, 2 * r, r, col);
    ink_round_rect(c, x + w - 2 * r, y, 2 * r, 2 * r, r, col);
}

static void bottom_round_rect(ink_canvas *c, float x, float y, float w, float h, float r, ink_colour col)
{
    ink_rect(c, x, y, w, h - r, col);
    ink_rect(c, x + r, y + h - r, w - 2 * r, r, col);
    ink_round_rect(c, x, y + h - 2 * r, 2 * r, 2 * r, r, col);
    ink_round_rect(c, x + w - 2 * r, y + h - 2 * r, 2 * r, 2 * r, r, col);
}

/* `a` laid over `b`, a quarter strong: the boxes' pale fill. */
static ink_colour tint(ink_colour a, ink_colour b)
{
    u32 r = (((a >> 16) & 0xff) + 3 * ((b >> 16) & 0xff)) / 4;
    u32 g = (((a >> 8) & 0xff) + 3 * ((b >> 8) & 0xff)) / 4;
    u32 bl = ((a & 0xff) + 3 * (b & 0xff)) / 4;
    return INK_RGB(r, g, bl);
}

/* Words cut to fit `room` points: whole letters off the end, then "…". */
static void fit_words(char *text, float size, float room)
{
    if (ink_text_width(font, size, text) <= room)
        return;
    const char *dots = "\xe2\x80\xa6";
    float dw = ink_text_width(font, size, dots);
    usize n = strlen(text);
    while (n > 0) {
        do
            n--;
        while (n > 0 && ((u8)text[n] & 0xc0) == 0x80);   /* back over a whole letter */
        text[n] = '\0';
        if (ink_text_width(font, size, text) + dw <= room)
            break;
    }
    while (n > 0 && text[n - 1] == ' ')
        text[--n] = '\0';
    strlcat(text, dots, WS_TEXT_MAX);
}

/* An info bar or key bar's words: a tab puts the rest on the right.
 * `right` points are kept clear at the right-hand end (for the grip).
 * Words that don't fit are cut short, so nothing goes past the window's
 * edge however narrow it's made: the right-hand part goes first. */
/* A bar's words, a "^" in them drawn as the tiny badge, as menus show
 * shortcuts: on the desktop a program's "^S Save" is the system key and S
 * (Ctrl is the terminal's: desktop-spec, "Stage 8", question 105 and
 * Paul's note after question 113). Returns how wide it was. */
#define KEY_BADGE_UNIT (0.1f * wz)
static float badged_words(ink_canvas *c, const char *text, float x, float base, float mid)
{
    float at = x;
    char piece[WS_TEXT_MAX];
    while (*text) {
        usize n = 0;
        while (text[n] && text[n] != '^' && n + 1 < sizeof(piece))
            n++;
        memcpy(piece, text, n);
        piece[n] = '\0';
        if (n) {
            if (c)
                ink_text(c, font, BAR_WORDS_SIZE, whole(at), base, piece, BAR_WORDS);
            at += ink_text_width(font, BAR_WORDS_SIZE, piece);
        }
        text += n;
        if (*text == '^') {
            if (c)
                ink_badge(c, at + 36 * KEY_BADGE_UNIT, mid, KEY_BADGE_UNIT);
            at += 72 * KEY_BADGE_UNIT + 2 * wz;
            text++;
        }
    }
    return at - x;
}

/* An info bar's parts (split by WS_INFO_PART) as they're shown: joined
 * by a small arrow, as a path. */
#define INFO_JOIN " \xe2\x96\xb8 "
static void info_parts_joined(const char *text, char *out, usize size)
{
    usize n = 0;
    for (; *text && n + 1 < size; text++) {
        if (*text == WS_INFO_PART[0]) {
            for (const char *j = INFO_JOIN; *j && n + 1 < size; j++)
                out[n++] = *j;
        } else {
            out[n++] = *text;
        }
    }
    out[n] = '\0';
}

/* Which part of a window's info bar is at x (dots on the screen), or -1:
 * as bar_words lays the words out. Only bars with parts have any. */
/* Where part `want` of an info bar's path lies, in points from the bar's
 * left; or, with want -1, which part is at `px`. */
static int info_part_span(const struct window *w, float px, int want, float *x0, float *x1)
{
    if (!font || !strchr(w->info, WS_INFO_PART[0]))
        return -1;
    float at = 10;
    float join = badged_words(NULL, INFO_JOIN, 0, 0, 0);
    const char *t = w->info;
    for (int part = 0; *t && *t != '\t'; part++) {
        char piece[WS_TEXT_MAX];
        usize n = 0;
        while (t[n] && t[n] != WS_INFO_PART[0] && t[n] != '\t' && n + 1 < sizeof(piece))
            n++;
        memcpy(piece, t, n);
        piece[n] = '\0';
        float pw = badged_words(NULL, piece, 0, 0, 0);
        if (want == part || (want < 0 && px >= at && px < at + pw)) {
            if (x0) *x0 = at;
            if (x1) *x1 = at + pw;
            return part;
        }
        at += pw + join;
        t += n;
        if (*t == WS_INFO_PART[0])
            t++;
        else
            break;
    }
    return -1;
}

static int info_part_at(const struct window *w, i32 x)
{
    return info_part_span(w, (float)(x - w->x) / (float)scale(), -1, NULL, NULL);
}

/* The part of a path the pointer is over, underlined: its window, or -1. */
static int hover_info_win = -1, hover_info_part = -1;
static int hover_box_win = -1, hover_box_part;   /* a title-bar box under the pointer */

static void bar_words(ink_canvas *c, const char *text, float x, float y, float fw, float right)
{
    if (!font || !text[0])
        return;
    char left[WS_TEXT_MAX];
    info_parts_joined(text, left, sizeof(left));
    char *tab = strchr(left, '\t');
    if (tab)
        *tab++ = '\0';
    float room = fw - 20 * wz - right, gap = 16 * wz;
    float base = middle(y + BAR_TEXT_H / 2.0f, BAR_WORDS_SIZE), mid = y + BAR_TEXT_H / 2.0f;
    float lw = badged_words(NULL, left, 0, 0, 0);
    if (tab && tab[0]) {
        float tw = badged_words(NULL, tab, 0, 0, 0);
        if (lw + gap + tw <= room)
            badged_words(c, tab, x + fw - 10 - right - tw, base, mid);
    }
    if (room <= 0)
        return;
    fit_words(left, 11.0f, room);
    badged_words(c, left, x + 10, base, mid);
}

/* ---- The title bar theme (docs/theme-format-spec.md) ----
 * The person's, from System/Themes/Title Bars (Soft unless they've picked
 * another), with their colour as --accent and its light or dark colours.
 * NULL: the built-in frame (Retro, below). Read with the settings
 * (read_bar_theme). The boxes go in the built-in 14-point slots, so clicks
 * land as before. */
static ink_picture *bar_theme;
static char bar_theme_read[160];         /* what it was read with: name, mode, colour */
static u32 bar_theme_generation;         /* in chrome_key: the GPU's copies are drawn again */
static ink_kept_piece *kept_frame[2][4]; /* [front][scale]: the frame and its glow, kept as dots */
static bool kept_faded[2][4];

static void forget_kept_frames(void)
{
    for (int f = 0; f < 2; f++)
        for (int s = 0; s < 4; s++) {
            ink_dispose_kept_piece(kept_frame[f][s]);
            kept_frame[f][s] = NULL;
        }
}

/* A piece in state (NULL normal), or else the normal one; -1 if neither.
 * *faded: the normal one stands in for "back" (drawn faded, as the spec
 * says). */
static int bar_piece(const char *name, const char *state, int scale, bool *faded)
{
    *faded = false;
    int k = state ? ink_find_piece(bar_theme, name, state, scale) : -1;
    if (k < 0) {
        k = ink_find_piece(bar_theme, name, NULL, scale);
        *faded = k >= 0 && state && strcmp(state, "back") == 0;
    }
    return k;
}

static void themed_piece(ink_canvas *c, const char *name, const char *state, float x, float y, float w, float h)
{
    bool faded;
    int k = bar_piece(name, state, c->scale, &faded);
    if (k >= 0)
        ink_draw_piece(c, bar_theme, k, x, y, w, h, faded ? 0.5f : 1.0f);
}

/* The frame piece (its glow or shadow too), kept as dots once for each
 * scale and stretched to the window: a blur is too slow to redo on every
 * frame of a resize. Its box is the window's. */
static void themed_glow(ink_canvas *c, float x, float y, float fw, float fh, bool is_front)
{
    int f = is_front ? 1 : 0, sc = c->scale >= 1 && c->scale <= 3 ? c->scale : 1;
    if (!kept_frame[f][sc]) {
        int k = bar_piece("frame", is_front ? NULL : "back", sc, &kept_faded[f][sc]);
        if (k < 0)
            return;
        kept_frame[f][sc] = ink_keep_piece(bar_theme, k, sc, c->zoom > 0 ? c->zoom : 1.0f);
        if (!kept_frame[f][sc])
            return;
    }
    ink_draw_kept_piece(c, kept_frame[f][sc], x, y, fw, fh, kept_faded[f][sc] ? 0.5f : 1.0f);
}

/* The title in the theme's title sample's style, centred, if it fits
 * between the boxes. */
static void themed_title(ink_canvas *c, const struct window *w, float x, float y, float fw, bool is_front)
{
    ink_text_style st;
    if (!(!is_front && ink_find_text_sample(bar_theme, "title", "back", &st)) &&
        !ink_find_text_sample(bar_theme, "title", NULL, &st))
        return;
    if (!font || !w->title[0])
        return;
    char t[sizeof(w->title)];
    if (st.upper)
        ink_text_upper(w->title, t, sizeof(t));
    else
        strlcpy(t, w->title, sizeof(t));
    float size = st.size * wz;
    float tw = ink_text_width(font, size, t);
    float room = fw - 2 * (BOX_IN + 2 * BOX + BOX_GAP) - 12 * wz;
    if (tw > room)
        return;
    float ascent, descent;
    ink_font_metrics(font, size, &ascent, &descent, NULL);
    /* Its capitals' middle on the bar's (Ada.64's capitals are about 0.7
     * of its ascent), as the Toolbox places words. */
    float base = whole(y + TITLE_H / 2 + ascent * 0.35f);
    ink_text(c, font, size, whole(x + (fw - tw) / 2), base, t, st.colour);
}

/* The frame, as in the designs: a dark rounded window; the title bar
 * with the rainbow pinstripes either side of the title, the close box (a
 * red square, pale inside), the full-screen box (blue, filled) and the
 * tuck box (a green box with a flat strip along its bottom); the info bar
 * under it and the key bar along the
 * bottom, when the program sets them. A window at the back has no
 * stripes and grey boxes, as on the IIgs. */
static bool peeking;                     /* drawing a full-screen window's slid-down title bar */

/* A window opening or closing (closing_start, below). */
#define CLOSE_MS 210
#define SWITCHER_MS 260
static bool closing;
static bool opening;                     /* the other way: growing, its window hidden till done */
static bool opening_from_switcher;
static int opening_win = -1;
static i32 closing_x, closing_y, closing_w, closing_h;
static i32 opening_x, opening_y, opening_w, opening_h;
static u64 closing_at;
static bool hidden_opening(int i);

/* A title-bar box held down: its window, which box, and whether the
 * pointer is still over it. It's shaded while held over, and acts when
 * let go over it, as on the Mac. */
enum { PART_NONE, PART_TITLE, PART_CLOSE, PART_TUCK, PART_INSIDE, PART_GRIP, PART_FULL };
static int box_pressed = -1;
static int box_part;
static bool box_over;

/* The box shaded on this frame (or its peek copy), or PART_NONE. */
static int shaded_box(const struct window *w)
{
    if (box_pressed < 0 || !box_over)
        return PART_NONE;
    const struct window *p = &windows[box_pressed];
    if (w == p || (w->peek_copy && box_pressed == front && p->full_screen))
        return box_part;
    return PART_NONE;
}
static bool bar_hidden(void);
static void draw_peek(ink_canvas *c, float ox, float oy);
static void draw_closing(ink_canvas *c, float ox, float oy);
static void peek_end(void);
static void peek_check(void);

static void draw_frame(ink_canvas *c, const struct window *w, float ox, float oy, bool is_front)
{
    float s = (float)scale();
    float x = w->x / s - ox, y = w->y / s - oy;
    float fw = frame_w(w) / s, fh = frame_h(w) / s;
    /* Only the bars: the window's picture covers the rest, its corners
     * rounded as it's copied (draw_inside). */
    if (w->alert || w->full_screen)      /* the alert draws its own strip; its edge goes on top */
        return;
    if (bar_theme)
        themed_piece(c, "bar", is_front ? NULL : "back", x, y, fw, TITLE_H);
    else
        top_round_rect(c, x, y, fw, TITLE_H, CORNER, TITLE_BAR);
    if (w->info[0]) {
        ink_rect(c, x, y + TITLE_H, fw, BAR_TEXT_H, TEXT_BAR);
        bar_words(c, w->info, x, y + TITLE_H, fw, 0);
        float x0, x1;
        if (hover_info_win >= 0 && &windows[hover_info_win] == w &&
            info_part_span(w, 0, hover_info_part, &x0, &x1) >= 0 && x1 < fw - 10)
            ink_rect(c, x + x0, y + TITLE_H + BAR_TEXT_H - 3.5f, x1 - x0, 1.2f, INK_HEX(0xe6e6ee));
    }
    if (w->keys[0]) {
        float ky = y + fh - BAR_TEXT_H;
        bottom_round_rect(c, x, ky, fw, BAR_TEXT_H, CORNER, TEXT_BAR);
        bar_words(c, w->keys, x, ky, fw, w->rules.step_w ? GRIP - 4 : 0);
    }

    if (bar_theme) {                     /* the title and the boxes from the theme */
        themed_title(c, w, x, y, fw, is_front);
        int held = is_front ? shaded_box(w) : PART_NONE;
        int over = is_front && !peeking && hover_box_win >= 0 && &windows[hover_box_win] == w ? hover_box_part
                                                                                         : PART_NONE;
        const char *back = is_front ? NULL : "back";
        float cx = x + BOX_IN, zx = x + fw - BOX_IN - BOX, fx = zx - BOX_GAP - BOX, by = y + BOX_TOP;
        if (peeking)
            fx = zx;                     /* no tuck on the slid-down bar */
        themed_piece(c, "close", held == PART_CLOSE ? "pressed" : over == PART_CLOSE ? "hover" : back, cx, by, BOX, BOX);
        if (resizable(w)) {
            /* On the slid-down bar the blue box takes the window back: the
             * theme's `restore` piece if it has one (question 112). */
            const char *full = peeking && ink_find_piece(bar_theme, "restore", NULL, c->scale) >= 0 ? "restore" : "full";
            themed_piece(c, full, held == PART_FULL ? "pressed" : over == PART_FULL ? "hover" : back, fx, by, BOX, BOX);
            if (!peeking)
                themed_piece(c, "tuck", held == PART_TUCK ? "pressed" : over == PART_TUCK ? "hover" : back, zx, by, BOX, BOX);
        }
        return;
    }

    /* The title, and the stripes up to a gap round it. */
    float tw = font && w->title[0] ? ink_text_width(font, TITLE_SIZE, w->title) : 0;
    float room = fw - 2 * STRIPES_IN - 20 * wz;
    if (tw > room)
        tw = 0;                          /* too narrow: stripes only */
    float tx = whole(x + (fw - tw) / 2);
    if (tw > 0)
        ink_text(c, font, TITLE_SIZE, tx, y + 19 * wz, w->title, is_front ? WHITE : GREY_TEXT);
    /* Room on the right for the full-screen box too (questions 110, 112). */
    float right_in = STRIPES_IN + (resizable(w) ? BOX + BOX_GAP : 0);
    if (is_front) {
        float left_end = tw > 0 ? tx - 10 * wz : x + fw - right_in;
        float right_start = tw > 0 ? tx + tw + 10 * wz : left_end;
        for (int i = 0; i < 6; i++) {
            float sy = y + (6 + i * 3.5f) * wz;
            if (left_end > x + STRIPES_IN)
                ink_rect(c, x + STRIPES_IN, sy, left_end - (x + STRIPES_IN), 1.5f * wz, ink_rainbow[i]);
            if (x + fw - right_in > right_start)
                ink_rect(c, right_start, sy, x + fw - right_in - right_start, 1.5f * wz, ink_rainbow[i]);
        }
    }

    /* The boxes: close (red), full-screen (blue) and tuck (green). The
     * slid-down title bar of a full-screen window (peeking) has no tuck,
     * and its blue box's inner box is smaller: it takes the window back. */
    float cx = x + BOX_IN, zx = x + fw - BOX_IN - BOX, fx = zx - BOX_GAP - BOX, by = y + BOX_TOP;
    if (peeking)
        fx = zx;
    ink_colour red = is_front ? ink_rainbow[3] : DIM_BOX, green = is_front ? ink_rainbow[0] : DIM_BOX;
    ink_colour blue = is_front ? ink_rainbow[5] : DIM_BOX;
    if (is_front) {
        /* Held down: a stronger tint inside. */
        int held = shaded_box(w);
        ink_colour rf = tint(red, TITLE_BAR), bf = tint(blue, TITLE_BAR), gf = tint(green, TITLE_BAR);
        if (held == PART_CLOSE) rf = tint(red, tint(red, rf));
        if (held == PART_FULL)  bf = tint(blue, tint(blue, bf));
        if (held == PART_TUCK)  gf = tint(green, tint(green, gf));
        ink_round_rect(c, cx, by, BOX, BOX, 1, rf);
        if (resizable(w)) {
            ink_round_rect(c, fx, by, BOX, BOX, 1, bf);
            if (!peeking)
                ink_round_rect(c, zx, by, BOX, BOX, 1, gf);
        }
    }
    ring(c, cx - 0.75f, by - 0.75f, BOX + 1.5f, BOX + 1.5f, 1.5f, 1.5f, red);
    if (resizable(w)) {                  /* only a window that resizes tucks (question 42) */
        ring(c, fx - 0.75f, by - 0.75f, BOX + 1.5f, BOX + 1.5f, 1.5f, 1.5f, blue);
        float in = peeking ? 4.5f : 3.0f;   /* filled to its edges (question 112) */
        ink_round_rect(c, fx + in, by + in, BOX - 2 * in, BOX - 2 * in, 0.5f, blue);
        if (!peeking) {
            ring(c, zx - 0.75f, by - 0.75f, BOX + 1.5f, BOX + 1.5f, 1.5f, 1.5f, green);
            /* Tuck, in the Retro style: a flat strip sharing the box's
             * bottom edge (appearance-styles.md). */
            float strip = 5.0f * wz;
            ring(c, zx - 0.75f, by + BOX - strip - 0.75f, BOX + 1.5f, strip + 1.5f, 1.5f, 1.5f, green);
        }
    }
}

/* ---- The person's own settings ----
 * From their System Settings.ini: their colour (0 to 5, the windows'
 * glow), the desktop picture and the screen saver. Read at the desktop's
 * start, when System Settings says they've changed (WINDOWSERVER_SETTINGS),
 * and when a window comes to the front if the file has changed since. */
static int glow_colour = 5;
static u64 glow_file_time;
static char picture_name[64];          /* the desktop picture; "" for none */
static char saver_name[64];            /* the screen saver; "" for none */
static u64 saver_after_ms;             /* idle this long; 0 never */

static void draw_background(void);
static u64 last_input;                 /* uptime of the last key, click or move */
static bool locked;                    /* the saver started; until login says the password was right */
static u64 saver_started;
static int saver_failures;             /* quick ends in a row while locked */
static void start_saver(void);

/* The pointer theme: read again if its name, Light or Dark, or the
 * person's colour has changed. True if it has. Refused whole if a needed
 * piece or its hot spot (the wait hands: their pivots) is missing. The
 * wait watch's ring (--wait) is the person's colour until the wait
 * pointer is animated. */
static bool read_pointer_theme(const char *name, bool light)
{
    char key[160];
    snprintf(key, sizeof(key), "%s|%d|%d", name, light, glow_colour);
    if (strcmp(key, pointer_theme_read) == 0)
        return false;
    strlcpy(pointer_theme_read, key, sizeof(pointer_theme_read));
    ink_dispose_picture(pointer_theme);
    pointer_theme = NULL;
    for (int i = 0; i < 6; i++) {
        ink_dispose_picture(wait_pics[i]);
        wait_pics[i] = NULL;
    }
    struct gs_volume_info vol;
    if (strcasecmp(name, GS_NONE) == 0 || gs_volume(&vol) != GS_OK)
        return true;
    char path[300], why[120];
    snprintf(path, sizeof(path), "/%s/%s/%s", vol.name, POINTER_THEMES_FOLDER, name);
    ink_colour mine = ink_rainbow[glow_colour >= 0 && glow_colour < 6 ? glow_colour : 5];
    ink_named_colour given[2] = { { "--accent", mine }, { "--wait", mine } };
    ink_picture_settings set = { given, 2, light };
    ink_picture *pic = ink_open_picture_with(path, &set, why, sizeof(why));
    if (!pic) {
        gs_log("The pointer theme %s %s, so the built-in pointers are drawn", name, why);
        return true;
    }
    static const char *const needed[] = { "arrow", "text", "hand", "wait", "wait-hand-long", "wait-hand-short" };
    for (int i = 0; i < 6; i++) {
        int k = ink_find_piece(pic, needed[i], NULL, 2);
        float x, y;
        if (k < 0 || !ink_piece_point(pic, k, i >= 4, &x, &y)) {
            gs_log("The pointer theme %s has no %s piece with its %s, so the built-in pointers are drawn", name,
                   needed[i], i >= 4 ? "pivot" : "hot spot");
            ink_dispose_picture(pic);
            return true;
        }
    }
    pointer_theme = pic;
    for (int i = 0; i < 6; i++) {          /* the watch's ring in each colour */
        given[1].colour = ink_rainbow[i];
        wait_pics[i] = ink_open_picture_with(path, &set, why, sizeof(why));
    }
    return true;
}

/* The title bar theme: read again if its name, Light or Dark, or the
 * person's colour has changed. True if it has. A theme that can't be
 * read, or lacks a needed piece, is refused whole, and the built-in frame
 * is drawn (theme-format-spec.md, "A broken theme"). */
static bool read_bar_theme(const char *name, bool light)
{
    char key[160];
    snprintf(key, sizeof(key), "%s|%d|%d", name, light, glow_colour);
    if (strcmp(key, bar_theme_read) == 0)
        return false;
    strlcpy(bar_theme_read, key, sizeof(bar_theme_read));
    forget_kept_frames();
    ink_dispose_picture(bar_theme);
    bar_theme = NULL;
    bar_theme_generation++;
    struct gs_volume_info vol;
    if (strcasecmp(name, GS_NONE) == 0 || gs_volume(&vol) != GS_OK)
        return true;
    char path[300], why[120];
    snprintf(path, sizeof(path), "/%s/%s/%s", vol.name, TITLE_BAR_THEMES_FOLDER, name);
    ink_named_colour given[1] = { { "--accent", ink_rainbow[glow_colour >= 0 && glow_colour < 6 ? glow_colour : 5] } };
    ink_picture_settings set = { given, 1, light };
    ink_picture *pic = ink_open_picture_with(path, &set, why, sizeof(why));
    if (!pic) {
        gs_log("The title bar theme %s %s, so the built-in title bar is drawn", name, why);
        return true;
    }
    static const char *const needed[] = { "bar", "close", "full", "tuck", "frame" };
    ink_text_style st;
    for (int i = 0; i < 5; i++)
        if (ink_find_piece(pic, needed[i], NULL, 2) < 0) {
            gs_log("The title bar theme %s has no %s piece, so the built-in title bar is drawn", name, needed[i]);
            ink_dispose_picture(pic);
            return true;
        }
    if (!ink_find_text_sample(pic, "title", NULL, &st)) {
        gs_log("The title bar theme %s has no title sample, so the built-in title bar is drawn", name);
        ink_dispose_picture(pic);
        return true;
    }
    bar_theme = pic;
    return true;
}

/* Read them again if the file has changed. True if the screen needs
 * drawing again. */
static bool read_settings(void)
{
    char path[260];
    snprintf(path, sizeof(path), "%s/Settings/System Settings.ini", person.home);
    struct gs_file_info info;
    u64 when = gs_info(path, &info) == GS_OK ? info.modified + 1 : 0;   /* 0: no file */
    if (when == glow_file_time)
        return false;
    glow_file_time = when;
    gs_settings *s = gs_settings_open_file(path);
    int was = glow_colour;
    glow_colour = gs_settings_colour(s, GS_SET_COLOUR, 5);
    char picture[64];
    gs_settings_text(s, GS_SET_DESKTOP_PICTURE, picture, sizeof(picture), GS_DEFAULT_DESKTOP_PICTURE);
    gs_settings_text(s, GS_SET_SCREEN_SAVER, saver_name, sizeof(saver_name), GS_DEFAULT_SCREEN_SAVER);
    i64 minutes = gs_settings_number(s, GS_SET_SAVER_AFTER, GS_DEFAULT_SAVER_AFTER);
    bool times = gs_settings_on(s, GS_SET_FRAME_TIMES, false);
    bool gpu = gs_settings_on(s, GS_SET_DRAW_WITH_GPU, true);
    char size[16];
    gs_settings_text(s, GS_SET_POINTER_SIZE, size, sizeof(size), "normal");
    char text_size[16];
    gs_settings_text(s, GS_SET_TEXT_SIZE, text_size, sizeof(text_size), "normal");
    char bar_name[64], mode[16];
    gs_settings_text(s, GS_SET_TITLE_BAR_THEME, bar_name, sizeof(bar_name), GS_DEFAULT_TITLE_BAR_THEME);
    gs_settings_text(s, GS_SET_LIGHT_DARK, mode, sizeof(mode), "dark");
    char pointer_name[64];
    gs_settings_text(s, GS_SET_POINTER_THEME, pointer_name, sizeof(pointer_name), GS_DEFAULT_POINTER_THEME);
    gs_settings_close(s);
    float z = strcasecmp(text_size, "larger") == 0 ? 1.5f : strcasecmp(text_size, "large") == 0 ? 1.25f : 1.0f;

    float k = strcasecmp(size, "large") == 0 ? POINTER_LARGE : 1.0f;
    if (k != pointer_k) {
        pointer_k = k;
        if (pointer_shown)
            make_pointer();
    }
    if (strcmp(picture, GS_NONE) == 0)
        picture[0] = '\0';
    if (strcmp(saver_name, GS_NONE) == 0 || strchr(saver_name, '/'))
        saver_name[0] = '\0';
    saver_after_ms = minutes > 0 && minutes <= 24 * 60 ? (u64)minutes * 60000 : 0;
    bool redraw = glow_colour != was;
    if (read_bar_theme(bar_name, strcasecmp(mode, "light") == 0))
        redraw = true;
    if (read_pointer_theme(pointer_name, strcasecmp(mode, "light") == 0) && pointer_shown)
        make_pointer();
    if (z != wz) {                       /* frames and menus: drawn again at the new size */
        wz = z;
        redraw = true;
    }
    bool gpu_changed = gpu != gpu_wanted;
    if (gpu_changed) {
        gpu_wanted = gpu_on = gpu;
        if (!gpu_on)
            wsgpu_stop();
        redraw = true;
    }
    if (times != timing || gpu_changed) {     /* Frame Times starts afresh */
        timing = times;
        t_since = gs_uptime();
        t_frames = 0;
        t_draw = t_show = t_worst = 0;
        timing_text[0] = '\0';
        redraw = true;
    }
    if (strcmp(picture, picture_name) != 0) {
        strlcpy(picture_name, picture, sizeof(picture_name));
        draw_background();
        redraw = true;
    }
    return redraw;
}

/* ---- The desktop picture ----
 * Drawn once, the size of the screen, filling it (cropped to keep its
 * shape, as "cover"); the desktop is drawn from this copy. NULL: plain. */
static u32 *backdrop;
static u32 backdrop_w, backdrop_h;
static bool backdrop_gpu;              /* freed: only the GPU has it (wsgpu_backdrop_kept) */

static void draw_background(void)
{
    free(backdrop);
    backdrop = NULL;
    backdrop_gpu = false;
    backdrop_version++;
    if (!picture_name[0] || !have_screen)
        return;
    char path[300], why[120];
    struct gs_volume_info vol;
    if (gs_volume(&vol) != GS_OK)
        return;
    snprintf(path, sizeof(path), "/%s/%s/%s", vol.name, DESKTOP_PICTURES_FOLDER, picture_name);
    ink_picture *pic = ink_open_picture(path, why, sizeof(why));
    if (!pic) {
        printf(C_GREY "  [windowserver] the desktop picture %s %s" C_RESET "\n", picture_name, why);
        return;
    }
    u32 *dots = malloc((u64)screen.width * screen.height * 4);
    if (dots) {
        ink_canvas c;
        ink_canvas_init(&c, dots, (int)screen.width, (int)screen.height, (int)screen.width, (int)screen.scale);
        ink_fill(&c, BACKGROUND);
        float pw, ph, sw = ink_width(&c), sh = ink_height(&c);
        ink_picture_size(pic, &pw, &ph);
        if (pw > 0 && ph > 0) {
            float k = sw / pw > sh / ph ? sw / pw : sh / ph;    /* fill the screen */
            ink_draw_picture(&c, pic, (sw - pw * k) / 2, (sh - ph * k) / 2, pw * k, ph * k, 1);
        }
        backdrop = dots;
        backdrop_w = screen.width;
        backdrop_h = screen.height;
    }
    ink_dispose_picture(pic);
}

/* Layers of the colour, each a little wider and all faint, so together
 * they're strongest at the frame and fade out. The front window glows a
 * little more than those behind it. */
static void draw_glow(ink_canvas *c, const struct window *w, float ox, float oy, bool is_front)
{
    if (w->full_screen)
        return;
    float s = (float)scale();
    if (bar_theme && !w->alert) {
        themed_glow(c, w->x / s - ox, w->y / s - oy, frame_w(w) / s, frame_h(w) / s, is_front);
        return;
    }
    float x = w->x / s - ox, y = w->y / s - oy + GLOW_DROP;
    float fw = frame_w(w) / s, fh = frame_h(w) / s;
    u32 alpha = is_front ? 9 : 3;                 /* out of 255, each layer */
    ink_colour colour = (ink_rainbow[glow_colour] & 0x00ffffffu) | alpha << 24;
    ink_path *outer = ink_new_path(), *frame = ink_new_path();
    if (outer && frame) {
        ink_add_round_rect(frame, w->x / s - ox, w->y / s - oy, fw, fh, CORNER);
        for (int i = 1; i <= GLOW_LAYERS; i++) {
            float e = (float)GLOW * i / GLOW_LAYERS;
            ink_clear_path(outer);
            ink_add_round_rect(outer, x - e, y - e, fw + 2 * e, fh + 2 * e, CORNER + e);
            ink_fill_cut(c, outer, frame, colour);
        }
    }
    ink_dispose_path(outer);
    ink_dispose_path(frame);
}

/* The dot of the inside at (x, y), counted from its top left: from the
 * picture, or the window's own colour where the picture doesn't reach
 * (while a resize catches up; windowserver.h, "Resizing"). */
static u32 inside_dot(const struct window *w, const u32 *pic, i32 x, i32 y)
{
    return (u32)x < w->pw && (u32)y < w->ph ? pic[(u64)y * w->pw + (u64)x] : PANEL;
}

/* Copy the part of a window's picture inside the area being drawn. */
/* What shows past the edge of a window's picture (it hasn't caught up
 * with a new size, or a full-screen window's whole screen isn't whole
 * steps): the frame's grey, or, full-screen, the picture's own edge. */
static u32 edge_colour(const struct window *w, const u32 *pic)
{
    if (!w->full_screen || !pic || !w->pw || !w->ph)
        return PANEL;
    return pic[(u64)(w->ph - 1) * w->pw] | 0xff000000u;
}

static void draw_inside(const struct window *w, i32 rx, i32 ry, i32 rw, i32 rh)
{
    i32 ix = inside_x(w), iy = inside_y(w);
    i32 x0 = ix > rx ? ix : rx, y0 = iy > ry ? iy : ry;
    i32 x1 = ix + (i32)w->w, y1 = iy + (i32)w->h;
    if (x1 > rx + rw) x1 = rx + rw;
    if (y1 > ry + rh) y1 = ry + rh;
    if (x0 >= x1 || y0 >= y1)
        return;
    const u32 *pic = w->pics[w->shown];
    u32 *dots = (u32 *)screen.pixels;
    u32 stride = screen.row_bytes / 4;
    /* With no key bar the inside's bottom corners are the window's: they
     * are rounded, blending into what's behind. */
    i32 r = w->desktop_layer || w->hosted || w->keys[0] || w->full_screen ? 0 : pts((i32)CORNER);
    i32 rt = w->alert ? pts((i32)CORNER) : 0;    /* an alert's top corners too */
    i32 bottom = iy + (i32)w->h;
    u32 past = edge_colour(w, pic);              /* past the picture's edge */
    i32 pic_x1 = ix + (i32)w->pw;                /* where the picture stops, across */
    if (w->desktop_layer) {
        /* See-through where nothing's drawn: its dots are premultiplied
         * (Ink drawing on clear dots leaves them so), laid over what's
         * below, the desktop picture. */
        i32 end = pic_x1 < x1 ? pic_x1 : x1;
        for (i32 y = y0; y < y1 && (u32)(y - iy) < w->ph; y++) {
            u32 *to = dots + (u64)y * stride;
            const u32 *from = pic + (u64)(y - iy) * w->pw - ix;
            for (i32 x = x0; x < end; x++) {
                u32 a = from[x] >> 24;
                if (a == 255)
                    to[x] = from[x];
                else if (a) {
                    u32 d = to[x], keep = 255 - a, out = 0xff000000u;
                    for (int sh = 0; sh < 24; sh += 8) {
                        u32 v = ((from[x] >> sh) & 0xff) + (((d >> sh) & 0xff) * keep + 127) / 255;
                        out |= (v > 255 ? 255 : v) << sh;
                    }
                    to[x] = out;
                }
            }
        }
        return;
    }
    for (i32 y = y0; y < y1; y++) {
        u32 *to = dots + (u64)y * stride;
        bool at_bottom = r && y >= bottom - r, at_top = rt && y < iy + rt;
        if (!at_bottom && !at_top) {
            i32 copy_end = (u32)(y - iy) < w->ph ? (pic_x1 < x1 ? pic_x1 : x1) : x0;
            if (copy_end > x0)
                memcpy(to + x0, pic + (u64)(y - iy) * w->pw + (u64)(x0 - ix), (u64)(copy_end - x0) * 4);
            for (i32 x = copy_end > x0 ? copy_end : x0; x < x1; x++)
                to[x] = past;
            continue;
        }
        float dy = at_top ? (float)(iy + rt - y) - 0.5f : (float)(y - (bottom - r)) + 0.5f;
        i32 rr = at_top ? rt : r;
        for (i32 x = x0; x < x1; x++) {
            float dx = x < ix + rr ? (float)(ix + rr - x) - 0.5f
                     : x >= ix + (i32)w->w - rr ? (float)(x - (ix + (i32)w->w - rr)) + 0.5f : 0;
            float cover = 1;
            if (dx > 0) {
                cover = (float)rr - sqrtf(dx * dx + dy * dy) + 0.5f;
                cover = cover < 0 ? 0 : cover > 1 ? 1 : cover;
            }
            u32 a = cover > 0 ? inside_dot(w, pic, x - ix, y - iy) : 0;
            if (cover >= 1) {
                to[x] = a;
            } else if (cover > 0) {
                u32 b = to[x], k = (u32)(cover * 256);
                u32 red = (((a >> 16) & 0xff) * k + ((b >> 16) & 0xff) * (256 - k)) >> 8;
                u32 green = (((a >> 8) & 0xff) * k + ((b >> 8) & 0xff) * (256 - k)) >> 8;
                u32 blue = ((a & 0xff) * k + (b & 0xff) * (256 - k)) >> 8;
                to[x] = 0xff000000u | red << 16 | green << 8 | blue;
            }
        }
    }
}

/* The resize grip, as in the designs: two short diagonal lines in the
 * frame's bottom-right corner, over the inside or at the key bar's end. */
static void draw_grip(ink_canvas *c, const struct window *w, float ox, float oy)
{
    if (!resizable(w) || w->full_screen)
        return;
    float s = (float)scale();
    float rx = (w->x + frame_w(w)) / s - ox, by = (w->y + frame_h(w)) / s - oy;
    ink_path *line = ink_new_path(), *shape = ink_new_path();
    if (line && shape) {
        ink_move_to(line, rx - 14, by - 4);
        ink_line_to(line, rx - 4, by - 14);
        ink_move_to(line, rx - 9, by - 3.5f);
        ink_line_to(line, rx - 3.5f, by - 9);
        ink_stroke(shape, line, 1.2f, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
        ink_fill_path(c, shape, DIM_BOX);
    }
    ink_dispose_path(line);
    ink_dispose_path(shape);
}

static void draw_drag(i32 rx0, i32 ry0, i32 rx1, i32 ry1);
static bool paint_gpu(i32 x0, i32 y0, i32 x1, i32 y1, u64 *drawn);
static void draw_switcher(ink_canvas *c, float ox, float oy);
static void switcher_step(void);
static bool tuck_animating(void);
static void tuck_step(void);
static void switcher_reveal(void);
static bool switcher_icon_rect(int i, i32 *x, i32 *y, i32 *w, i32 *h);
static void draw_tucking(ink_canvas *c, float ox, float oy);

/* Draw everything in the damaged area again, and show it. */
static void paint(void)
{
    sync_guests();
    if (!dmg || !have_screen) {
        dmg = false;
        return;
    }
    dmg = false;
    i32 s = scale();
    /* Whole points, so shapes and text land where they would on the full screen. */
    i32 x0 = dmg_x0 / s * s, y0 = dmg_y0 / s * s;
    i32 x1 = (dmg_x1 + s - 1) / s * s, y1 = (dmg_y1 + s - 1) / s * s;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (i32)screen.width) x1 = (i32)screen.width;
    if (y1 > (i32)screen.height) y1 = (i32)screen.height;
    if (x0 >= x1 || y0 >= y1)
        return;

    u64 started = gs_uptime();
    if (desktop && (backdrop || backdrop_gpu) &&
        (backdrop_w != screen.width || backdrop_h != screen.height))
        draw_background();             /* the screen changed size */
    u64 drawn;
    bool by_gpu = false;
    if (gpu_on && desktop && gpu_available()) {
        by_gpu = paint_gpu(x0, y0, x1, y1, &drawn);
        if (!by_gpu) {
            printf(C_GREY "  [windowserver] drawing with the CPU: the GPU's drawing failed" C_RESET "\n");
            gpu_on = false;
            wsgpu_stop();
        }
    }
    if (!by_gpu && gpu_showing) {
        /* The screen's own memory wasn't drawn while the GPU's picture
         * showed: all of it now. */
        x0 = y0 = 0;
        x1 = (i32)screen.width;
        y1 = (i32)screen.height;
    }
    gpu_showing = by_gpu;
    if (!by_gpu) {
    ink_canvas c;
    u32 stride = screen.row_bytes / 4;
    ink_canvas_init(&c, (u32 *)screen.pixels + (u64)y0 * stride + x0, x1 - x0, y1 - y0, (int)stride, s);
    float ox = (float)(x0 / s), oy = (float)(y0 / s);
    if (desktop && backdrop_gpu && !backdrop)
        draw_background();             /* only the GPU had it: drawn again for the CPU */
    if (desktop && backdrop) {
        for (i32 y = y0; y < y1; y++)
            memcpy((u32 *)screen.pixels + (u64)y * stride + x0, backdrop + (u64)y * backdrop_w + x0,
                   (u64)(x1 - x0) * 4);
    } else {
        ink_fill(&c, BACKGROUND);
    }
    if (desktop) {
        if (desktop_layer >= 0 && windows[desktop_layer].shown >= 0)
            draw_inside(&windows[desktop_layer], x0, y0, x1 - x0, y1 - y0);
        for (int i = 0; i < order_count; i++) {
            if (hidden_opening(order[i]) || windows[order[i]].tucked)
                continue;
            const struct window *w = &windows[order[i]];
            i32 ax, ay, aw, ah;
            window_area(w, &ax, &ay, &aw, &ah);
            if (ax >= x1 || ay >= y1 || ax + aw <= x0 || ay + ah <= y0)
                continue;
            if (w->hosted) {                 /* no frame: just its inside, in its host's pane */
                draw_inside(w, x0, y0, x1 - x0, y1 - y0);
                continue;
            }
            draw_glow(&c, w, ox, oy, looks_front(order[i]));
            if (w->x >= x1 || w->y >= y1 || w->x + frame_w(w) <= x0 || w->y + frame_h(w) <= y0)
                continue;
            draw_frame(&c, w, ox, oy, looks_front(order[i]));
            draw_inside(w, x0, y0, x1 - x0, y1 - y0);
            draw_grip(&c, w, ox, oy);
            if (w->alert)                /* a faint edge, as in the designs */
                ring(&c, w->x / (float)s - ox, w->y / (float)s - oy, frame_w(w) / (float)s,
                     frame_h(w) / (float)s, CORNER, 0.8f, EDGE);
        }
        draw_tucking(&c, ox, oy);
        draw_closing(&c, ox, oy);
        draw_peek(&c, ox, oy);
        if (!bar_hidden())
            draw_bar(&c, ox, oy, (float)screen.width / s);
        draw_open(&c, ox, oy);
        draw_switcher(&c, ox, oy);
        draw_drag(x0, y0, x1, y1);
    }
    drawn = gs_uptime();
    gs_screen_show((u32)x0, (u32)y0, (u32)(x1 - x0), (u32)(y1 - y0));
    }
    if (timing) {
        u64 now = gs_uptime();
        if (started - t_last > 500) {        /* after a pause: count afresh from here, */
            t_since = started;               /* so the rate is of the drawing, not the pause */
            t_frames = 0;
            t_draw = t_show = t_worst = 0;
        }
        t_last = now;
        t_frames++;
        t_draw += drawn - started;
        t_show += now - drawn;
        if (now - started > t_worst)
            t_worst = now - started;
        if (now - t_since >= 1000 && t_frames > 1) {
            snprintf(timing_text, sizeof(timing_text),
                     "%u a second  \xc2\xb7  draw %lu ms  \xc2\xb7  show %lu ms  \xc2\xb7  slowest %lu ms",
                     (u32)(t_frames * 1000 / (now - t_since)), (unsigned long)(t_draw / t_frames),
                     (unsigned long)(t_show / t_frames), (unsigned long)t_worst);
            t_since = now;
            t_frames = 0;
            t_draw = t_show = t_worst = 0;
            damage(0, 0, (i32)screen.width, pts(BAR_H));   /* shown at the next drawing */
        }
    }
}

static void paint_all(void)
{
    damage(0, 0, (i32)screen.width, (i32)screen.height);
    paint();
}

/* TEMP: close-lock-up tracing, through the system log to serial. */
static void ct(const char *fmt, ...)
{
    char line[160];
    va_list a;
    va_start(a, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, a);
    va_end(a);
    if (n > 0 && line[n - 1] == '\n')
        n--;
    if (n > 0)
        gs_log_line(GS_LOG_INFO, line, (usize)(n < (int)sizeof(line) ? n : (int)sizeof(line) - 1));
}

/* ---- Telling programs ---- */

#define PING_EVERY_MS 1000
#define BUSY_MS       2000              /* unanswered this long: the wait watch (Claude's, for Paul) */

static bool program_busy(const struct window *w)
{
    return w->ping_at && gs_uptime() - w->ping_at >= BUSY_MS;
}

static int tell(struct window *w, u8 kind, u16 code, i32 x, i32 y, const u32 *chars, int n)
{
    struct ws_window_events e;
    memset(&e, 0, sizeof(e));
    e.kind = WINDOWSERVER_WINDOW_EVENTS;
    e.window = w->number;
    e.count = 1;
    struct ws_event *ev = &e.events[0];
    ev->kind = kind;
    ev->code = code;
    ev->mods = mods;
    ev->x = x;
    ev->y = y;
    for (int i = 0; i < n && i < 2; i++)
        ev->chars[ev->count++] = chars[i];
    u64 now = gs_uptime();
    bool ping = !w->ping_at && now - w->pong_at >= PING_EVERY_MS;
    if (ping) {
        e.events[1].kind = WS_PING;
        e.count = 2;
    }
    int err = gs_box_post(w->box, &e, (u32)(3 * sizeof(u32) + e.count * sizeof(struct ws_event)));
    if (ping && !err)
        w->ping_at = now | 1;            /* never 0: that's "none out" */
    return err;
}

static void close_menus(void);

/* Set while bringing a window forward because its program asked: its
 * WS_FRONT says so, so the program can tell a late one from the person's
 * choice. */
static bool front_asked;
static void remember(const struct window *w);

/* One visible window is enough to keep the task out of early eviction. */
static void update_tuck_hint(int task)
{
    bool tucked = false;
    for (int i = 0; i < MAX_WINDOWS; i++) {
        const struct window *w = &windows[i];
        if (!w->used || w->task != task || w->shown < 0)
            continue;
        if (!w->tucked) {
            gs_screen_tucked(task, false);
            return;
        }
        tucked = true;
    }
    gs_screen_tucked(task, tucked);
}

static void set_front(int i)
{
    if (i >= 0 && windows[i].tucked) {
        windows[i].tucked = false;
        windows[i].tucking = false;
        update_tuck_hint(windows[i].task);
        remember(&windows[i]);
        damage(0, 0, (i32)screen.width, (i32)screen.height);
    }
    if (front == i) {
        if (i >= 0 && front_asked)           /* answer every asking (question 116) */
            tell(&windows[i], WS_FRONT, WS_FRONT_ASKED, 0, 0, NULL, 0);
        return;
    }
    peek_end();
    if (open_menu > 0)
        close_menus();                   /* the bar's menus are the old front window's */
    damage(0, 0, (i32)screen.width, pts(BAR_H));
    if (front >= 0) {
        tell(&windows[front], WS_BACK, 0, 0, 0, NULL, 0);
        damage_window(&windows[front]);
    }
    front = i;
    if (desktop && read_settings())      /* changed in System Settings since */
        damage(0, 0, (i32)screen.width, (i32)screen.height);
    if (i >= 0) {
        /* to the top of the stack */
        int at = -1;
        for (int k = 0; k < order_count; k++)
            if (order[k] == i)
                at = k;
        if (at >= 0) {
            for (int k = at; k < order_count - 1; k++)
                order[k] = order[k + 1];
            order[order_count - 1] = i;
        }
        guests_above_hosts(windows[i].hosted ? windows[i].hosted - 1 : i);
        tell(&windows[i], WS_FRONT, front_asked ? WS_FRONT_ASKED : 0, 0, 0, NULL, 0);
        damage_window(&windows[i]);
    }
    peek_check();                        /* the pointer may already be at the top */
}

static int find_window(int task, u32 number);

/* The dialog a program has up (the newest, if several), unless it's
 * window `i` itself: -1 if none. */
static int modal_for(int task, int i)
{
    int dialog = -1;
    for (int k = 0; k < order_count; k++)
        if (windows[order[k]].modal && windows[order[k]].task == task)
            dialog = order[k];
    return dialog == i ? -1 : dialog;
}

/* ---- Where windows go ---- */

static void window_settings_path(char *out, usize size)
{
    snprintf(out, size, "%s/Settings/Windows.ini", person.home);
}

static i32 number(const char *t)
{
    while (*t == ' ')
        t++;
    bool minus = *t == '-';
    if (minus)
        t++;
    i32 n = 0;
    while (*t >= '0' && *t <= '9' && n < 100000)
        n = n * 10 + (*t++ - '0');
    return minus ? -n : n;
}

/* A program's line in Windows.ini: its place in points, then its size
 * in steps if it has one (`*steps_w` -1 if not), then its flags if any
 * (1 tucked away, 2 full-screen). */
static bool remembered(const char *program, i32 *x, i32 *y, i32 *steps_w, i32 *steps_h,
                       bool *tucked, bool *full)
{
    char path[260], value[96];
    window_settings_path(path, sizeof(path));
    gs_settings *s = gs_settings_open_file(path);
    if (!s)
        return false;
    bool ok = gs_settings_text(s, program, value, sizeof(value), "") && value[0];
    gs_settings_close(s);
    if (!ok)
        return false;
    i32 n[5];
    int count = 0;
    for (char *t = value; t && count < 5; t = strchr(t, ',')) {
        if (*t == ',')
            t++;
        n[count++] = number(t);
    }
    if (count < 2)
        return false;
    *x = n[0];
    *y = n[1];
    *steps_w = (count == 4 || count == 5) && n[2] >= 0 ? n[2] : -1;
    *steps_h = (count == 4 || count == 5) && n[3] >= 0 ? n[3] : -1;
    if (tucked) *tucked = (count == 3 && n[2] == 1) || (count == 5 && (n[4] & 1));
    if (full) *full = count == 5 && (n[4] & 2);
    return true;
}

static void remember(const struct window *w)
{
    char path[260], value[96];
    window_settings_path(path, sizeof(path));
    struct gs_file_info info;
    bool existed = gs_info(path, &info) == GS_OK;
    gs_settings *s = gs_settings_open_file(path);
    if (!s)
        return;
    /* Your size and place, not the full-screen ones. */
    i32 k = scale();
    i32 x = w->full_screen ? w->full_x : w->x;
    i32 y = w->full_screen ? w->full_y : w->y;
    u32 iw = w->full_screen ? w->full_w : w->w;
    u32 ih = w->full_screen ? w->full_h : w->h;
    if (resizable(w)) {
        const struct ws_size_rules *r = &w->rules;
        i32 pw = (i32)iw / k - (i32)r->base_w, ph = (i32)ih / k - (i32)r->base_h;
        int flags = (w->tucked ? 1 : 0) | (w->full_screen ? 2 : 0);
        char tail[8] = "";
        if (flags)
            snprintf(tail, sizeof(tail), ", %d", flags);
        snprintf(value, sizeof(value), "%d, %d, %d, %d%s", (int)(x / k), (int)(y / k),
                 (int)(pw > 0 ? pw / (i32)r->step_w : 0), (int)(ph > 0 ? ph / (i32)r->step_h : 0),
                 tail);
    } else {
        snprintf(value, sizeof(value), "%d, %d%s", (int)(x / k), (int)(y / k),
                 w->tucked ? ", 1" : "");
    }
    gs_settings_set_text(s, w->keep, value);
    gs_settings_save(s);
    gs_settings_close(s);
    if (!existed)
        gs_set_owner(path, &person.uid, &person.group);   /* the person's own file */
}

/* Keep a frame (x, y in dots) on the screen: below the menu bar, and all
 * of it showing if it fits; otherwise enough of its title bar to grab. */
static void keep_on_screen(const struct window *w, i32 *x, i32 *y, bool whole_window)
{
    i32 sw = (i32)screen.width, sh = (i32)screen.height, s = scale();
    i32 fw = frame_w(w), fh = frame_h(w);
    if (whole_window && fw <= sw) {
        if (*x + fw > sw) *x = sw - fw;
        if (*x < 0) *x = 0;
    } else {
        if (*x > sw - pts(KEEP_SHOWING)) *x = sw - pts(KEEP_SHOWING);
        if (*x + fw < pts(KEEP_SHOWING)) *x = pts(KEEP_SHOWING) - fw;
    }
    if (whole_window && fh <= sh - pts(BAR_H) && *y + fh > sh)
        *y = sh - fh;
    if (*y > sh - pts(TITLE_H)) *y = sh - pts(TITLE_H);
    if (*y < pts(BAR_H)) *y = pts(BAR_H);
    *x = *x / s * s;
    *y = *y / s * s;
}

/* The desktop layer doesn't count: it isn't a window that's placed (so
 * Scout's first browser still goes where it was left). */
static bool program_has_window(int task, int except)
{
    for (int i = 0; i < MAX_WINDOWS; i++)
        if (i != except && windows[i].used && !windows[i].desktop_layer &&
            windows[i].task == task)
            return true;
    return false;
}

/* Has another window the same name in Windows.ini open? Another copy of
 * the same program (GS/Term runs one copy per shell window: each new one
 * cascades rather than landing on the last one's remembered place), or
 * a window with the same key (the same folder in Scout). */
static bool name_has_window(const char *keep, int except)
{
    for (int i = 0; i < MAX_WINDOWS; i++)
        if (i != except && windows[i].used && !windows[i].desktop_layer &&
            strcmp(windows[i].keep, keep) == 0)
            return true;
    return false;
}

static void place(struct window *w, int index, const struct ws_new_window *m)
{
    i32 x, y;
    if (m->place == WS_PLACE_AT) {
        x = pts(m->x);
        y = pts(m->y) - pts(TITLE_H);
    } else if (m->place == WS_PLACE_CENTRE) {
        int p = m->parent >= 0 ? find_window(w->task, (u32)m->parent) : -1;
        if (p >= 0 && p != index) {      /* over the window it belongs to */
            const struct window *o = &windows[p];
            x = o->x + (frame_w(o) - frame_w(w)) / 2;
            y = o->y + title_h(o) + ((i32)o->h - frame_h(w)) / 3;
        } else {
            x = ((i32)screen.width - frame_w(w)) / 2;
            y = pts(BAR_H) + ((i32)screen.height - pts(BAR_H) - frame_h(w)) / 3;
        }
    } else if ((m->keep[0] || !program_has_window(w->task, index)) &&
               !name_has_window(w->keep, index) &&
               remembered(w->keep, &x, &y, &w->restore_w, &w->restore_h, &w->tucked,
                          &w->restore_full)) {
        /* Its program's first window, or one with a key of its own (each
         * folder in Scout): where that was left. */
        x = w->restore_x = pts(x);
        y = w->restore_y = pts(y);
    } else {
        /* Cascade: each a little down and right of the last; back to the
         * start when one wouldn't fit. */
        if (cascade_x == 0 || pts(cascade_x) + frame_w(w) > (i32)screen.width ||
            pts(cascade_y) + frame_h(w) > (i32)screen.height) {
            cascade_x = 40;
            cascade_y = BAR_H + 20;
        }
        x = pts(cascade_x);
        y = pts(cascade_y);
        cascade_x += CASCADE;
        cascade_y += CASCADE;
    }
    keep_on_screen(w, &x, &y, true);
    w->x = x;
    w->y = y;
}

/* ---- Windows coming and going ---- */

static int find_window(int task, u32 number)
{
    for (int i = 0; i < MAX_WINDOWS; i++)
        if (windows[i].used && windows[i].task == task && windows[i].number == number)
            return i;
    return -1;
}

static void free_bar(struct bar *b)
{
    if (b) {
        free(b->data);
        free(b);
    }
}

/* What the pointer is holding, until the button is let go. */
static int resizing = -1;                /* the window whose grip is held */
static i32 resize_x, resize_y;           /* where the pointer was then, in dots */
static u32 resize_w, resize_h;           /* and the inside's size */

static int dragging = -1;                /* the window whose title bar is held */
static i32 drag_dx, drag_dy;
static int captured = -1;                /* the window a press inside went to, until let go */
static int info_pressed = -1, info_press_part;   /* an info bar part pressed: the same */

static void drag_window_gone(int i);
static void update_shape(void);
static void closing_start(const struct window *w);
static void opening_start(int i);
static bool hidden_opening(int i);

static void remove_window(int i)
{
    struct window *w = &windows[i];
    ct("[closetrace] ws: remove_window %d (%s) start\n", i, w->title);   /* TEMP */
    hosting_gone(i);
    drag_window_gone(i);
    ct("[closetrace] ws: rw %d hosting/drag done", i);
    if (desktop_layer == i)
        desktop_layer = -1;
    if (resizing == i) resizing = -1;            /* nothing held on a window that's gone */
    if (dragging == i) dragging = -1;
    if (captured == i) captured = -1;
    if (box_pressed == i) box_pressed = -1;
    if (info_pressed == i) info_pressed = -1;
    if (hover_info_win == i) hover_info_win = -1;
    if (hover_box_win == i) hover_box_win = -1;
    if (opening_win == i) {
        opening = closing = false;
        opening_win = -1;
    }
    if (w->shown >= 0) {
        damage_window(w);
        closing_start(w);                        /* a quick shrink to nothing */
    }
    ct("[closetrace] ws: rw %d closing anim started", i);
    if (open_owner == i)
        close_menus();
    free_bar(w->bar);
    w->bar = NULL;
    damage(0, 0, (i32)screen.width, pts(BAR_H));
    ct("[closetrace] ws: rw %d before wsgpu_forget", i);
    wsgpu_forget(i);                             /* before its shares go */
    ct("[closetrace] ws: rw %d after wsgpu_forget", i);
    for (int k = 0; k < 2; k++) {
        if (w->shares[k] > 0)
            gs_share_drop(w->shares[k]);
        if (w->next_shares[k] > 0)
            gs_share_drop(w->next_shares[k]);
    }
    int at = -1;
    for (int k = 0; k < order_count; k++)
        if (order[k] == i)
            at = k;
    if (at >= 0) {
        for (int k = at; k < order_count - 1; k++)
            order[k] = order[k + 1];
        order_count--;
    }
    if (w->switcher_icon)
        ink_dispose_picture(w->switcher_icon);
    if (w->switcher_card_icon)
        ink_dispose_picture(w->switcher_card_icon);
    int task = w->task;
    memset(w, 0, sizeof(*w));
    ct("[closetrace] ws: rw %d shares dropped, cleared", i);
    update_tuck_hint(task);
    ct("[closetrace] ws: rw %d tuck hint done", i);
    update_shape();                              /* its text areas went with it */
    ct("[closetrace] ws: rw %d shape done, front %d", i, front);
    if (front == i) {
        front = -1;
        for (int k = order_count - 1; k >= 0; k--)
            if (!windows[order[k]].tucked && !windows[order[k]].desktop_layer) {
                set_front(order[k]);
                break;
            }
        if (front < 0 && desktop_layer >= 0 && windows[desktop_layer].shown >= 0)
            set_front(desktop_layer);
    }
    ct("[closetrace] ws: remove_window %d done\n", i);   /* TEMP */
}

static bool share_in_use(int share)
{
    for (int i = 0; i < MAX_WINDOWS; i++) {
        const struct window *w = &windows[i];
        if (w->used && (w->shares[0] == share || w->shares[1] == share ||
                        w->next_shares[0] == share || w->next_shares[1] == share))
            return true;
    }
    return false;
}

/* Opens a program's two pictures, each at least `width` by `height` dots.
 * On failure nothing is kept. */
static bool open_one(i32 share, u32 width, u32 height, int *out, u32 **pic)
{
    struct gs_share_info info;
    *out = 0;
    if (share <= 0 || share_in_use(share) || gs_share_open(share, &info) != GS_OK)
        return false;
    if (info.bytes < (u64)width * height * 4) {         /* too small for the size given */
        gs_share_drop(share);
        return false;
    }
    *out = share;
    *pic = (u32 *)info.address;
    return true;
}

static bool open_pair(const i32 shares[2], u32 width, u32 height, int out[2], u32 *pics[2])
{
    out[1] = 0;
    if (shares[1] == shares[0] || !open_one(shares[0], width, height, &out[0], &pics[0]))
        return false;
    if (!open_one(shares[1], width, height, &out[1], &pics[1])) {
        gs_share_drop(out[0]);
        out[0] = 0;
        return false;
    }
    return true;
}

static ink_picture *load_switcher_icon(const u8 app[16], const char *program, char *name, usize name_size)
{
    char package[GS_PATH_MAX], path[GS_PATH_MAX], why[120];
    name[0] = '\0';
    int fd = gs_open_id(app, GS_OPEN_READ);
    if (fd >= 0) {
        struct gs_file_info info;
        int err = gs_info_open(fd, &info, package);
        gs_close(fd);
        if (err == GS_OK && (info.flags & GS_FLAG_FOLDER)) {
            strlcpy(name, info.name, name_size);
            struct gs_app_about about;
            if (gs_app_about(package, &about) && about.name[0])
                strlcpy(name, about.name, name_size);
            path_join(path, sizeof(path), package, "Icon");
            ink_picture *pic = ink_open_picture(path, why, sizeof(why));
            if (pic) return pic;
        }
    }
    /* The desktop's GS/Term windows are hosted by the small system binary
     * /System/gsterm, while its user-facing app package (and icon) is in
     * System/Utilities/GS Term. The task id therefore names the binary,
     * not that package. */
    if (strcmp(program, "gsterm") == 0) {
        struct gs_volume_info vol;
        if (gs_volume(&vol) == GS_OK) {
            snprintf(package, sizeof(package), "/%s/System/Utilities/GS Term", vol.name);
            strlcpy(name, "GS Term", name_size);
            path_join(path, sizeof(path), package, "Icon");
            ink_picture *pic = ink_open_picture(path, why, sizeof(why));
            if (pic) return pic;
        }
    }
    gs_standard_icon("App", path, sizeof(path));
    return ink_open_picture(path, why, sizeof(why));
}

/* Use the same file and folder icon rules as Scout and the desktop. */
static void update_switcher_card_icon(struct window *w)
{
    if (!w) return;
    if (w->switcher_card_icon) {
        ink_dispose_picture(w->switcher_card_icon);
        w->switcher_card_icon = NULL;
    }
    if (w->switcher_file_kind == WS_WINDOW_FILE_NONE) return;

    char path[GS_PATH_MAX], why[120];
    const char *fallback = "Folder";
    if (w->switcher_file_kind == WS_WINDOW_FILE_APPS) {
        gs_standard_icon("Folder Apps", path, sizeof(path));
        fallback = "Folder Apps";
    } else if (w->switcher_file_kind == WS_WINDOW_FILE_PATH) {
        struct gs_file_info info;
        strlcpy(path, w->switcher_file_path, sizeof(path));
        if (gs_info(path, &info) != GS_OK) return;

        char parent[GS_PATH_MAX];
        strlcpy(parent, path, sizeof(parent));
        char *slash = strrchr(parent, '/');
        if (!slash) return;
        if (slash == parent) slash[1] = '\0';
        else *slash = '\0';
        gs_item_icon_for_home(person.home, parent, &info, path, sizeof(path), &fallback);
    } else {
        return;
    }

    w->switcher_card_icon = ink_open_picture(path, why, sizeof(why));
    if (!w->switcher_card_icon && fallback) {
        gs_standard_icon(fallback, path, sizeof(path));
        w->switcher_card_icon = ink_open_picture(path, why, sizeof(why));
    }
}

static bool new_window(const struct gs_message *msg, const struct ws_new_window *m)
{
    if (find_window(msg->from_task, m->window) >= 0)
        return false;                                /* that number is in use */
    i32 sw = (i32)screen.width / scale(), sh = (i32)screen.height / scale();
    if (m->width == 0 || m->height == 0 || m->width > (u32)sw || m->height > (u32)sh)
        return false;
    bool layer = (m->flags & WS_WINDOW_DESKTOP) != 0;
    if (layer && (m->flags != WS_WINDOW_DESKTOP || !gs_id_same(&msg->from_user, &person.uid) ||
                  desktop_layer >= 0 || sh <= BAR_H || m->height > (u32)(sh - BAR_H)))
        return false;
    int i = 0;
    while (i < MAX_WINDOWS && windows[i].used)
        i++;
    if (i == MAX_WINDOWS)
        return false;
    struct window *w = &windows[i];
    memset(w, 0, sizeof(*w));
    w->task = msg->from_task;
    w->uid = msg->from_user;
    w->number = m->window;
    w->w = w->pw = m->width * (u32)scale();
    w->h = w->ph = m->height * (u32)scale();
    w->shown = -1;
    w->modal = (m->flags & WS_WINDOW_MODAL) != 0;
    w->parent = m->parent;
    w->alert = (m->flags & WS_WINDOW_ALERT) != 0;
    w->desktop_layer = layer;
    memcpy(w->box, m->box, sizeof(w->box));
    w->box[sizeof(w->box) - 1] = '\0';
    memcpy(w->title, m->title, sizeof(w->title));
    w->title[sizeof(w->title) - 1] = '\0';

    if (!open_pair(m->shares, w->w, w->h, w->shares, w->pics)) {
        memset(w, 0, sizeof(*w));
        return false;
    }
    struct gs_task_info list[32];
    int n = gs_tasks(list, 32);
    for (int k = 0; k < n; k++)
        if (list[k].id == w->task) {
            strlcpy(w->program, list[k].name, sizeof(w->program));
            strlcpy(w->switcher_name, list[k].name, sizeof(w->switcher_name));
            memcpy(w->app_id, list[k].app, sizeof(w->app_id));
            w->switcher_icon = load_switcher_icon(list[k].app, list[k].name, w->switcher_name, sizeof(w->switcher_name));
        }
    if (!w->switcher_name[0])
        strlcpy(w->switcher_name, w->title, sizeof(w->switcher_name));
    char key[sizeof(m->keep) + 1];
    memcpy(key, m->keep, sizeof(m->keep));
    key[sizeof(m->keep)] = '\0';
    for (char *c = key; *c; c++)
        if (*c == '=' || *c == '#' || (u8)*c < ' ')
            *c = '_';                                /* nothing that would break its line */
    if (key[0])
        snprintf(w->keep, sizeof(w->keep), "%s: %s", w->program, key);
    else if (strcmp(w->program, "gsterm") == 0 && strncmp(w->title, "Shell ", 6) == 0)
        snprintf(w->keep, sizeof(w->keep), "%s: %s", w->program, w->title);
    else
        strlcpy(w->keep, w->program, sizeof(w->keep));
    w->used = true;
    w->restore_w = w->restore_h = -1;
    if (layer) {
        desktop_layer = i;
        w->y = pts(BAR_H);
    } else {
        place(w, i, m);
    }
    if (gs_bell_on_end(w->task, BELL_GONE) == GS_ERR_NO_TASK)
        remove_window(i);                            /* it's gone already */
    return true;
}

static void show_window(const struct gs_message *msg, const struct ws_show *m)
{
    int i = find_window(msg->from_task, m->window);
    if (i < 0 || m->which > 1)
        return;
    struct window *w = &windows[i];
    if (w->shares[m->which] <= 0 && w->next_shares[0] <= 0)
        return;                              /* let go (Spare pictures), and not made again */
    int old = w->shown;
    if (w->next_shares[0] > 0) {
        /* The first picture of a new size: the old pair goes (the program
         * has let go of it already, so it's freed now). */
        wsgpu_forget(i);
        w->free_due = 0;                     /* the old pair's: gone */
        w->free_owed = 0;
        for (int k = 0; k < 2; k++) {
            if (w->shares[k] > 0)            /* one may have been let go */
                gs_share_drop(w->shares[k]);
            w->shares[k] = w->next_shares[k];
            w->pics[k] = w->next_pics[k];
            w->next_shares[k] = 0;
        }
        w->pw = w->next_w;
        w->ph = w->next_h;
        w->shown = (int)m->which;
        if (old >= 0) {
            damage_window(w);
            return;                          /* no WS_FREE: the old pair is gone */
        }
    }
    w->shown = (int)m->which;
    if (old < 0) {
        update_tuck_hint(w->task);
        front_asked = true;
        if (!w->desktop_layer) {
            order[order_count++] = i;
            host_if_asked(i);            /* the Workshop's Live pane, if it asked */
            if (!w->tucked)
                set_front(i);
        } else if (front < 0) {
            set_front(i);
        }
        front_asked = false;
        damage_window(w);
        if (!w->tucked)
            opening_start(i);                /* grows from nothing first */
    } else {
        i32 x = m->x, y = m->y, wd = m->w, ht = m->h;
        if (x < 0) { wd += x; x = 0; }
        if (y < 0) { ht += y; y = 0; }
        if (x + wd > (i32)w->w) wd = (i32)w->w - x;
        if (y + ht > (i32)w->h) ht = (i32)w->h - y;
        damage(inside_x(w) + x, inside_y(w) + y, wd, ht);
        wsgpu_changed(i, x, y, wd, ht);
    }
    if (old >= 0 && old != w->shown) {
        if (w->free_due &&                   /* shown again before the screen was drawn */
            tell(w, WS_FREE, (u16)(w->free_due - 1), (i32)w->free_pair, gpu_showing ? WS_FREE_GPU : 0, NULL, 0))
            w->free_owed |= (u8)(1 << (w->free_due - 1));
        w->free_due = (u8)(old + 1);
        w->free_pair = w->pair;
    }
}

/* After painting: the pictures shown over are free again. */
#define FREE_RETRY_MS 10
static void send_frees(void)
{
    for (int i = 0; i < MAX_WINDOWS; i++) {
        struct window *w = &windows[i];
        if (!w->used)
            continue;
        if (w->free_due) {
            w->free_owed |= (u8)(1 << (w->free_due - 1));
            w->free_due = 0;
        }
        for (int k = 0; k < 2; k++)
            if ((w->free_owed >> k & 1) &&
                tell(w, WS_FREE, (u16)k, (i32)w->free_pair, gpu_showing ? WS_FREE_GPU : 0, NULL, 0) == GS_OK)
                w->free_owed &= (u8)~(1 << k);
    }
}

/* Any WS_FREE still to go: the main loop comes back soon to try again. */
static bool frees_owed(void)
{
    for (int i = 0; i < MAX_WINDOWS; i++)
        if (windows[i].used && windows[i].free_owed)
            return true;
    return false;
}

/* WINDOWSERVER_PICTURES: a resized window's new pair (windowserver.h,
 * "Resizing"). Kept aside until its first SHOW. */
static void new_pictures(const struct gs_message *msg, const struct ws_pictures *m)
{
    int i = find_window(msg->from_task, m->window);
    if (i < 0 || windows[i].desktop_layer)
        return;
    struct window *w = &windows[i];
    w->pair++;                               /* counted even if refused: the program counts it */
    for (int k = 0; k < 2; k++)              /* a pair not shown yet is replaced */
        if (w->next_shares[k] > 0) {
            gs_share_drop(w->next_shares[k]);
            w->next_shares[k] = 0;
        }
    u32 most_w = screen.width, most_h = screen.height;
    if (m->width == 0 || m->height == 0 || m->width > most_w || m->height > most_h)
        return;
    if (!open_pair(m->shares, m->width, m->height, w->next_shares, w->next_pics))
        return;
    w->next_w = m->width;
    w->next_h = m->height;
}

/* Spare pictures (windowserver.h): a still window's other picture, let
 * go by its program, and made again before it next draws. */
static void drop_picture(const struct gs_message *msg, const struct ws_picture *m)
{
    int i = find_window(msg->from_task, m->window);
    if (i < 0 || m->which > 1)
        return;
    struct window *w = &windows[i];
    int k = (int)m->which;
    if (m->pair != w->pair || k == w->shown || w->shares[k] <= 0 || w->next_shares[0] > 0)
        return;
    if (w->free_due == k + 1)
        w->free_due = 0;                     /* it knows it's free: it let it go */
    w->free_owed &= (u8)~(1 << k);
    wsgpu_forget_picture(i, k);              /* before its share goes */
    gs_share_drop(w->shares[k]);
    w->shares[k] = 0;
    w->pics[k] = NULL;
}

static void new_picture(const struct gs_message *msg, const struct ws_picture *m)
{
    int i = find_window(msg->from_task, m->window);
    struct window *w = i >= 0 ? &windows[i] : NULL;
    int k = (int)m->which;
    if (!w || m->which > 1 || m->pair != w->pair || w->shares[k] > 0 || w->next_shares[0] > 0 ||
        !open_one(m->share, w->pw, w->ph, &w->shares[k], &w->pics[k])) {
        if (m->share > 0 && !share_in_use(m->share))
            gs_share_drop(m->share);         /* refused: not held for nothing */
    }
}

static void windows_gone(void)
{
    for (int i = 0; i < MAX_WINDOWS; i++)
        if (windows[i].used && gs_bell_on_end(windows[i].task, BELL_GONE) == GS_ERR_NO_TASK) {
            ct("[closetrace] ws: task %d gone, removing window %d\n", windows[i].task, i);   /* TEMP */
            remove_window(i);
        }
}

static void start_desktop(const struct ws_desktop *d)
{
    person = *d;
    person.name[sizeof(person.name) - 1] = '\0';
    person.home[sizeof(person.home) - 1] = '\0';
    desktop = true;
    cascade_x = 0;
    glow_file_time = (u64)-1;
    picture_name[0] = '\0';
    read_settings();
    last_input = gs_uptime();
    if (!font) {
        char path[300], why[120];
        struct gs_volume_info vol;
        if (gs_volume(&vol) == GS_OK) {
            snprintf(path, sizeof(path), "/%s/%s", vol.name, FONT_PATH);
            font = ink_open_font(path, why, sizeof(why));
            if (!font)
                printf(C_GREY "  [windowserver] %s %s, so there's no text" C_RESET "\n", FONT_PATH, why);
        }
    }
    if (have_screen)
        paint_all();
}

static void drag_stop_now(void);
static void stop_saver(void);

static void end_desktop(void)
{
    peek_end();
    for (int i = 0; i < MAX_WINDOWS; i++)
        if (windows[i].used)
            remove_window(i);
    drag_stop_now();
    desktop = false;
    open_menu = open_item = open_owner = -1;
    drawn = false;
    front = -1;
    stop_saver();
    free(backdrop);
    backdrop = NULL;
    backdrop_gpu = false;
    wsgpu_stop();                        /* its pictures' memory back */
    if (have_screen)
        paint_all();
}

/* ---- The pointer on the desktop ---- */


/* A full-screen window in front hides the bar, until the system key and
 * Space opens it (question 103). */
static bool bar_hidden(void)
{
    return desktop && front >= 0 && windows[front].full_screen && open_menu < 0;
}

/* The pointer resting at the top edge over a full-screen window in front:
 * its title bar slides down (question 111). peek is where it is going
 * (down or up); peek_k is where it is, 0 up to 1 fully down; peek_anim is
 * the slide in progress, +1 down and -1 up. */
static bool peek;
static int peek_anim;
static float peek_k;
static float peek_from;
static u64 peek_anim_at;
static u64 peek_due;                     /* when it slides down; 0: not waiting */
static u64 peek_away;                    /* when it slides up; 0: not waiting */

/* The top of the bar is this many dots above the screen while it slides. */
static i32 peek_offset(void)
{
    return (i32)((1.0f - peek_k) * pts(TITLE_H));
}

/* The slid-down title bar: the front window's frame, at the top, the
 * screen's width, with no info or key bar. */
static struct window peek_frame(void)
{
    struct window t = windows[front];
    t.full_screen = false;
    t.peek_copy = true;
    t.x = t.y = 0;
    t.w = screen.width;
    t.info[0] = t.keys[0] = '\0';
    return t;
}

static void draw_frame(ink_canvas *c, const struct window *w, float ox, float oy, bool is_front);

static void draw_peek(ink_canvas *c, float ox, float oy)
{
    if (peek_k <= 0.0f || front < 0 || !windows[front].full_screen)
        return;
    struct window t = peek_frame();
    t.y = -peek_offset();                /* sliding down from above the screen */
    peeking = true;
    draw_frame(c, &t, ox, oy, true);
    peeking = false;
}

/* The strip the bar slides through. */
static void peek_damage(void)
{
    damage(0, 0, (i32)screen.width, pts(TITLE_H));
}

/* A window closing: its frame shrinks to nothing at its middle, in
 * CLOSE_MS, as a dark rounded box with an edge. Its place in dots. */

static void closing_start(const struct window *w)
{
    if (!desktop || w->desktop_layer || w->full_screen)
        return;
    if (closing)
        damage(closing_x, closing_y, closing_w, closing_h);   /* the last one, gone */
    closing = true;
    opening = false;
    opening_from_switcher = false;
    opening_win = -1;
    closing_x = w->x;
    closing_y = w->y;
    closing_w = frame_w(w);
    closing_h = frame_h(w);
    closing_at = gs_uptime();
}

static void opening_start(int i)
{
    const struct window *w = &windows[i];
    if (!desktop || w->desktop_layer || w->full_screen || w->alert)
        return;
    closing_start(w);
    if (!closing)
        return;
    opening = true;
    opening_win = i;
    opening_from_switcher = false;
}

static void opening_from_switcher_start(int i, i32 x, i32 y, i32 w, i32 h)
{
    struct window *target = &windows[i];
    if (!desktop || target->desktop_layer || target->full_screen || target->alert)
        return;
    closing_start(target);
    if (!closing) return;
    opening = true;
    opening_win = i;
    opening_from_switcher = true;
    opening_x = x; opening_y = y; opening_w = w; opening_h = h;
    closing_at = gs_uptime();
    damage(x, y, w, h);
    damage_window(target);
}

static bool hidden_opening(int i)
{
    return closing && opening && i == opening_win;
}

static void draw_closing(ink_canvas *c, float ox, float oy)
{
    if (!closing)
        return;
    float k = (float)(gs_uptime() - closing_at) / CLOSE_MS;
    if (k >= 1.0f)
        return;
    float e = 1.0f - k * (2.0f - k);     /* quick, then gentle */
    if (opening)
        e = 1.0f - (1.0f - k) * (1.0f - k);   /* growing: quick, then gentle */
    float s = (float)scale();
    float w = closing_w / s * e, h = closing_h / s * e;
    float x = (closing_x + closing_w / 2.0f) / s - w / 2 - ox;
    float y = (closing_y + closing_h / 2.0f) / s - h / 2 - oy;
    if (opening && opening_from_switcher && opening_win >= 0 && windows[opening_win].used) {
        const struct window *target = &windows[opening_win];
        float sx = opening_x / s - ox, sy = opening_y / s - oy;
        float sw = opening_w / s, sh = opening_h / s;
        float tx = target->x / s - ox, ty = target->y / s - oy;
        float tw = frame_w(target) / s, th = frame_h(target) / s;
        x = sx + (tx - sx) * e; y = sy + (ty - sy) * e;
        w = sw + (tw - sw) * e; h = sh + (th - sh) * e;
    }
    if (w < 2 || h < 2)
        return;
    float r = CORNER * e;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    ink_round_rect(c, x, y, w, h, r, TITLE_BAR);
    ring(c, x, y, w, h, r, 1.0f, EDGE);
    if (opening && opening_from_switcher && opening_win >= 0 && k < 0.55f) {
        struct window *target = &windows[opening_win];
        ink_picture *icon = target->switcher_card_icon ? target->switcher_card_icon : target->switcher_icon;
        float side = w < h ? w * 0.52f : h * 0.52f;
        if (icon && side > 8)
            ink_draw_picture(c, icon, x + (w - side) / 2, y + (h - side) / 2,
                             side, side, 1.0f - k / 0.55f);
    }
}

/* A frame of it. */
static void closing_step(void)
{
    if (!closing)
        return;
    if (gs_uptime() - closing_at >= CLOSE_MS) {
        closing = false;
        if (opening && opening_win >= 0 && windows[opening_win].used)
            damage_window(&windows[opening_win]);
        opening = false;
        opening_from_switcher = false;
        opening_win = -1;
    }
    damage(closing_x, closing_y, closing_w, closing_h);
    if (opening_from_switcher && opening_win >= 0 && windows[opening_win].used)
        damage_window(&windows[opening_win]);
}

/* A held box's window drawn again, and the slid-down bar if it shows. */
static void box_damage(int i)
{
    damage_window(&windows[i]);
    if (windows[i].full_screen && peek_k > 0.0f)
        peek_damage();
}

/* Start it down (true) or up (false), from wherever it is now. */
static void peek_go(bool down)
{
    if (down == peek && peek_anim == 0)
        return;
    peek = down;
    peek_from = peek_k;
    peek_anim = down ? 1 : -1;
    peek_anim_at = gs_uptime();
    peek_due = 0;
    peek_away = 0;
    /* The picture has not moved yet. The first animation step damages it;
     * drawing now would waste a full GPU frame before the slide starts. */
}

/* A frame of the slide. */
static void peek_step(void)
{
    if (!peek_anim)
        return;
    u64 dur = peek_anim > 0 ? PEEK_DOWN_MS : PEEK_UP_MS;
    u64 t = gs_uptime() - peek_anim_at;
    if (t >= dur) {
        peek_k = peek_anim > 0 ? 1.0f : 0.0f;
        peek_anim = 0;
    } else {
        float x = (float)t / (float)dur, k;
        if (peek_anim > 0) {
            float e = 1.0f - (1.0f - x) * (1.0f - x);   /* quick, then gentle */
            k = peek_from + (1.0f - peek_from) * e;
        } else {
            k = peek_from * (1.0f - x * x);             /* gentle, then quicker */
        }
        if (k == peek_k)
            return;
        peek_k = k;
    }
    peek_damage();
}

/* Take it away at once (a front-window change, leaving full screen, the
 * screen saver, the end of the desktop). */
static void peek_end(void)
{
    if (peek_k > 0.0f || peek_anim)
        peek_damage();
    peek = false;
    peek_anim = 0;
    peek_k = 0.0f;
    peek_from = 0.0f;
    peek_due = 0;
    peek_away = 0;
}

static int window_at(i32 x, i32 y, int *part)
{
    if (peek_k > 0.0f && front >= 0 && windows[front].full_screen &&
        y >= 0 && y < pts(TITLE_H) - peek_offset()) {
        i32 s = scale(), fw = (i32)screen.width, off = peek_offset();
        i32 by = -off + (i32)(BOX_TOP * s);
        *part = PART_TITLE;                  /* the slid-down title bar: it doesn't move */
        if (y >= by - s && y < by + (i32)(BOX * s) + s) {
            if (x >= (i32)(BOX_IN * s) - s && x < (i32)((BOX_IN + BOX) * s) + s)
                *part = PART_CLOSE;
            else if (x >= fw - (i32)((BOX_IN + BOX) * s) - s && x < fw - (i32)(BOX_IN * s) + s)
                *part = PART_FULL;
        }
        return front;
    }
    sync_guests();
    for (int k = order_count - 1; k >= 0; k--) {
        const struct window *w = &windows[order[k]];
        if (w->tucked)
            continue;
        if (x < w->x || y < w->y || x >= w->x + frame_w(w) || y >= w->y + frame_h(w))
            continue;
        i32 s = scale();
        i32 by = w->y + (i32)(BOX_TOP * s);
        if (w->hosted) {
            *part = PART_INSIDE;             /* all inside: no frame, no grip */
        } else if (resizable(w) && !w->full_screen &&
            x >= w->x + frame_w(w) - pts(GRIP) && y >= w->y + frame_h(w) - pts(GRIP)) {
            *part = PART_GRIP;               /* over the inside's corner, or the key bar's end */
        } else if (y < w->y + title_h(w) + info_h(w)) {
            *part = PART_TITLE;              /* the info bar drags too */
            if (y >= by - s && y < by + (i32)(BOX * s) + s) {
                if (x >= w->x + (i32)(BOX_IN * s) - s && x < w->x + (i32)((BOX_IN + BOX) * s) + s)
                    *part = PART_CLOSE;
                else if (resizable(w) && x >= w->x + frame_w(w) - (i32)((BOX_IN + BOX) * s) - s &&
                         x < w->x + frame_w(w) - (i32)(BOX_IN * s) + s)
                    *part = PART_TUCK;
                else if (resizable(w) && x >= w->x + frame_w(w) - (i32)((BOX_IN + 2 * BOX + BOX_GAP) * s) - s &&
                         x < w->x + frame_w(w) - (i32)((BOX_IN + BOX + BOX_GAP) * s) + s)
                    *part = PART_FULL;
            }
        } else if (y >= inside_y(w) + (i32)w->h) {
            *part = PART_TITLE;              /* the key bar: drags, as the title does */
        } else {
            *part = PART_INSIDE;
        }
        return order[k];
    }
    *part = PART_NONE;
    return -1;
}

/* ---- Resizing (windowserver.h, "Resizing"; questions 38 to 40) ---- */

/* One side: `want` points rounded to base + whole steps, within the
 * smallest and largest (in points). */
static i32 snap_side(i32 want, u32 step, u32 base, i32 least, i32 most)
{
    i32 lo = least <= (i32)base ? 0 : (least - (i32)base + (i32)step - 1) / (i32)step;
    i32 hi = most <= (i32)base ? 0 : (most - (i32)base) / (i32)step;
    if (hi < lo)
        hi = lo;                             /* the smallest wins over the room there is */
    i32 n = want <= (i32)base ? 0 : (want - (i32)base + (i32)step / 2) / (i32)step;
    if (n < lo) n = lo;
    if (n > hi) n = hi;
    return (i32)base + n * (i32)step;
}

/* The inside's size for a wanted one (in dots), following the window's
 * rules and keeping the frame on the screen: within the room to the
 * screen's right and bottom edges from where it is, or, with `anywhere`,
 * the room the whole screen below the menu bar has (a size from
 * Windows.ini, which then slides the window back on). */
static void snap(const struct window *w, i32 want_w, i32 want_h, u32 *out_w, u32 *out_h, bool anywhere)
{
    const struct ws_size_rules *r = &w->rules;
    i32 s = scale();
    i32 least_w = r->min_w ? (i32)r->min_w : (i32)(r->base_w + r->step_w);
    i32 least_h = r->min_h ? (i32)r->min_h : (i32)(r->base_h + r->step_h);
    if (least_w < MIN_INSIDE_W)
        least_w = MIN_INSIDE_W;
    /* The room to the screen's right and bottom edges. */
    i32 room_w = ((i32)screen.width - (anywhere ? 0 : w->x)) / s;
    i32 room_h = ((i32)screen.height - keys_h(w) -
                  (anywhere ? pts(BAR_H) + title_h(w) + info_h(w) : inside_y(w))) / s;
    i32 most_w = r->max_w && (i32)r->max_w < room_w ? (i32)r->max_w : room_w;
    i32 most_h = r->max_h && (i32)r->max_h < room_h ? (i32)r->max_h : room_h;
    *out_w = (u32)(snap_side(want_w / s, r->step_w, r->base_w, least_w, most_w) * s);
    *out_h = (u32)(snap_side(want_h / s, r->step_h, r->base_h, least_h, most_h) * s);
}

/* The inside becomes `nw` by `nh` dots: the frame follows at once, and the
 * program is told so it can draw at the new size. */
static void set_size(struct window *w, u32 nw, u32 nh)
{
    if (nw == w->w && nh == w->h)
        return;
    damage_window(w);
    w->w = nw;
    w->h = nh;
    damage_window(w);
    tell(w, WS_RESIZED, 0, (i32)nw, (i32)nh, NULL, 0);
}

/* Moves the frame to (x, y) and makes the inside `nw` by `nh` dots, kept
 * on the screen. */
static void move_and_size(struct window *w, i32 x, i32 y, u32 nw, u32 nh)
{
    damage_window(w);
    w->x = x;
    w->y = y;
    set_size(w, nw, nh);
    keep_on_screen(w, &w->x, &w->y, true);
    damage_window(w);
}

/* The green tuck box, or the Window menu's Tuck Away, tucks this window
 * away into the switcher. */
static void tuck(struct window *w)
{
    if (!w || w->modal || w->alert || w->full_screen || w->desktop_layer)
        return;
    damage_window(w);
    w->tucked = true;
    update_tuck_hint(w->task);
    w->tucking = true;
    w->tuck_at = gs_uptime();
    w->tuck_x = w->x;
    w->tuck_y = w->y;
    w->tuck_w = frame_w(w);
    w->tuck_h = frame_h(w);
    remember(w);
    switcher_reveal();
    if (front >= 0 && &windows[front] == w) {
        tell(w, WS_BACK, 0, 0, 0, NULL, 0);
        front = -1;
        for (int k = order_count - 1; k >= 0; k--)
            if (windows[order[k]].used && !windows[order[k]].tucked && !windows[order[k]].desktop_layer) {
                set_front(order[k]);
                break;
            }
    }
    damage(0, 0, (i32)screen.width, (i32)screen.height);
}

static bool same_switcher_app(int a, int b)
{
    static const u8 none[16];
    bool az = memcmp(windows[a].app_id, none, sizeof(none)) == 0;
    bool bz = memcmp(windows[b].app_id, none, sizeof(none)) == 0;
    if (!az && !bz) return memcmp(windows[a].app_id, windows[b].app_id, sizeof(none)) == 0;
    return az && bz && windows[a].task == windows[b].task;
}

static int switcher_groups(int reps[MAX_WINDOWS], int counts[MAX_WINDOWS])
{
    int groups = 0;
    for (int k = 0; k < order_count; k++) {
        int i = order[k];
        if (!windows[i].used || windows[i].desktop_layer || windows[i].alert) continue;
        int g = 0;
        while (g < groups && !same_switcher_app(reps[g], i)) g++;
        if (g == groups) {
            reps[groups] = i;
            counts[groups] = 0;
            groups++;
        }
        counts[g]++;
    }
    return groups;
}

static int switcher_group_members(int rep, int members[MAX_WINDOWS])
{
    int count = 0;
    for (int k = order_count - 1; k >= 0; k--) {
        int i = order[k];
        if (windows[i].used && !windows[i].desktop_layer && !windows[i].alert && same_switcher_app(rep, i))
            members[count++] = i;
    }
    return count;
}

static bool switcher_icon_rect(int target, i32 *x, i32 *y, i32 *w, i32 *h)
{
    int reps[MAX_WINDOWS], counts[MAX_WINDOWS], groups = switcher_groups(reps, counts), position = -1;
    for (int g = 0; g < groups; g++)
        if (same_switcher_app(reps[g], target)) { position = g; break; }
    if (position < 0 || !groups) return false;
    *w = *h = pts(48);
    int gap = pts(10), total = groups * *w + (groups - 1) * gap;
    *x = ((i32)screen.width - total) / 2 + position * (*w + gap);
    *y = (i32)screen.height - pts(62);
    return true;
}

static int switcher_group_at(i32 x, i32 y)
{
    if (!switcher_visible) return -1;
    int reps[MAX_WINDOWS], counts[MAX_WINDOWS], groups = switcher_groups(reps, counts);
    if (!groups) return -1;
    int size = pts(48), gap = pts(10), width = groups * size + (groups - 1) * gap;
    int left = ((i32)screen.width - width) / 2;
    i32 top = (i32)screen.height - pts(62) + (i32)((1.0f - switcher_progress) * pts(20));
    for (int g = 0; g < groups; g++) {
        int ix = left + g * (size + gap);
        if (x >= ix && x < ix + size && y >= top && y < top + size) return reps[g];
    }
    return -1;
}

static bool switcher_preview_rect(int rep, int slot, i32 *x, i32 *y, i32 *w, i32 *h)
{
    i32 ix, iy, iw, ih;
    int members[MAX_WINDOWS], count = switcher_group_members(rep, members);
    if (slot < 0 || slot >= count || !switcher_icon_rect(rep, &ix, &iy, &iw, &ih)) return false;
    *w = pts(108); *h = pts(76);
    int gap = pts(8), total = count * *w + (count - 1) * gap;
    int sw = (i32)screen.width;
    int left = ix + iw / 2 - total / 2;
    if (left < pts(8)) left = pts(8);
    if (left + total > sw - pts(8)) left = sw - pts(8) - total;
    *x = left + slot * (*w + gap);
    *y = iy - *h;
    return true;
}

static bool switcher_fan_contains(int rep, i32 x, i32 y)
{
    i32 px, py, pw, ph;
    int members[MAX_WINDOWS];
    int count = switcher_group_members(rep, members);
    if (count < 2 || !switcher_preview_rect(rep, 0, &px, &py, &pw, &ph)) return false;
    i32 lx = px, rx = px + count * pw + (count - 1) * pts(8);
    i32 bottom = (i32)screen.height - pts(62) + pts(48);
    return x >= lx && x < rx && y >= py && y < bottom;
}

static int switcher_preview_at(i32 x, i32 y)
{
    if (switcher_expanded < 0) return -1;
    int members[MAX_WINDOWS], count = switcher_group_members(switcher_expanded, members);
    for (int slot = 0; slot < count; slot++) {
        i32 px, py, pw, ph;
        if (switcher_preview_rect(switcher_expanded, slot, &px, &py, &pw, &ph) &&
            x >= px && x < px + pw && y >= py && y < py + ph)
            return members[slot];
    }
    return -1;
}

static int switcher_window_at(i32 x, i32 y)
{
    if (!switcher_visible) return -1;
    int preview = switcher_preview_at(x, y);
    if (preview >= 0) return preview;
    int group = switcher_group_at(x, y);
    if (group >= 0) {
        int members[MAX_WINDOWS];
        return switcher_group_members(group, members) ? members[0] : -1;
    }
    if (switcher_expanded >= 0 && switcher_fan_contains(switcher_expanded, x, y)) {
        int members[MAX_WINDOWS];
        return switcher_group_members(switcher_expanded, members) ? members[0] : -1;
    }
    return -1;
}

static bool switcher_restore_rect(int i, i32 *x, i32 *y, i32 *w, i32 *h)
{
    int hovered = switcher_preview_at((i32)at_x, (i32)at_y);
    if (hovered == i && switcher_expanded >= 0) {
        int members[MAX_WINDOWS], count = switcher_group_members(switcher_expanded, members);
        for (int slot = 0; slot < count; slot++)
            if (members[slot] == i)
                return switcher_preview_rect(switcher_expanded, slot, x, y, w, h);
    }
    return switcher_icon_rect(i, x, y, w, h);
}

static bool switcher_pointer_inside(void)
{
    if (switcher_group_at((i32)at_x, (i32)at_y) >= 0) return true;
    return switcher_expanded >= 0 && switcher_fan_contains(switcher_expanded, (i32)at_x, (i32)at_y);
}

static void switcher_update_hover(void)
{
    int old_hover = switcher_hover, old_expanded = switcher_expanded;
    int group = switcher_group_at((i32)at_x, (i32)at_y);
    if (group >= 0) {
        int members[MAX_WINDOWS], count = switcher_group_members(group, members);
        switcher_expanded = count > 1 ? group : -1;
        switcher_hover = count ? members[0] : -1;
    } else if (switcher_expanded >= 0 && switcher_fan_contains(switcher_expanded, (i32)at_x, (i32)at_y)) {
        int preview = switcher_preview_at((i32)at_x, (i32)at_y), members[MAX_WINDOWS];
        int count = switcher_group_members(switcher_expanded, members);
        switcher_hover = preview >= 0 ? preview : count ? members[0] : -1;
    } else {
        switcher_expanded = -1;
        switcher_hover = -1;
    }
    if (old_hover != switcher_hover || old_expanded != switcher_expanded)
        damage(0, (i32)screen.height - pts(190), (i32)screen.width, pts(190));
}

static void draw_tucking(ink_canvas *c, float ox, float oy)
{
    if (!c || !scale()) return;
    const float s = (float)scale();
    for (int i = 0; i < MAX_WINDOWS; i++) {
        struct window *w = &windows[i];
        if (!w->used || !w->tucking) continue;
        i32 tx, ty, tw, th;
        if (!switcher_icon_rect(i, &tx, &ty, &tw, &th)) continue;
        u64 elapsed = gs_uptime() - w->tuck_at;
        float t = elapsed >= SWITCHER_MS ? 1.0f : (float)elapsed / SWITCHER_MS;
        float e = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        float x = (w->tuck_x + (tx - w->tuck_x) * e) / s - ox;
        float y = (w->tuck_y + (ty - w->tuck_y) * e) / s - oy;
        float fw = (w->tuck_w + (tw - w->tuck_w) * e) / s;
        float fh = (w->tuck_h + (th - w->tuck_h) * e) / s;
        if (fw < 2 || fh < 2) continue;
        float radius = 3 + 8 * e;
        if (radius > fw / 2) radius = fw / 2;
        if (radius > fh / 2) radius = fh / 2;
        ink_round_rect(c, x, y, fw, fh, radius, PANEL);
        float title_h = fh < 20 ? fh : 20;
        ink_round_rect(c, x, y, fw, title_h, radius, TITLE_BAR);
        if (fw > 70 && fh > 24 && font)
            ink_text(c, font, SMALL, x + 12, y + middle(title_h, SMALL),
                     w->switcher_name[0] ? w->switcher_name : w->title, TEXT);
        ink_picture *icon = w->switcher_card_icon ? w->switcher_card_icon : w->switcher_icon;
        if (icon && fw > 18 && fh > title_h + 8) {
            float side = fw < fh - title_h ? fw - 8 : fh - title_h - 8;
            if (side > 0)
                ink_draw_picture(c, icon, x + (fw - side) / 2,
                                 y + title_h + (fh - title_h - side) / 2,
                                 side, side, e);
        }
        ring(c, x, y, fw, fh, radius, 1.0f, EDGE);
    }
}

static void draw_switcher(ink_canvas *c, float ox, float oy)
{
    if (!switcher_visible) return;
    float progress = switcher_progress;
    int reps[MAX_WINDOWS], counts[MAX_WINDOWS];
    int groups = switcher_groups(reps, counts);
    if (!groups) return;
    float size = 48, gap = 10, width = groups * size + (groups - 1) * gap;
    float sw = (float)screen.width / scale(), sh = (float)screen.height / scale();
    float left = (sw - width) / 2, top = sh - 62 + (1.0f - progress) * 20.0f;
    u32 glass = (u32)(0x66 * progress) << 24 | (u32)(0xd0 * progress) << 16 |
                (u32)(0xe0 * progress) << 8 | (u32)(0xf0 * progress);
    ink_round_rect(c, left - 10 - ox, top - 7 - oy, width + 20, 58, 19, glass);
    for (int g = 0; g < groups; g++) {
        int members[MAX_WINDOWS], member_count = switcher_group_members(reps[g], members);
        if (!member_count) continue;
        struct window *w = &windows[members[0]];
        float x = left + g * (size + gap);
        bool running = false;
        for (int m = 0; m < member_count; m++)
            if (!windows[members[m]].tucked) running = true;
        u32 tile = running ? 0xe0647188 : 0xd9424b61;
        u32 a = (tile >> 24) * progress, r = ((tile >> 16) & 255) * progress;
        u32 green = ((tile >> 8) & 255) * progress, b = (tile & 255) * progress;
        /* Offset backplates make multiple windows from one app read as a stack. */
        if (member_count > 1) {
            ink_round_rect(c, x + 4 - ox, top - 4 - oy, size - 8, size - 8, 10,
                           0x9e465469 & ((u32)(255 * progress) << 24 | 0x00ffffff));
            ink_round_rect(c, x + 2 - ox, top - 2 - oy, size - 4, size - 4, 11,
                           0xb858687b & ((u32)(255 * progress) << 24 | 0x00ffffff));
        }
        ink_round_rect(c, x - ox, top - oy, size, size, 12, a << 24 | r << 16 | green << 8 | b);
        ink_picture *icon = member_count == 1 && w->switcher_card_icon
                          ? w->switcher_card_icon : w->switcher_icon;
        if (icon)
            ink_draw_picture(c, icon, x + 4 - ox, top + 4 - oy, size - 8, size - 8, progress);
        else {
            char glyph[2] = { w->program[0] ? w->program[0] : (w->title[0] ? w->title[0] : '?'), 0 };
            if (font) ink_text(c, font, 22, x + 16 - ox, top + 31 - oy, glyph, WHITE);
        }
        if (running) ink_circle(c, x + size / 2 - ox, top + 53 - oy, 2,
                                INK_HEX(0xffffff) & ((u32)(255 * progress) << 24 | 0x00ffffff));
        if (member_count > 1 && font) {
            char badge[8];
            snprintf(badge, sizeof(badge), "%d", member_count);
            float bw = ink_text_width(font, SWITCHER_TINY, badge) + 9;
            float bx = x + size - bw + 2, by = top - 3;
            ink_round_rect(c, bx - ox, by - oy, bw, 15, 7,
                           0xe52b3444 & ((u32)(255 * progress) << 24 | 0x00ffffff));
            ink_text(c, font, SWITCHER_TINY, bx + 4 - ox, by + middle(15, SWITCHER_TINY) - oy, badge, WHITE);
        }
    }

    /* Hovering a stack fans its windows into separate clickable cards. */
    if (switcher_expanded >= 0) {
        int members[MAX_WINDOWS], member_count = switcher_group_members(switcher_expanded, members);
        for (int slot = 0; slot < member_count; slot++) {
            i32 px, py, pw, ph;
            if (!switcher_preview_rect(switcher_expanded, slot, &px, &py, &pw, &ph)) continue;
            struct window *w = &windows[members[slot]];
            float x = (float)px / scale(), y = (float)py / scale();
            float cw = (float)pw / scale(), ch = (float)ph / scale();
            bool selected = members[slot] == switcher_hover;
            ink_round_rect(c, x - ox, y - oy, cw, ch, 10,
                           selected ? 0xf1e8edf4 : 0xe5dce3ed);
            ink_round_rect(c, x + 2 - ox, y + 2 - oy, cw - 4, 21, 8, INK_HEX(0x303744));
            if (font) {
                const char *source = w->title[0] ? w->title : w->switcher_name;
                char title[64];
                strlcpy(title, source, sizeof(title));
                float maxw = cw - 14;
                while (title[0] && ink_text_width(font, SMALL, title) > maxw)
                    title[strlen(title) - 1] = '\0';
                /* middle() takes an absolute centre coordinate. Keep the
                 * baseline inside the card's 21-point title strip. */
                ink_text(c, font, SMALL, x + 7 - ox, middle(y + 12.5f, SMALL) - oy,
                         title, INK_HEX(0xffffff));
            }
            float side = ch - 31;
            if (side > cw - 12) side = cw - 12;
            ink_picture *icon = w->switcher_card_icon ? w->switcher_card_icon : w->switcher_icon;
            if (icon && side > 0)
                ink_draw_picture(c, icon, x + (cw - side) / 2 - ox,
                                 y + 25 + (ch - 25 - side) / 2 - oy, side, side, 1.0f);
            ring(c, x - ox, y - oy, cw, ch, 10, selected ? 2.0f : 1.0f,
                 selected ? INK_HEX(0xffffff) : EDGE);
        }
    }

    int hovered = switcher_hover;
    if (hovered >= 0 && switcher_expanded < 0 && font) {
        const struct window *w = &windows[hovered];
        const char *name = (w->switcher_card_icon || !w->switcher_name[0]) && w->title[0]
                         ? w->title : w->switcher_name;
        float label_w = ink_text_width(font, SMALL, name) + 18;
        i32 ix, iy, iw, ih;
        if (switcher_icon_rect(hovered, &ix, &iy, &iw, &ih)) {
            float lx = (ix + iw / 2.0f) / (float)scale() - label_w / 2;
            if (lx < 8) lx = 8;
            if (lx + label_w > sw - 8) lx = sw - 8 - label_w;
            float ly = (iy / (float)scale()) - 32 + (1.0f - progress) * 20;
            if (ly < 6) ly = 6;
            ink_round_rect(c, lx - ox, ly - oy, label_w, 24, 7, PANEL);
            ink_text(c, font, SMALL, lx + 9 - ox, ly + middle(24, SMALL) - oy, name, TEXT);
        }
    }
}

static void switcher_step(void)
{
    if (!switcher_animating) return;
    u64 elapsed = gs_uptime() - switcher_anim_at;
    float t = elapsed >= SWITCHER_MS ? 1.0f : (float)elapsed / SWITCHER_MS;
    float eased = t * t * (3.0f - 2.0f * t);
    switcher_progress = switcher_from + ((switcher_target ? 1.0f : 0.0f) - switcher_from) * eased;
    damage(0, (i32)screen.height - pts(76), (i32)screen.width, pts(76));
    if (t >= 1.0f) {
        switcher_animating = false;
        if (!switcher_target) switcher_visible = false;
    }
}

static void switcher_reveal(void)
{
    u64 now = gs_uptime();
    switcher_hold_until = now + SWITCHER_MS + 900;
    switcher_visible = true;
    if (switcher_target) return;
    switcher_from = switcher_progress;
    switcher_target = true;
    switcher_animating = true;
    switcher_anim_at = now;
    switcher_step();
}

static bool tuck_animating(void)
{
    for (int i = 0; i < MAX_WINDOWS; i++)
        if (windows[i].used && windows[i].tucking) return true;
    return false;
}

static void tuck_step(void)
{
    bool any = false;
    u64 now = gs_uptime();
    for (int i = 0; i < MAX_WINDOWS; i++) {
        struct window *w = &windows[i];
        if (!w->used || !w->tucking) continue;
        any = true;
        if (now - w->tuck_at >= SWITCHER_MS) w->tucking = false;
    }
    if (any) damage(0, 0, (i32)screen.width, (i32)screen.height);
}

/* The full-screen box, the system key and Return, or the program
 * (questions 108 to 112): the whole screen, menu bar and all, no frame;
 * back again where it was, at the size it was. */
static void full_screen(struct window *w, bool on)
{
    if (on == w->full_screen || (on && (!resizable(w) || w->modal || w->alert || w->desktop_layer)))
        return;
    damage_window(w);
    damage(0, 0, (i32)screen.width, pts(TITLE_H) > pts(BAR_H) ? pts(TITLE_H) : pts(BAR_H));
    if (on) {
        w->full_x = w->x;
        w->full_y = w->y;
        w->full_w = w->w;
        w->full_h = w->h;
        w->full_screen = true;
        w->x = w->y = 0;
        set_size(w, screen.width, screen.height);
    } else {
        w->full_screen = false;
        if (&windows[front] == w)
            peek_end();
        move_and_size(w, w->full_x, w->full_y, w->full_w, w->full_h);
    }
    damage_window(w);
    tell(w, WS_FULL_SCREEN, on ? 1 : 0, 0, 0, NULL, 0);
    peek_check();                        /* full screen now: arm if the pointer is at the top */
}

static void set_rules(const struct gs_message *msg, const struct ws_size_rules *r)
{
    int i = find_window(msg->from_task, r->window);
    if (i < 0 || windows[i].desktop_layer)
        return;
    struct window *w = &windows[i];
    i32 sw = (i32)screen.width / scale(), sh = (i32)screen.height / scale();
    bool was = resizable(w);
    w->rules = *r;
    if (w->alert || r->step_w == 0 || r->step_h == 0 || (i32)r->step_w > sw || (i32)r->step_h > sh ||
        (i32)r->base_w > sw || (i32)r->base_h > sh)
        memset(&w->rules, 0, sizeof(w->rules));   /* an alert, or nonsense: a fixed size */
    if (was != resizable(w) && w->shown >= 0)
        damage_window(w);                         /* the grip and tuck box come or go */
    if (resizable(w) && w->restore_w >= 0 && w->restore_h >= 0) {
        /* Its first rules: the size it was left at (Windows.ini). */
        u32 nw, nh;
        snap(w, (i32)(w->rules.base_w + (u32)w->restore_w * w->rules.step_w) * scale(),
             (i32)(w->rules.base_h + (u32)w->restore_h * w->rules.step_h) * scale(), &nw, &nh, true);
        move_and_size(w, w->restore_x, w->restore_y, nw, nh);
    }
    if (resizable(w) && w->restore_full)
        full_screen(w, true);                     /* it was left full-screen (Windows.ini) */
    w->restore_w = w->restore_h = -1;            /* only ever the first rules */
    w->restore_full = false;
}


static void tell_login(u32 kind)
{
    struct login_message m;
    memset(&m, 0, sizeof(m));
    m.kind = kind;
    gs_box_post(LOGIN_BOX, &m, sizeof(m));
}

/* The app in front, for About <App Name>: its package, found from its
 * task's app id when the badge menu opens (front_app_check). */
static int  front_app_task = -1;
static char front_app_path[GSNAMES_PATH_MAX];
static char front_app_item[80];          /* "About Beagle", or "" for none */

static void front_app_check(void)
{
    int task = front >= 0 && windows[front].used ? windows[front].task : -1;
    if (task == front_app_task)
        return;
    front_app_task = task;
    front_app_item[0] = front_app_path[0] = '\0';
    if (task < 0)
        return;
    static struct gs_task_info list[64];
    int n = gs_tasks(list, 64);
    for (int i = 0; i < n; i++) {
        if (list[i].id != task)
            continue;
        if (list[i].is_program &&
            gs_app_find_id(list[i].app, front_app_path, sizeof(front_app_path)) == GS_OK) {
            static struct gs_app_about about;
            gs_app_about(front_app_path, &about);
            snprintf(front_app_item, sizeof(front_app_item), "About %s", about.name);
        }
        break;
    }
}

/* The badge menu's items. */
static const char *badge_name(int i)
{
    switch (i) {
    case BADGE_ABOUT:     return "About GS/OS 64";
    case BADGE_ABOUT_APP: return front_app_item[0] ? front_app_item : NULL;
    case BADGE_SWITCH:    return person.cli ? "Switch to Desktop" : "Switch to CLI";
    case BADGE_LOG_OUT:   return "Log Out";
    case BADGE_RESTART:   return "Restart";
    case BADGE_SHUT_DOWN: return "Shut Down";
    default:              return "-";
    }
}

static void badge_choose(int shown)
{
    int item = -1;                       /* the shown row back to its BADGE_ */
    for (int i = 0, row = 0; i < BADGE_ITEMS && item < 0; i++)
        if (badge_name(i) && row++ == shown)
            item = i;
    if (item == BADGE_ABOUT_APP) {
        struct login_run l;
        memset(&l, 0, sizeof(l));
        l.kind = LOGIN_ABOUT_APP;
        strlcpy(l.path, front_app_path, sizeof(l.path));
        gs_box_post(LOGIN_BOX, &l, sizeof(l));
    } else if (item == BADGE_ABOUT)
        tell_login(LOGIN_ABOUT);
    else if (item == BADGE_SWITCH)
        tell_login(person.cli ? LOGIN_SWITCH_DESKTOP : LOGIN_SWITCH_CLI);
    else if (item == BADGE_LOG_OUT)
        tell_login(LOGIN_LOG_OUT);
    else if (item == BADGE_RESTART)
        tell_login(LOGIN_RESTART);
    else if (item == BADGE_SHUT_DOWN)
        tell_login(LOGIN_SHUT_DOWN);
}

static void close_menus(void)
{
    if (open_menu < 0)
        return;
    damage_open();
    damage(0, 0, (i32)screen.width, pts(BAR_H));   /* over a full-screen window, the bar goes */
    open_menu = open_item = open_owner = -1;
    peek_check();                        /* the pointer may still be at the top */
}

/* Opens menu m (0: the badge's); from the keyboard, its first item is
 * highlighted. */
static void open_at(int m, bool keyboard)
{
    peek_end();                          /* a menu takes the top edge: the bar goes at once */
    damage_open();
    bool greyed;
    open_menu = m;
    if (m == 0)
        front_app_check();
    open_owner = m > 0 ? bar_window(&greyed) : -1;
    open_top = 0;
    open_item = keyboard ? step_item(m, -1, 1) : -1;
    damage_open();
}

/* From the keyboard: the first of the front window's menus, or the
 * badge's if it has none. */
static void open_bar(void)
{
    open_at(menu_count() > 0 ? 1 : 0, true);
}

/* The highlighted item is chosen: the badge's own, or a WS_MENU for the
 * window whose menus they are. Nothing happens on a greyed item. */
static void choose_item(void)
{
    static struct item items[WS_MENU_ITEMS_MAX];
    int m = open_menu, i = open_item, owner = open_owner;
    int n = m >= 0 ? get_items(m, items) : 0;
    if (i < 0 || i >= n || !selectable(&items[i]))
        return;
    close_menus();
    if (m == 0) {
        badge_choose(i);
        return;
    }
    if (m == CONTEXT_MENU) {
        if (owner >= 0 && windows[owner].used)
            tell(&windows[owner], WS_MENU, WS_CONTEXT_MENU, i, (i32)context_number, NULL, 0);
        return;
    }
    bool greyed;
    int w = bar_window(&greyed);
    if (w < 0 || w != owner || greyed)
        return;
    tell(&windows[w], WS_MENU, (u16)(m - 1), i, (i32)windows[w].bar->number, NULL, 0);
}

/* The menu whose title is at (x, y) on the bar (0: the badge), or -1. */
static int title_hit(i32 x, i32 y)
{
    if (y < 0 || y >= pts(BAR_H) || bar_hidden())
        return -1;
    float px = (float)x / scale();
    if (px < BADGE_X + 14)
        return 0;
    for (int m = 1; m <= menu_count(); m++) {
        float tx, tw;
        if (!title_at(m, &tx, &tw))
            break;
        if (px >= tx && px < tx + tw)
            return m;
    }
    return -1;
}

/* The item of the open menu at (x, y), as last drawn; -2 on the menu but
 * not on an item (an edge, a "more" row); -1 off it. */
static int item_hit(i32 x, i32 y)
{
    if (!drawn)
        return -1;
    float px = (float)x / scale(), py = (float)y / scale();
    if (px < drawn_x || px >= drawn_x + drawn_w || py < drawn_y || py >= drawn_y + drawn_h)
        return -1;
    if (px < drawn_x + 5 || px >= drawn_x + drawn_w - 5)
        return -2;
    static struct item items[WS_MENU_ITEMS_MAX];
    int n = get_items(open_menu, items);
    if (n != drawn_n)
        return -2;
    for (int i = 0; i < n; i++)
        if (drawn_ys[i] >= 0 && py >= drawn_ys[i] && py < drawn_ys[i] + item_h(&items[i]))
            return items[i].flags & WS_ITEM_SEPARATOR ? -2 : i;
    return -2;
}

/* ---- Menu descriptions from programs ---- */

/* Does the word at `at` end (a 0 byte) within the copy, and within
 * WS_MENU_TEXT_MAX? */
static bool word_ends(const u8 *data, u64 at, u64 bytes)
{
    for (u64 k = 0; k < WS_MENU_TEXT_MAX && at + k < bytes; k++)
        if (data[at + k] == 0)
            return true;
    return false;
}

/* A checked copy of a description: every place inside it, every word
 * ending within it and short enough. NULL if anything is wrong. */
static struct bar *read_bar(const u8 *p, u64 have)
{
    struct ws_menus_head head;
    if (have < sizeof(head))
        return NULL;
    memcpy(&head, p, sizeof(head));
    if (head.magic != WS_MENUS_MAGIC || head.bytes > have || head.bytes > WS_MENUS_BYTES_MAX ||
        head.menus == 0 || head.menus > WS_MENUS_MAX || head.items > WS_MENUS_MAX * WS_MENU_ITEMS_MAX)
        return NULL;
    u64 words = sizeof(head) + (u64)head.menus * sizeof(struct ws_menu_entry) +
                (u64)head.items * sizeof(struct ws_menu_entry_item);
    if (words > head.bytes)
        return NULL;
    struct bar *b = calloc(1, sizeof(*b));
    u8 *data = malloc(head.bytes);
    if (!b || !data) {
        free(b);
        free(data);
        return NULL;
    }
    memcpy(data, p, head.bytes);         /* check the copy: the program can't change it now */
    b->data = data;
    b->nmenus = (int)head.menus;
    b->nitems = (int)head.items;
    b->menus = (struct ws_menu_entry *)(data + sizeof(head));
    b->items = (struct ws_menu_entry_item *)(b->menus + head.menus);
    #define WORD_OK(at) ((at) >= words && (at) < head.bytes && word_ends(data, at, head.bytes))
    for (int m = 0; m < b->nmenus; m++) {
        struct ws_menu_entry *e = &b->menus[m];
        if (!WORD_OK(e->title) || e->count > WS_MENU_ITEMS_MAX || (u64)e->first + e->count > head.items)
            goto bad;
    }
    for (int i = 0; i < b->nitems; i++) {
        struct ws_menu_entry_item *it = &b->items[i];
        if (!WORD_OK(it->text))
            goto bad;
        if (it->shortcut < 'A' || it->shortcut > 'Z')
            it->shortcut = 0;
        it->flags &= WS_ITEM_DISABLED | WS_ITEM_TICKED | WS_ITEM_SEPARATOR;
    }
    #undef WORD_OK
    return b;
bad:
    free_bar(b);
    return NULL;
}

static bool share_in_use(int share);

static void set_menus(const struct gs_message *msg, const struct ws_menus *m)
{
    int i = find_window(msg->from_task, m->window);
    struct bar *b = NULL;
    if (m->share > 0) {
        /* Never a share we already hold for a window's picture: dropping
         * it would take the picture away. */
        if (share_in_use(m->share))
            return;
        struct gs_share_info info;
        if (gs_share_open(m->share, &info) != GS_OK)
            return;
        if (i >= 0)
            b = read_bar((const u8 *)info.address, info.bytes);
        gs_share_drop(m->share);
        if (!b)
            return;                      /* a bad description: keep the old one */
        b->number = m->number;
    }
    if (i < 0) {
        free_bar(b);
        return;
    }
    bool open_here = open_owner == i && open_menu != CONTEXT_MENU;
    if (open_here)
        damage_open();
    free_bar(windows[i].bar);
    windows[i].bar = b;
    if (open_here) {
        /* Still open if its menu is still there. */
        if (!b || open_menu > b->nmenus) {
            open_menu = open_item = open_owner = -1;
        } else {
            static struct item items[WS_MENU_ITEMS_MAX];
            int n = get_items(open_menu, items);
            if (open_item >= n || (open_item >= 0 && !selectable(&items[open_item])))
                open_item = -1;
        }
    }
    damage_open();
}

/* A program's answer to a right click: its menu, at the click. Only the
 * window told of the last right click may open one, once. */
static void open_context(const struct gs_message *msg, const struct ws_context_menu *c)
{
    int i = find_window(msg->from_task, c->window);
    if (i < 0 || i != right_window)
        return;
    right_window = -1;
    close_menus();
    memcpy(context_names, c->names, sizeof(context_names));
    context_names[sizeof(context_names) - 1] = 0;
    context_n = 0;
    char *s = context_names;
    while (*s && context_n < WS_CONTEXT_ITEMS_MAX) {
        char *bar = s;
        while (*bar && *bar != '|')
            bar++;
        bool more = *bar == '|';
        *bar = 0;
        bool line = !strcmp(s, "-");
        context_text[context_n] = line ? "" : s;
        context_flags[context_n] = line ? WS_ITEM_SEPARATOR
                                        : (c->disabled >> context_n) & 1 ? WS_ITEM_DISABLED : 0;
        context_n++;
        if (!more)
            break;
        s = bar + 1;
    }
    if (!context_n)
        return;
    context_number = c->number;
    context_x = (float)right_x / scale();
    context_y = (float)right_y / scale();
    open_menu = CONTEXT_MENU;
    open_owner = i;
    open_item = -1;
    open_top = 0;
    damage_open();
}

static void set_menu_item(const struct gs_message *msg, const struct ws_menu_item_flags *f)
{
    int i = find_window(msg->from_task, f->window);
    if (i < 0 || !windows[i].bar || f->menu >= (u32)windows[i].bar->nmenus)
        return;
    struct bar *b = windows[i].bar;
    if (f->item >= b->menus[f->menu].count)
        return;
    struct ws_menu_entry_item *it = &b->items[b->menus[f->menu].first + f->item];
    it->flags = (u8)((it->flags & WS_ITEM_SEPARATOR) | (f->flags & (WS_ITEM_DISABLED | WS_ITEM_TICKED)));
    if (open_owner == i && open_menu == (int)f->menu + 1) {
        if (open_item == (int)f->item && !selectable(&(struct item){ "", 0, it->flags }))
            open_item = -1;
        damage_open();
    }
}

/* ---- Drag and drop (windowserver.h, "Drag and drop"; questions 58 to 62) ---- */

#define SLIDE_MS       200               /* a drag nobody took slides back this long */
#define SLIDE_EVERY_MS 16

static struct {
    bool on;                             /* a drag is on */
    bool sliding;                        /* it ended with nothing taken: the picture slides back */
    int  from;                           /* the window it started from */
    u16  number;                         /* this drag's, counted */
    int  share;                          /* the program's share, open while the picture shows */
    const u8 *base;
    u32  list;                           /* the bytes before the picture: what's dropped */
    const u32 *pic;
    i32  w, h, hot_x, hot_y;             /* the picture, in dots */
    i32  x, y;                           /* where its top left is drawn */
    i32  home_x, home_y;                 /* where it started */
    i32  slide_x, slide_y;               /* where the slide back started */
    u64  slide_start;
    int  over;                           /* the window under the pointer, or -1 */
    u32  answer;                         /* its answer: WS_DRAG_... */
} drag = { .from = -1, .over = -1 };
static u16 drags;                        /* drags so far, for their numbers */

/* Whether a full-screen window in front may have its title bar peek down
 * at all. */
static bool peek_available(void)
{
    return desktop && have_screen && !locked && !drag.on && open_menu < 0 &&
           front >= 0 && windows[front].full_screen && at_y >= 0;
}

/* Arm, cancel or start the wait for the pointer resting at the top edge
 * or moving away from the bar. Called on every move, and whenever a
 * window comes to the front, goes full screen, or a menu closes, so the
 * pointer already at the edge needs no second wiggle. */
static void peek_check(void)
{
    if (!peek_available()) {
        peek_end();
        return;
    }
    i32 y = (i32)at_y;
    if (!peek) {
        if (y < pts(PEEK_AT)) {
            if (!peek_due) {
                peek_due = gs_uptime() + PEEK_MS;
            }
        } else {
            peek_due = 0;
        }
        return;
    }
    if (y < pts(TITLE_H) + pts(PEEK_GRACE)) {
        peek_away = 0;                   /* on the bar, or just under it */
    } else if (!peek_away) {
        peek_away = gs_uptime() + PEEK_AWAY_MS;
    }
}

static void set_sign(int sign)
{
    if (sign == pointer_sign)
        return;
    pointer_sign = sign;
    if (pointer_shown)
        make_pointer();
}

static void damage_drag(void)
{
    damage(drag.x, drag.y, drag.w, drag.h);
}

/* The window a drop at x, y would go to: the inside of a window (the
 * desktop layer's too), not a frame or the menu bar, and not a program
 * with a dialog up. -1 for none. */
static int drag_target(i32 x, i32 y)
{
    if (y < pts(BAR_H))
        return -1;
    int part, i = window_at(x, y, &part);
    if (i < 0) {
        i = desktop_layer;
        if (i < 0)
            return -1;
        const struct window *w = &windows[i];
        if (w->shown < 0 || x < 0 || x >= (i32)w->w || y < w->y || y - w->y >= (i32)w->h)
            return -1;
    } else if (part != PART_INSIDE) {
        return -1;
    }
    if (modal_for(windows[i].task, i) >= 0)
        return -1;
    return i;
}

static void tell_over(void)
{
    if (drag.over < 0)
        return;
    struct window *w = &windows[drag.over];
    tell(w, WS_DRAG_OVER, drag.number, (i32)at_x - inside_x(w), (i32)at_y - inside_y(w), NULL, 0);
}

static void drag_moved(void)
{
    damage_drag();
    drag.x = (i32)at_x - drag.hot_x;
    drag.y = (i32)at_y - drag.hot_y;
    damage_drag();
    int t = drag_target((i32)at_x, (i32)at_y);
    if (t != drag.over) {
        if (drag.over >= 0)
            tell(&windows[drag.over], WS_DRAG_LEFT, drag.number, 0, 0, NULL, 0);
        drag.over = t;
        drag.answer = WS_DRAG_NO;        /* no, until it answers */
        set_sign(SIGN_NO);
    }
    tell_over();
}

/* The system key (or another) went down or up: the window under the
 * drag is asked again, as move may become copy. */
static void drag_keys_changed(void)
{
    if (drag.on && desktop && have_screen)
        tell_over();
}

/* Lets go of the picture at once: no slide. */
static void drag_stop_now(void)
{
    if (!drag.on && !drag.sliding)
        return;
    damage_drag();
    gs_share_drop(drag.share);
    drag.on = drag.sliding = false;
    drag.share = 0;
    drag.pic = NULL;
    drag.from = drag.over = -1;
    set_sign(SIGN_NONE);
}

static void drag_window_gone(int i)
{
    if (drag.on && drag.from == i) {     /* where it came from has gone: so has the drag */
        if (drag.over >= 0 && drag.over != i)
            tell(&windows[drag.over], WS_DRAG_LEFT, drag.number, 0, 0, NULL, 0);
        drag_stop_now();
    } else if (drag.on && drag.over == i) {
        drag.over = -1;
        drag.answer = WS_DRAG_NO;
        set_sign(SIGN_NO);
    } else if (drag.sliding && drag.from == i) {
        drag.from = -1;
    }
}

/* WINDOWSERVER_DRAG: only from the window whose press is still held,
 * and not while another drag is on. A drag refused is told so. */
static void start_drag(const struct gs_message *msg, const struct ws_drag *m)
{
    int i = find_window(msg->from_task, m->window);
    u16 number = ++drags ? drags : ++drags;
    /* A share given to us is opened and dropped even when refused, or it
     * would be kept for us for ever. Never one we hold already. */
    struct gs_share_info info;
    bool opened = m->share > 0 && !share_in_use(m->share) && !((drag.on || drag.sliding) && m->share == drag.share) &&
                  gs_share_open(m->share, &info) == GS_OK;
    struct ws_drag_head head;
    bool ok = opened && i >= 0 && i == captured && !drag.on && info.bytes >= sizeof(head);
    if (ok) {
        memcpy(&head, (const void *)info.address, sizeof(head));
        ok = head.magic == WS_DRAG_MAGIC && head.kind == WS_DRAG_FILES && head.bytes <= info.bytes &&
             head.picture >= sizeof(head) && head.picture % 4 == 0 && head.picture <= head.bytes &&
             head.width <= WS_DRAG_PICTURE_MAX && head.height <= WS_DRAG_PICTURE_MAX &&
             (u64)head.picture + (u64)head.width * head.height * 4 <= head.bytes &&
             head.hot_x >= -WS_DRAG_PICTURE_MAX && head.hot_x <= 2 * WS_DRAG_PICTURE_MAX &&
             head.hot_y >= -WS_DRAG_PICTURE_MAX && head.hot_y <= 2 * WS_DRAG_PICTURE_MAX;
    }
    if (!ok) {
        if (opened)
            gs_share_drop(m->share);
        if (i >= 0)
            tell(&windows[i], WS_DRAG_DONE, number, WS_DRAG_NO, 0, NULL, 0);
        return;
    }
    drag_stop_now();                     /* a slide still going ends here */
    drag.on = true;
    drag.from = i;
    drag.number = number;
    drag.share = m->share;
    drag.base = (const u8 *)info.address;
    drag.list = head.picture;
    drag.pic = (const u32 *)(drag.base + head.picture);
    drag.w = (i32)head.width;
    drag.h = (i32)head.height;
    drag.hot_x = head.hot_x;
    drag.hot_y = head.hot_y;
    drag.home_x = drag.x = (i32)at_x - drag.hot_x;
    drag.home_y = drag.y = (i32)at_y - drag.hot_y;
    drag.over = -1;
    drag.answer = WS_DRAG_NO;
    set_sign(SIGN_NO);
    drag_moved();
}

static void drag_answer(const struct gs_message *msg, const struct ws_drag_answer *a)
{
    int i = find_window(msg->from_task, a->window);
    if (!drag.on || i < 0 || i != drag.over || a->drag != drag.number || a->answer > WS_DRAG_OPEN)
        return;                          /* an answer about a drag, or a place, since gone */
    drag.answer = a->answer;
    set_sign(a->answer == WS_DRAG_COPY ? SIGN_COPY : a->answer == WS_DRAG_NO ? SIGN_NO : SIGN_NONE);
}

/* Let go (drop) or Esc. Over a window that said yes, it gets a
 * copy of the list in a share of its own; the starter is told how it
 * ended. Nobody took it: the picture slides back. */
static void end_drag(bool drop)
{
    if (!drag.on)
        return;
    u32 result = WS_DRAG_NO;
    if (drop && drag.over >= 0 && drag.answer != WS_DRAG_NO) {
        struct window *t = &windows[drag.over];
        struct gs_share_info info;
        int s = gs_share_make(drag.list, &info);
        if (s > 0) {
            u8 *p = (u8 *)info.address;
            memcpy(p, drag.base, drag.list);
            struct ws_drag_head head;
            memcpy(&head, p, sizeof(head));
            head.magic = WS_DRAG_MAGIC;  /* as checked, whatever it says now */
            head.kind = WS_DRAG_FILES;
            head.bytes = head.picture = drag.list;
            head.width = head.height = 0;
            head.hot_x = head.hot_y = 0;
            memcpy(p, &head, sizeof(head));
            if (gs_share_give(s, t->task, GS_SHARE_READ_ONLY) == GS_OK) {
                u32 chars[2] = { (u32)s, drag.answer };
                tell(t, WS_DROP, drag.number, (i32)at_x - inside_x(t), (i32)at_y - inside_y(t), chars, 2);
                result = drag.answer;
            }
            gs_share_drop(s);            /* it's the target's now */
        }
    }
    if (drag.over >= 0)
        tell(&windows[drag.over], WS_DRAG_LEFT, drag.number, 0, 0, NULL, 0);
    tell(&windows[drag.from], WS_DRAG_DONE, drag.number, (i32)result, 0, NULL, 0);
    if (result != WS_DRAG_NO) {
        drag_stop_now();
        return;
    }
    drag.on = false;
    drag.over = -1;
    drag.sliding = true;
    drag.slide_x = drag.x;
    drag.slide_y = drag.y;
    drag.slide_start = gs_uptime();
    set_sign(SIGN_NONE);
}

static void slide_step(void)
{
    u64 t = gs_uptime() - drag.slide_start;
    if (t >= SLIDE_MS) {
        drag_stop_now();
        return;
    }
    damage_drag();
    float k = (float)t / SLIDE_MS;
    k = 1 - (1 - k) * (1 - k);           /* quick, then slowing */
    drag.x = drag.slide_x + (i32)((float)(drag.home_x - drag.slide_x) * k);
    drag.y = drag.slide_y + (i32)((float)(drag.home_y - drag.slide_y) * k);
    damage_drag();
}

/* The picture, over everything else in the area being drawn again. */
static void draw_drag(i32 rx0, i32 ry0, i32 rx1, i32 ry1)
{
    if ((!drag.on && !drag.sliding) || !drag.pic)
        return;
    i32 x0 = drag.x > rx0 ? drag.x : rx0, y0 = drag.y > ry0 ? drag.y : ry0;
    i32 x1 = drag.x + drag.w < rx1 ? drag.x + drag.w : rx1;
    i32 y1 = drag.y + drag.h < ry1 ? drag.y + drag.h : ry1;
    u32 *dots = (u32 *)screen.pixels;
    u32 stride = screen.row_bytes / 4;
    for (i32 y = y0; y < y1; y++) {
        u32 *to = dots + (u64)y * stride;
        const u32 *from = drag.pic + (u64)(y - drag.y) * (u32)drag.w;
        for (i32 x = x0; x < x1; x++) {
            u32 a = from[x - drag.x], k = a >> 24;
            if (k == 0)
                continue;
            if (k == 255) {
                to[x] = a;
                continue;
            }
            u32 b = to[x], out = 0xff000000u;   /* premultiplied: a + b * (1 - its cover) */
            for (int shift = 0; shift < 24; shift += 8) {
                u32 v = ((a >> shift) & 0xff) + (((b >> shift) & 0xff) * (255 - k) + 127) / 255;
                out |= (v > 255 ? 255 : v) << shift;
            }
            to[x] = out;
        }
    }
}

/* ---- Drawing with the GPU (windowserver/gpu.c) ----
 * The same picture as paint draws, stacked by the GPU: the desktop, then
 * each window's inside and its frame and glow (kept pictures, drawn with
 * Ink again only when they look different), then the bar and menus, then
 * a drag. The whole screen is drawn (the GPU is quick), and the damaged
 * area shown. */

/* What a window's frame and glow look like: when this changes they're
 * drawn again. */
static u32 chrome_key(const struct window *w, bool is_front)
{
    u32 h = 2166136261u;
#define MIX(v) (h = (h ^ (u32)(v)) * 16777619u)
    MIX(w->w); MIX(w->h); MIX(is_front); MIX(w->alert); MIX(w->desktop_layer);
    MIX(glow_colour); MIX(bar_theme_generation); MIX(shaded_box(w));
    MIX(hover_box_win >= 0 && &windows[hover_box_win] == w ? hover_box_part + 1 : 0); MIX(w->rules.step_w); MIX(w->rules.step_h); MIX(font != NULL);
    for (const char *t = w->title; *t; t++) MIX(*t);
    MIX(1);
    for (const char *t = w->info; *t; t++) MIX(*t);
    MIX(2);
    for (const char *t = w->keys; *t; t++) MIX(*t);
#undef MIX
    return h | 1;                        /* never 0: that's "none" */
}

static void gpu_inside(const struct window *w, int i)
{
    if (w->shown < 0)
        return;
    struct gs_rect to = { (u32)inside_x(w), (u32)inside_y(w), w->w, w->h };
    u32 r = w->desktop_layer || w->hosted || w->keys[0] || w->full_screen ? 0 : (u32)pts((i32)CORNER);
    u32 rt = w->alert ? (u32)pts((i32)CORNER) : 0;
    wsgpu_inside(i, w->shown, w->shares[w->shown], w->pw, w->ph, &to, rt, r, w->desktop_layer,
                 edge_colour(w, w->pics[w->shown]));
}

static bool overlay_busy;                /* a menu was in the overlay last time */

static bool paint_gpu(i32 x0, i32 y0, i32 x1, i32 y1, u64 *drawn)
{
    if (!wsgpu_start(&screen))
        return false;
    float s = (float)scale();
    if (backdrop_gpu && !wsgpu_backdrop_kept(backdrop_version))
        draw_background();               /* the GPU started again without it */
    wsgpu_begin(backdrop, backdrop_version, BACKGROUND);
    if (backdrop && wsgpu_backdrop_kept(backdrop_version)) {
        free(backdrop);                  /* the GPU has its own copy: one is enough */
        backdrop = NULL;
        backdrop_gpu = true;
    }
    if (desktop_layer >= 0 && windows[desktop_layer].shown >= 0)
        gpu_inside(&windows[desktop_layer], desktop_layer);
    for (int k = 0; k < order_count; k++) {
        int i = order[k];
        if (hidden_opening(i) || windows[i].tucked)
            continue;
        const struct window *w = &windows[i];
        bool is_front = looks_front(i);
        gpu_inside(w, i);
        if (w->hosted)
            continue;                    /* no frame or glow */
        i32 ax, ay, aw, ah;
        window_area(w, &ax, &ay, &aw, &ah);
        struct gs_rect area = { (u32)ax, (u32)ay, (u32)aw, (u32)ah };
        /* Cut where only the glow and edges are: the bars and the rounded
         * corners and grip (CHROME_PAD) in the top and bottom, the glow
         * and the alert's ring (2 points over the edge) at the sides. */
        u32 top = (u32)(inside_y(w) - ay + pts(CHROME_PAD));
        u32 bottom = (u32)(ay + ah - (inside_y(w) + (i32)w->h) + pts(CHROME_PAD));
        u32 side = (u32)(w->x - ax + pts(2));
        if (wsgpu_chrome(i, chrome_key(w, is_front), &area, top, bottom, side)) {
            for (int p = 0; p < 4; p++) {
                u32 px, py;
                ink_canvas *c = wsgpu_chrome_piece(i, p, &px, &py);
                if (!c)
                    continue;
                float ox = (ax + (i32)px) / s, oy = (ay + (i32)py) / s;
                draw_glow(c, w, ox, oy, is_front);
                draw_frame(c, w, ox, oy, is_front);
                draw_grip(c, w, ox, oy);
                if (w->alert)
                    ring(c, w->x / s - ox, w->y / s - oy, frame_w(w) / s, frame_h(w) / s, CORNER, 0.8f, EDGE);
            }
            wsgpu_chrome_drawn(i);
        }
        wsgpu_chrome_draw(i, &area);
    }

    /* The bar and menus: drawn again only where damaged, and while no
     * menu is open, only on the bar. */
    bool busy = open_menu >= 0 || peek || peek_k > 0.0f || closing || switcher_visible;
    i32 oy1 = busy || overlay_busy ? y1 : (y1 < pts(BAR_H) ? y1 : pts(BAR_H));
    overlay_busy = busy;
    if (oy1 > y0) {
        struct gs_rect r = { (u32)x0, (u32)y0, (u32)(x1 - x0), (u32)(oy1 - y0) };
        ink_canvas *c = wsgpu_overlay(&r);
        float ox = (float)x0 / s, oy = (float)y0 / s;
        draw_tucking(c, ox, oy);
        draw_closing(c, ox, oy);
        if (!bar_hidden())
            draw_bar(c, ox, oy, (float)screen.width / s);
        draw_open(c, ox, oy);
        draw_switcher(c, ox, oy);
        wsgpu_overlay_drawn();
    }
    wsgpu_overlay_draw();
    /* Prepare the strip while the full-screen window is painted, before a
     * push starts the clock for the slide. */
    if (front >= 0 && windows[front].full_screen) {
        struct window t = peek_frame();
        ink_canvas *c = wsgpu_peek(screen.width, (u32)pts(TITLE_H), chrome_key(&t, true));
        if (c) {
            peeking = true;
            draw_frame(c, &t, 0, 0, true);
            peeking = false;
            wsgpu_peek_drawn();
        }
        if (peek_k > 0.0f)
            wsgpu_peek_draw((u32)peek_offset());
    }
    if ((drag.on || drag.sliding) && drag.pic)
        wsgpu_drag(drag.number, drag.share, drag.list, (u32)drag.w, (u32)drag.h, drag.x, drag.y);
    else
        wsgpu_drag(0, 0, 0, 0, 0, 0, 0);
    *drawn = gs_uptime();
    struct gs_rect show = { (u32)x0, (u32)y0, (u32)(x1 - x0), (u32)(y1 - y0) };
    return wsgpu_end(&show) && !wsgpu_failed();
}

/* The wheel goes to the window under the pointer, whether or not it's at
 * the front, and it stays where it is. Not while its program has a dialog
 * up (the dialog itself still scrolls). */
static void desktop_wheel(i32 across, i32 down)
{
    i32 x = (i32)at_x, y = (i32)at_y;
    if ((!across && !down) || y < pts(BAR_H))
        return;
    int part, i = window_at(x, y, &part);
    u32 clicks[2] = { (u32)across, (u32)down };
    if (i < 0) {
        struct window *w = desktop_layer >= 0 ? &windows[desktop_layer] : NULL;
        if (w && w->shown >= 0 && modal_for(w->task, desktop_layer) < 0 &&
            x >= 0 && x < (i32)w->w && y >= w->y && y - w->y < (i32)w->h)
            tell(w, WS_WHEEL, 0, x, y - w->y, clicks, 2);
        return;
    }
    if (part != PART_INSIDE || modal_for(windows[i].task, i) >= 0)
        return;
    struct window *w = &windows[i];
    tell(w, WS_WHEEL, 0, x - inside_x(w), y - inside_y(w), clicks, 2);
}

static void desktop_button(bool down, u16 button)
{
    i32 x = (i32)at_x, y = (i32)at_y;
    if (button == 1 && down && switcher_visible) {
        int di = switcher_window_at(x, y);
        if (di >= 0) {
            bool was_tucked = windows[di].tucked;
            i32 sx, sy, sw, sh;
            bool have_source = switcher_restore_rect(di, &sx, &sy, &sw, &sh);
            set_front(di);
            if (was_tucked && have_source)
                opening_from_switcher_start(di, sx, sy, sw, sh);
            damage(0, 0, (i32)screen.width, (i32)screen.height);
            return;
        }
    }
    if (button == 2 && down && captured < 0 && y >= pts(BAR_H)) {
        close_menus();
        right_x = x;
        right_y = y;
        int part, i = window_at(x, y, &part);
        if (i < 0) {
            i = desktop_layer;
            part = PART_INSIDE;
        }
        right_window = -1;
        if (i >= 0 && part == PART_INSIDE) {
            struct window *w = &windows[i];
            int dialog = modal_for(w->task, i);
            if (dialog >= 0)
                set_front(dialog);
            else {
                set_front(i);                /* the desktop too: its Rename takes keys */
                right_window = i;
                tell(w, WS_BUTTON_DOWN, button, x - inside_x(w), y - inside_y(w), NULL, 0);
            }
        }
        return;
    }
    if (button == 2 && !down && open_menu == CONTEXT_MENU) {
        int item = item_hit(x, y);       /* pressed, dragged onto an item, let go */
        if (item >= 0) {
            open_item = item;
            choose_item();
        }
        return;
    }
    if (button != 1) {
        if (captured >= 0)
            tell(&windows[captured], down ? WS_BUTTON_DOWN : WS_BUTTON_UP, button,
                 x - inside_x(&windows[captured]), y - inside_y(&windows[captured]), NULL, 0);
        return;
    }
    if (!down) {
        end_drag(true);                  /* let go: dropped, if anyone takes it */
        if (resizing >= 0)
            remember(&windows[resizing]);
        resizing = -1;
        update_shape();                  /* let go of the grip: the resize pointer may go */
        if (dragging >= 0) {
            remember(&windows[dragging]);
            dragging = -1;
        }
        if (box_pressed >= 0) {
            int i = box_pressed;
            bool over = box_over;
            box_pressed = -1;
            box_damage(i);
            if (over && box_part == PART_CLOSE) {
                ct("[closetrace] ws: close box on window %d (%s)\n", i, windows[i].title);   /* TEMP */
                int ct_err = tell(&windows[i], WS_CLOSE, 0, 0, 0, NULL, 0);
                ct("[closetrace] ws: close told, err %d", ct_err);
            } else if (over && box_part == PART_TUCK)
                tuck(&windows[i]);
            else if (over && box_part == PART_FULL)
                full_screen(&windows[i], !windows[i].full_screen);
        }
        if (info_pressed >= 0) {
            int part, i = window_at(x, y, &part);
            struct window *w = &windows[info_pressed];
            if (i == info_pressed && y >= w->y + title_h(w) && y < w->y + title_h(w) + info_h(w) &&
                info_part_at(w, x) == info_press_part)
                tell(w, WS_INFO_CLICK, (u16)info_press_part, 0, 0, NULL, 0);
            info_pressed = -1;
        }
        if (captured >= 0) {
            struct window *w = &windows[captured];
            tell(w, WS_BUTTON_UP, button, x - inside_x(w), y - inside_y(w), NULL, 0);
            captured = -1;
            update_shape();              /* let go away from the text: the arrow again */
        }
        if (open_menu >= 0) {            /* pressed on a title, dragged down, let go */
            int item = item_hit(x, y);
            if (item >= 0) {
                open_item = item;
                choose_item();
            }
        }
        return;
    }

    /* The menu bar and the open menu. A click on a title opens its menu,
     * which stays open; on the open one's title again, closes it. */
    int title = title_hit(x, y);
    if (open_menu >= 0) {
        int item = item_hit(x, y);
        if (item >= 0) {
            open_item = item;
            choose_item();               /* nothing on a greyed item: it stays open */
            return;
        }
        if (item == -2)
            return;
        if (open_menu == CONTEXT_MENU && title < 0) {
            close_menus();               /* a click away only closes it, as on the Mac */
            return;
        }
        if (title >= 0) {
            if (title == open_menu)
                close_menus();
            else
                open_at(title, false);
            return;
        }
        close_menus();
        if (y < pts(BAR_H) && !bar_hidden())
            return;
    } else if (title >= 0) {
        open_at(title, false);
        return;
    } else if (y < pts(BAR_H) && !bar_hidden()) {
        return;
    }

    int part, i = window_at(x, y, &part);
    if (i < 0) {
        if (desktop_layer >= 0) {
            struct window *w = &windows[desktop_layer];
            int dialog = modal_for(w->task, desktop_layer);
            if (dialog >= 0) {
                set_front(dialog);
            } else if (w->shown >= 0 && x >= 0 && x < (i32)w->w &&
                       y >= w->y && y - w->y < (i32)w->h) {
                set_front(desktop_layer);    /* keys go to it now (renaming there) */
                captured = desktop_layer;    /* its press, till let go: it may start a drag */
                tell(w, WS_BUTTON_DOWN, button, x, y - w->y, NULL, 0);
            }
        }
        return;
    }
    /* While a program has a dialog up, its other windows only bring the
     * dialog forward. */
    int dialog = modal_for(windows[i].task, i);
    if (dialog >= 0) {
        set_front(dialog);
        return;
    }
    bool was_front = i == front;
    set_front(i);
    switch (part) {
    case PART_TITLE:
        if (windows[i].full_screen)
            break;                       /* the slid-down title bar doesn't move */
        if (y >= windows[i].y + title_h(&windows[i]) &&
            y < windows[i].y + title_h(&windows[i]) + info_h(&windows[i]) &&
            (info_press_part = info_part_at(&windows[i], x)) >= 0) {
            info_pressed = i;            /* a part of its path: acts when let go on it */
            break;
        }
        dragging = i;
        drag_dx = x - windows[i].x;
        drag_dy = y - windows[i].y;
        break;
    case PART_CLOSE:
    case PART_TUCK:
    case PART_FULL:
        box_pressed = i;                 /* shaded; acts when let go over it */
        ct("[closetrace] ws: box pressed on window %d, part %d", i, (int)part);   /* TEMP */
        box_part = part;
        box_over = true;
        box_damage(i);
        break;
    case PART_GRIP:
        resizing = i;
        resize_x = x;
        resize_y = y;
        resize_w = windows[i].w;
        resize_h = windows[i].h;
        break;
    case PART_INSIDE: {
        captured = i;                    /* held, a raising click too: a drag may start from it */
        struct window *w = &windows[i];
        tell(w, was_front ? WS_BUTTON_DOWN : WS_FOCUS_CLICK, button,
             x - inside_x(w), y - inside_y(w), NULL, 0);
        break;
    }
    }
}

/* The pointer's shape for where it is: the I-beam over a window's text
 * areas, kept while a press that started inside a window is held (so
 * selecting text keeps it); otherwise the arrow. */
static bool over_text(i32 x, i32 y)
{
    if (drag.on || resizing >= 0 || dragging >= 0 || open_menu >= 0 || box_pressed >= 0)
        return false;
    if (captured >= 0)
        return pointer_shape == SHAPE_IBEAM;
    if (y < pts(BAR_H))
        return false;
    int part, i = window_at(x, y, &part);
    if (i < 0 || part != PART_INSIDE || modal_for(windows[i].task, i) >= 0)
        return false;
    const struct window *w = &windows[i];
    i32 s = scale();
    i32 px = (x - inside_x(w)) / s, py = (y - inside_y(w)) / s;
    for (u32 k = 0; k < w->text_count; k++) {
        const struct ws_text_area *a = &w->text_areas[k];
        if (px >= a->x && py >= a->y && px < a->x + a->w && py < a->y + a->h)
            return true;
    }
    return false;
}

/* Over a part of a window's path in its info bar: which window, and part. */
static int over_info_part(i32 x, i32 y, int *which)
{
    if (drag.on || resizing >= 0 || dragging >= 0 || open_menu >= 0 || box_pressed >= 0 ||
        captured >= 0 || y < pts(BAR_H))
        return -1;
    int part, i = window_at(x, y, &part);
    if (i < 0 || part != PART_TITLE || windows[i].full_screen)
        return -1;
    const struct window *w = &windows[i];
    if (y < w->y + title_h(w) || y >= w->y + title_h(w) + info_h(w))
        return -1;
    *which = info_part_at(w, x);
    return *which >= 0 ? i : -1;
}

static bool y_on_screen(void) { return at_x >= 0 && at_y >= 0; }

/* The title-bar box under the pointer, on the front window, for its
 * hover piece (none while a box is held or anything's being dragged). */
static void update_hover_box(void)
{
    int part = PART_NONE, i = -1;
    if (desktop && have_screen && y_on_screen() && box_pressed < 0 && dragging < 0 && resizing < 0 && !drag.on &&
        open_menu < 0) {
        i = window_at((i32)at_x, (i32)at_y, &part);
        if (i != front || (part != PART_CLOSE && part != PART_FULL && part != PART_TUCK))
            i = -1, part = PART_NONE;
    }
    if (i == hover_box_win && part == hover_box_part)
        return;
    if (hover_box_win >= 0 && windows[hover_box_win].used)
        damage(windows[hover_box_win].x, windows[hover_box_win].y, frame_w(&windows[hover_box_win]),
               title_h(&windows[hover_box_win]));
    hover_box_win = i;
    hover_box_part = part;
    if (i >= 0)
        damage(windows[i].x, windows[i].y, frame_w(&windows[i]), title_h(&windows[i]));
}

static void update_shape(void)
{
    int part = -1, win = desktop && have_screen ? over_info_part((i32)at_x, (i32)at_y, &part) : -1;
    if (win != hover_info_win || (win >= 0 && part != hover_info_part)) {
        if (hover_info_win >= 0 && hover_info_win < MAX_WINDOWS) {
            const struct window *o = &windows[hover_info_win];
            damage(o->x, o->y + title_h(o), frame_w(o), info_h(o));
        }
        hover_info_win = win;
        hover_info_part = win >= 0 ? part : -1;
        if (win >= 0) {
            const struct window *o = &windows[win];
            damage(o->x, o->y + title_h(o), frame_w(o), info_h(o));
        }
    }
    update_hover_box();
    int bpart, under = desktop && have_screen && !drag.on && y_on_screen() ? window_at((i32)at_x, (i32)at_y, &bpart) : -1;
    int shape = under >= 0 && program_busy(&windows[under]) ? SHAPE_WAIT :
                resizing >= 0 || (under >= 0 && bpart == PART_GRIP && captured < 0 && dragging < 0 &&
                                  box_pressed < 0 && open_menu < 0) ? SHAPE_RESIZE :
                desktop && have_screen && over_text((i32)at_x, (i32)at_y) ? SHAPE_IBEAM :
                win >= 0 ? SHAPE_HAND : SHAPE_ARROW;
    if (shape == pointer_shape)
        return;
    pointer_shape = shape;
    if (pointer_shown)
        make_pointer();
}

static void set_text_areas(const struct gs_message *m, const struct ws_text_areas *t)
{
    int i = find_window(m->from_task, t->window);
    if (i < 0)
        return;
    struct window *w = &windows[i];
    w->text_count = t->count < WS_TEXT_AREAS_MAX ? t->count : WS_TEXT_AREAS_MAX;
    memcpy(w->text_areas, t->areas, w->text_count * sizeof(t->areas[0]));
    update_shape();
}

/* ---- Scroll strips and the system key (Paul's choices, 7 Dec 2026) ----
 * The window under the pointer hears when the pointer comes over one of
 * its scroll strips or leaves them (WS_HOVER), so its pill can show for
 * grabbing; and while the system key (or Ctrl-Alt) is held, it hears
 * WS_SYSTEM_KEY, so every pill it has shows, bigger and glowing. Windows
 * are remembered by program and number, so a closed one is skipped. */

static int hover_task = -1, glow_task = -1, hover_strip = -1;
static u32 hover_number, glow_number;

static void tell_again(int task, u32 number, u8 kind, u16 code)
{
    int i = task >= 0 ? find_window(task, number) : -1;
    if (i >= 0)
        tell(&windows[i], kind, code, 0, 0, NULL, 0);
}

/* The window under the pointer that may hear about it, or -1. */
static int pointer_window(void)
{
    i32 x = (i32)at_x, y = (i32)at_y;
    if (!desktop || !have_screen || drag.on || resizing >= 0 || dragging >= 0 ||
        open_menu >= 0 || box_pressed >= 0 || y < pts(BAR_H))
        return -1;
    int part, i = window_at(x, y, &part);
    if (i < 0 || part != PART_INSIDE || modal_for(windows[i].task, i) >= 0)
        return -1;
    return i;
}

static int point_task = -1;
static u32 point_number;

static void update_hover(void)
{
    if (captured >= 0)
        return;                      /* a press held (the pill being dragged): as it is */
    int i = pointer_window(), strip = -1;
    /* Where the pointer is, to the window it's over, so a button can
     * light up under it (WS_POINTER); the one it left hears that too. */
    {
        int pt = i >= 0 ? windows[i].task : -1;
        u32 pn = i >= 0 ? windows[i].number : 0;
        if (pt != point_task || pn != point_number)
            tell_again(point_task, point_number, WS_POINTER, 1);
        point_task = pt;
        point_number = pn;
        if (i >= 0)
            tell(&windows[i], WS_POINTER, 0, (i32)at_x - inside_x(&windows[i]),
                 (i32)at_y - inside_y(&windows[i]), NULL, 0);
    }
    i32 px = 0, py = 0;
    if (i >= 0) {
        const struct window *w = &windows[i];
        i32 s = scale();
        px = ((i32)at_x - inside_x(w)) / s;
        py = ((i32)at_y - inside_y(w)) / s;
        for (u32 k = 0; k < w->strip_count && strip < 0; k++) {
            const struct ws_text_area *a = &w->strips[k];
            if (px >= a->x && py >= a->y && px < a->x + a->w && py < a->y + a->h)
                strip = (int)k;
        }
    }
    if (strip < 0)
        i = -1;
    int task = i >= 0 ? windows[i].task : -1;
    u32 number = i >= 0 ? windows[i].number : 0;
    if (task == hover_task && number == hover_number && strip == hover_strip)
        return;
    tell_again(hover_task, hover_number, WS_HOVER, 0);
    hover_task = task;
    hover_number = number;
    hover_strip = strip;
    if (i >= 0)
        tell(&windows[i], WS_HOVER, (u16)(strip + 1), (i32)at_x - inside_x(&windows[i]),
             (i32)at_y - inside_y(&windows[i]), NULL, 0);
}

static void update_glow(void)
{
    bool held = (mods & GS_MOD_SYSTEM) || ((mods & GS_MOD_CTRL) && (mods & GS_MOD_ALT));
    int i = held ? pointer_window() : -1;
    int task = i >= 0 ? windows[i].task : -1;
    u32 number = i >= 0 ? windows[i].number : 0;
    if (task == glow_task && number == glow_number)
        return;
    tell_again(glow_task, glow_number, WS_SYSTEM_KEY, 0);
    glow_task = task;
    glow_number = number;
    if (i >= 0)
        tell(&windows[i], WS_SYSTEM_KEY, 1, 0, 0, NULL, 0);
}

static void set_strips(const struct gs_message *m, const struct ws_text_areas *t)
{
    int i = find_window(m->from_task, t->window);
    if (i < 0)
        return;
    struct window *w = &windows[i];
    w->strip_count = t->count < WS_TEXT_AREAS_MAX ? t->count : WS_TEXT_AREAS_MAX;
    memcpy(w->strips, t->areas, w->strip_count * sizeof(t->areas[0]));
    update_hover();
}

static void desktop_moved(void)
{
    if (switcher_visible) switcher_update_hover();
    bool show_switcher = at_y >= (u32)screen.height - (u32)pts(10) ||
                     (switcher_visible && (at_y >= (u32)screen.height - (u32)pts(76) ||
                                       switcher_pointer_inside() || gs_uptime() < switcher_hold_until));
    if (show_switcher != switcher_target) {
        if (show_switcher) switcher_reveal();
        else {
            switcher_from = switcher_progress;
            switcher_target = false;
            switcher_anim_at = gs_uptime();
            switcher_animating = true;
            switcher_hold_until = 0;
        }
    }
    if (switcher_visible) switcher_update_hover();
    update_shape();
    update_hover();
    update_glow();
    i32 x = (i32)at_x, y = (i32)at_y;
    peek_check();
    if (drag.on) {
        drag_moved();
    } else if (box_pressed >= 0) {
        int part, i = window_at(x, y, &part);
        bool over = i == box_pressed && part == box_part;
        if (over != box_over) {
            box_over = over;
            box_damage(box_pressed);
        }
    } else if (resizing >= 0) {
        struct window *w = &windows[resizing];
        u32 nw, nh;
        snap(w, (i32)resize_w + (x - resize_x), (i32)resize_h + (y - resize_y), &nw, &nh, false);
        set_size(w, nw, nh);
    } else if (dragging >= 0) {
        struct window *w = &windows[dragging];
        i32 nx = x - drag_dx, ny = y - drag_dy;
        keep_on_screen(w, &nx, &ny, false);
        if (nx != w->x || ny != w->y) {
            damage_window(w);
            w->x = nx;
            w->y = ny;
            damage_window(w);
        }
    } else if (captured >= 0) {
        struct window *w = &windows[captured];
        tell(w, WS_MOVED, 0, x - inside_x(w), y - inside_y(w), NULL, 0);
    } else if (open_menu >= 0) {
        /* Along the bar, the menus follow the pointer; over the open
         * menu, the highlight does. */
        int title = open_menu == CONTEXT_MENU ? -1 : title_hit(x, y);
        if (title >= 0 && title != open_menu) {
            open_at(title, false);
            return;
        }
        int item = item_hit(x, y);
        if (item == -1)
            return;
        if (item >= 0) {
            static struct item items[WS_MENU_ITEMS_MAX];
            int n = get_items(open_menu, items);
            if (item >= n || !selectable(&items[item]))
                item = -1;
        } else {
            item = -1;
        }
        if (item != open_item) {
            open_item = item;
            damage_open();
        }
    }
}

/* A key on the desktop. The system key and Space (or Ctrl-Alt-Space, where
 * the system key can't be used) opens the bar, or closes it. While a menu
 * is open it takes every key (as in text): Left and Right move between
 * menus, the badge's included, Up, Down, Home and End between items,
 * Return chooses, Esc or Ctrl-Space closes, a letter jumps to the menu
 * starting with it; a shortcut closes it and goes to the front window.
 * Otherwise keys go to the front window. */
static void desktop_key(u16 code, const u32 *chars, int n)
{
    bool command = (mods & GS_MOD_SYSTEM) || ((mods & GS_MOD_CTRL) && (mods & GS_MOD_ALT));
    if (drag.on) {                       /* Esc ends it; other keys wait till it's over */
        if (code == GS_USB_ESCAPE)
            end_drag(false);
        return;
    }
    if (code == GS_USB_SPACE && command) {
        if (open_menu >= 0)
            close_menus();
        else
            open_bar();
        return;
    }
    /* The system key and T (Ctrl-Option-T on a Mac): Task Manager. Typed
     * as Ctrl-T, the task menu's key, which in a Desktop session opens its
     * window (desktop-spec, "Stage 8", question 101). */
    if (code == 0x17 && command && !(mods & GS_MOD_SHIFT)) {
        if (open_menu >= 0)
            close_menus();
        char t = GS_KEY_TASK_MENU;
        gs_console_type(&t, 1);
        return;
    }
    /* The system key and Return: full-screen, or back (question 111). */
    if (code == GS_USB_RETURN && command && open_menu < 0) {
        if (front >= 0 && modal_for(windows[front].task, front) < 0)
            full_screen(&windows[front], !windows[front].full_screen);
        return;
    }
    if (open_menu < 0) {
        if (front >= 0)
            tell(&windows[front], WS_KEY, code, 0, 0, chars, n);
        return;
    }
    int menus = menu_count() + 1;        /* with the badge's */
    switch (code) {
    case GS_USB_ESCAPE:
        close_menus();
        return;
    case GS_USB_SPACE:
        if (mods & GS_MOD_CTRL)
            close_menus();
        return;
    case GS_USB_LEFT_ARROW:
        if (open_menu != CONTEXT_MENU)
            open_at((open_menu + menus - 1) % menus, true);
        return;
    case GS_USB_RIGHT_ARROW:
        if (open_menu != CONTEXT_MENU)
            open_at((open_menu + 1) % menus, true);
        return;
    case GS_USB_UP_ARROW:
        open_item = step_item(open_menu, open_item < 0 ? 0 : open_item, -1);
        damage_open();
        return;
    case GS_USB_DOWN_ARROW:
        open_item = step_item(open_menu, open_item, 1);
        damage_open();
        return;
    case 0x4a:                           /* Home */
    case 0x4b:                           /* Page Up */
        open_item = step_item(open_menu, -1, 1);
        damage_open();
        return;
    case 0x4d:                           /* End */
    case 0x4e:                           /* Page Down */
        open_item = step_item(open_menu, 0, -1);
        damage_open();
        return;
    case GS_USB_RETURN:
    case GS_USB_KEYPAD_ENTER:
        choose_item();
        return;
    }
    if (command && code >= 0x04 && code <= 0x1d) {   /* a shortcut */
        close_menus();
        if (front >= 0)
            tell(&windows[front], WS_KEY, code, 0, 0, chars, n);
        return;
    }
    /* A letter: the next menu whose title starts with it. */
    if (n > 0 && chars[0] < 128 && !(mods & GS_MOD_CTRL) && open_menu != CONTEXT_MENU) {
        bool greyed;
        int w = bar_window(&greyed);
        u32 k = chars[0] | 0x20;
        for (int j = 1; w >= 0 && j < menus; j++) {
            int m = (open_menu + j) % menus;
            if (m == 0)
                continue;
            const struct bar *b = windows[w].bar;
            if (((u8)bar_text(b, b->menus[m - 1].title)[0] | 0x20) == k) {
                open_at(m, true);
                break;
            }
        }
    }
}

/* The keyboard layout: by name, or "" for the computer's own (the system
 * settings). The old one stays if the new one can't be opened. */
static void use_keyboard(const char *name)
{
    char chosen[GS_KEYBOARD_NAME_MAX], why[120];
    if (name[0])
        strlcpy(chosen, name, sizeof(chosen));
    else
        gs_keyboard_chosen(chosen, sizeof(chosen));
    gs_keyboard *kb = gs_keyboard_open(chosen, why, sizeof(why));
    if (!kb && !layout && strcmp(chosen, GS_KEYBOARD_DEFAULT) != 0) {
        printf(C_RED "  [windowserver] can't use the \"%s\" keyboard layout: %s" C_RESET "\n",
               chosen, why);
        strlcpy(chosen, GS_KEYBOARD_DEFAULT, sizeof(chosen));
        kb = gs_keyboard_open(chosen, why, sizeof(why));
    }
    if (!kb) {
        printf(C_RED "  [windowserver] can't use the \"%s\" keyboard layout: %s" C_RESET "\n",
               chosen, why);
        return;
    }
    gs_keyboard_dispose(layout);
    layout = kb;
    memset(&typing, 0, sizeof(typing));    /* no dead key left over from the old one */
}

/* A letter about windows or the desktop. */
static void window_letter(const struct gs_message *m, u32 kind)
{
    if (kind == WINDOWSERVER_KEYBOARD) {
        if ((m->from_who & GS_WHO_SYSTEM) && m->length >= sizeof(struct ws_keyboard)) {
            struct ws_keyboard k;
            memcpy(&k, m->data, sizeof(k));
            k.name[sizeof(k.name) - 1] = '\0';
            use_keyboard(k.name);
        }
        return;
    }
    if (kind == WINDOWSERVER_UNLOCKED) {
        if (m->from_who & GS_WHO_SYSTEM) {     /* only login says so */
            locked = false;
            saver_failures = 0;
            last_input = gs_uptime();
        }
        return;
    }
    if (kind == WINDOWSERVER_RUN_IN_TERM) {
        struct ws_run_in_term r;
        if (!desktop || locked || m->length < sizeof(r) ||
            !(gs_id_same(&m->from_user, &person.uid) || (m->from_who & GS_WHO_SYSTEM)))
            return;
        memcpy(&r, m->data, sizeof(r));
        struct login_run l;
        memset(&l, 0, sizeof(l));
        l.kind = LOGIN_RUN_IN_TERM;
        memcpy(l.path, r.path, sizeof(l.path));
        l.path[sizeof(l.path) - 1] = '\0';
        gs_box_post(LOGIN_BOX, &l, sizeof(l));
        return;
    }
    if (kind == WINDOWSERVER_END_SESSION) {
        struct ws_end_session e;
        if (!desktop || locked || m->length < sizeof(e) ||
            !(gs_id_same(&m->from_user, &person.uid) || (m->from_who & GS_WHO_SYSTEM)))
            return;
        memcpy(&e, m->data, sizeof(e));
        if (e.how == WS_END_LOG_OUT)
            tell_login(LOGIN_LOG_OUT);
        else if (e.how == WS_END_RESTART)
            tell_login(LOGIN_RESTART);
        else if (e.how == WS_END_SHUT_DOWN)
            tell_login(LOGIN_SHUT_DOWN);
        else if (e.how == WS_END_RESTART_SURE)
            tell_login(LOGIN_RESTART_SURE);
        else if (e.how == WS_END_SHUT_DOWN_SURE)
            tell_login(LOGIN_SHUT_DOWN_SURE);
        else if (e.how == WS_END_DESKTOP && person.cli)
            tell_login(LOGIN_SWITCH_DESKTOP);
        else if (e.how == WS_END_CLI && !person.cli)
            tell_login(LOGIN_SWITCH_CLI);
        return;
    }
    if (kind == WINDOWSERVER_SETTINGS || kind == WINDOWSERVER_SAVER_NOW) {
        if (!desktop || !(gs_id_same(&m->from_user, &person.uid) || (m->from_who & GS_WHO_SYSTEM)))
            return;
        glow_file_time = (u64)-1;        /* saved this second, maybe: read it anyway */
        if (read_settings())
            damage(0, 0, (i32)screen.width, (i32)screen.height);
        /* Every window's program reads its controls theme again and
         * redraws (theme-format-spec.md, "Changing at once"). */
        if (kind == WINDOWSERVER_SETTINGS)
            for (int i = 0; i < MAX_WINDOWS; i++)
                if (windows[i].used)
                    tell(&windows[i], WS_LOOK_CHANGED, 0, 0, 0, NULL, 0);
        if (kind == WINDOWSERVER_SAVER_NOW && lend == LEND_NONE && !locked)
            start_saver();
        return;
    }
    if (kind == WINDOWSERVER_DESKTOP || kind == WINDOWSERVER_DESKTOP_END) {
        if (!(m->from_who & GS_WHO_SYSTEM))
            return;                      /* only login says so */
        if (kind == WINDOWSERVER_DESKTOP && m->length >= sizeof(struct ws_desktop)) {
            struct ws_desktop d;
            memcpy(&d, m->data, sizeof(d));
            start_desktop(&d);
        } else if (kind == WINDOWSERVER_DESKTOP_END) {
            end_desktop();
        }
        return;
    }
    /* Windows: only the desktop's person, or the system. A new window
     * waits for the screen: while it's lent (the screen saver, the login
     * screen) one is refused, so its program isn't left waiting. Windows
     * already open carry on while it's lent: their letters are handled
     * as usual (a picture shown is given back), and the screen catches
     * up when it comes back. Dropping them left every program waiting
     * for its pictures for good (the screen saver freeze, 10 Dec 2026). */
    bool allowed = desktop && (gs_id_same(&m->from_user, &person.uid) || (m->from_who & GS_WHO_SYSTEM));
    if (kind == WINDOWSERVER_NEW_WINDOW) {
        if (m->length < sizeof(struct ws_new_window))
            return;
        struct ws_new_window w;
        memcpy(&w, m->data, sizeof(w));
        w.box[sizeof(w.box) - 1] = '\0';
        if (!allowed || lend != LEND_NONE || !new_window(m, &w)) {
            struct window refused;
            memset(&refused, 0, sizeof(refused));
            refused.number = w.window;
            memcpy(refused.box, w.box, sizeof(refused.box));
            tell(&refused, WS_REFUSED, 0, 0, 0, NULL, 0);
        }
        return;
    }
    if (!allowed)
        return;
    switch (kind) {
    case WINDOWSERVER_SHOW:
        if (m->length >= sizeof(struct ws_show)) {
            struct ws_show s;
            memcpy(&s, m->data, sizeof(s));
            show_window(m, &s);
        }
        break;
    case WINDOWSERVER_SET_TEXT:
        if (m->length >= sizeof(struct ws_window_text)) {
            struct ws_window_text t;
            memcpy(&t, m->data, sizeof(t));
            t.text[sizeof(t.text) - 1] = '\0';
            int i = find_window(m->from_task, t.window);
            if (i < 0 || windows[i].desktop_layer || t.which > WS_KEY_BAR)
                break;
            struct window *w = &windows[i];
            if (w->shown >= 0)
                damage_window(w);            /* its size may change */
            strlcpy(t.which == WS_INFO_BAR ? w->info : w->keys, t.text, WS_TEXT_MAX);
            if (w->shown >= 0)
                damage_window(w);
        }
        break;
    case WINDOWSERVER_SET_FILE:
        if (m->length >= sizeof(struct ws_window_file)) {
            struct ws_window_file f;
            memcpy(&f, m->data, sizeof(f));
            f.path[sizeof(f.path) - 1] = '\0';
            int i = find_window(m->from_task, f.window);
            if (i < 0) break;
            struct window *w = &windows[i];
            w->switcher_file_kind = f.file_kind <= WS_WINDOW_FILE_APPS
                                  ? f.file_kind : WS_WINDOW_FILE_NONE;
            strlcpy(w->switcher_file_path, f.path, sizeof(w->switcher_file_path));
            update_switcher_card_icon(w);
            if (switcher_visible)
                damage(0, (i32)screen.height - pts(190), (i32)screen.width, pts(190));
        }
        break;
    case WINDOWSERVER_SET_KEEP:
        if (m->length >= sizeof(struct ws_window_keep)) {
            struct ws_window_keep k;
            memcpy(&k, m->data, sizeof(k));
            int i = find_window(m->from_task, k.window);
            if (i < 0) break;
            char key[sizeof(k.keep) + 1];
            memcpy(key, k.keep, sizeof(k.keep));
            key[sizeof(k.keep)] = '\0';
            for (char *c = key; *c; c++)
                if (*c == '=' || *c == '#' || (u8)*c < ' ')
                    *c = '_';
            if (key[0])
                snprintf(windows[i].keep, sizeof(windows[i].keep), "%s: %s", windows[i].program, key);
            if (windows[i].keep[0] && windows[i].shown < 0) {
                i32 x, y;
                if (remembered(windows[i].keep, &x, &y, &windows[i].restore_w,
                               &windows[i].restore_h, &windows[i].tucked,
                               &windows[i].restore_full)) {
                    windows[i].x = windows[i].restore_x = pts(x);
                    windows[i].y = windows[i].restore_y = pts(y);
                    keep_on_screen(&windows[i], &windows[i].x, &windows[i].y, true);
                    windows[i].restore_x = windows[i].x;
                    windows[i].restore_y = windows[i].y;
                }
            }
        }
        break;
    case WINDOWSERVER_MENUS:
        if (m->length >= sizeof(struct ws_menus)) {
            struct ws_menus d;
            memcpy(&d, m->data, sizeof(d));
            set_menus(m, &d);
        }
        break;
    case WINDOWSERVER_SIZE_RULES:
        if (m->length >= sizeof(struct ws_size_rules)) {
            struct ws_size_rules r;
            memcpy(&r, m->data, sizeof(r));
            set_rules(m, &r);
        }
        break;
    case WINDOWSERVER_DROP_PICTURE:
    case WINDOWSERVER_NEW_PICTURE:
        if (m->length >= sizeof(struct ws_picture)) {
            struct ws_picture p;
            memcpy(&p, m->data, sizeof(p));
            if (kind == WINDOWSERVER_DROP_PICTURE)
                drop_picture(m, &p);
            else
                new_picture(m, &p);
        }
        break;
    case WINDOWSERVER_PICTURES:
        if (m->length >= sizeof(struct ws_pictures)) {
            struct ws_pictures pics;
            memcpy(&pics, m->data, sizeof(pics));
            new_pictures(m, &pics);
        }
        break;
    case WINDOWSERVER_DRAG:
        if (m->length >= sizeof(struct ws_drag)) {
            struct ws_drag d;
            memcpy(&d, m->data, sizeof(d));
            start_drag(m, &d);
        }
        break;
    case WINDOWSERVER_DRAG_ANSWER:
        if (m->length >= sizeof(struct ws_drag_answer)) {
            struct ws_drag_answer a;
            memcpy(&a, m->data, sizeof(a));
            drag_answer(m, &a);
        }
        break;
    case WINDOWSERVER_TEXT_AREAS:
        if (m->length >= sizeof(struct ws_text_areas)) {
            struct ws_text_areas t;
            memcpy(&t, m->data, sizeof(t));
            set_text_areas(m, &t);
        }
        break;
    case WINDOWSERVER_SCROLL_STRIPS:
        if (m->length >= sizeof(struct ws_text_areas)) {
            struct ws_text_areas t;
            memcpy(&t, m->data, sizeof(t));
            set_strips(m, &t);
        }
        break;
    case WINDOWSERVER_CONTEXT_MENU:
        if (m->length >= sizeof(struct ws_context_menu)) {
            struct ws_context_menu c;
            memcpy(&c, m->data, sizeof(c));
            open_context(m, &c);
        }
        break;
    case WINDOWSERVER_MENU_ITEM:
        if (m->length >= sizeof(struct ws_menu_item_flags)) {
            struct ws_menu_item_flags f;
            memcpy(&f, m->data, sizeof(f));
            set_menu_item(m, &f);
        }
        break;
    case WINDOWSERVER_HOST:
        if (m->length >= sizeof(struct ws_host)) {
            struct ws_host h;
            memcpy(&h, m->data, sizeof(h));
            host_message(m->from_task, &h);
        }
        break;
    case WINDOWSERVER_FULL_SCREEN:
        if (m->length >= sizeof(struct ws_full_screen)) {
            struct ws_full_screen f;
            memcpy(&f, m->data, sizeof(f));
            int i = find_window(m->from_task, f.window);
            if (i >= 0 && modal_for(windows[i].task, i) < 0)
                full_screen(&windows[i], f.on != 0);
        }
        break;
    case WINDOWSERVER_PONG:
        if (m->length >= sizeof(struct ws_window)) {
            struct ws_window w;
            memcpy(&w, m->data, sizeof(w));
            int i = find_window(m->from_task, w.window);
            if (i >= 0) {
                windows[i].ping_at = 0;
                windows[i].pong_at = gs_uptime();
            }
        }
        break;
    case WINDOWSERVER_OPEN_MENUS:
    case WINDOWSERVER_CLOSE_WINDOW:
        ct("[closetrace] ws: CLOSE_WINDOW from task %d\n", m->from_task);   /* TEMP */
    case WINDOWSERVER_SET_TITLE:
    case WINDOWSERVER_FRONT:
    case WINDOWSERVER_BRING_BACK:
    case WINDOWSERVER_TUCK:
        if (m->length >= sizeof(struct ws_window)) {
            struct ws_window w;
            memcpy(&w, m->data, sizeof(w));
            int i = find_window(m->from_task, w.window);
            if (i < 0)
                break;
            if (kind == WINDOWSERVER_OPEN_MENUS) {
                if (i == front) {            /* Ctrl-Space: only from the front window */
                    if (open_menu >= 0)
                        close_menus();
                    else
                        open_bar();
                }
            } else if (kind == WINDOWSERVER_CLOSE_WINDOW) {
                remove_window(i);
            } else if (kind == WINDOWSERVER_TUCK) {
                if (windows[i].shown >= 0 && modal_for(windows[i].task, i) < 0)
                    tuck(&windows[i]);
            } else if (kind == WINDOWSERVER_BRING_BACK) {
                /* The person opened it again: as choosing its switcher
                 * card does, out of the switcher if it was tucked. */
                int dialog = modal_for(windows[i].task, i);
                if (dialog >= 0)
                    i = dialog;
                if (windows[i].shown >= 0) {
                    bool was_tucked = windows[i].tucked;
                    i32 sx, sy, sw, sh;
                    bool have_source = was_tucked && switcher_restore_rect(i, &sx, &sy, &sw, &sh);
                    front_asked = true;
                    set_front(i);
                    front_asked = false;
                    if (have_source)
                        opening_from_switcher_start(i, sx, sy, sw, sh);
                    damage(0, 0, (i32)screen.width, (i32)screen.height);
                }
            } else if (kind == WINDOWSERVER_FRONT) {
                /* With a dialog up, the dialog comes forward instead, as
                 * for a click; either way the program hears an answer, so
                 * the Toolbox knows its asking is done (question 116). */
                int dialog = modal_for(windows[i].task, i);
                if (dialog >= 0)
                    i = dialog;
                /* A Toolbox repaint can ask for its remembered front window
                 * as soon as an app reopens. That must not undo a tucked
                 * state restored from Windows.ini; only a user choosing the
                 * switcher card or clicking the window brings it back. */
                if (windows[i].shown >= 0 && !windows[i].tucked) {
                    front_asked = true;
                    set_front(i);
                    front_asked = false;
                }
            } else {
                memcpy(windows[i].title, w.title, sizeof(windows[i].title));
                windows[i].title[sizeof(windows[i].title) - 1] = '\0';
                if (switcher_expanded >= 0 && same_switcher_app(switcher_expanded, i))
                    damage(0, (i32)screen.height - pts(190), (i32)screen.width, pts(190));
                damage(windows[i].x, windows[i].y, frame_w(&windows[i]), pts(TITLE_H));
            }
        }
        break;
    }
}

/* A key went down, or repeated: to the borrower, the desktop, or (with
 * no desktop) printed. Only a key's first press is printed; repeats are
 * counted and reported when it's let go. */
static void key(u16 code, bool repeat)
{
    u32 out[2];
    int n = gs_keyboard_type(layout, &typing, code, mods, out);
    if (lend == LEND_GIVEN) {
        queue(WS_KEY, code, out, n);
        return;
    }
    if (desktop && have_screen) {
        desktop_key(code, out, n);
        return;
    }
    if (!have_screen || repeat)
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
    static u64 last_pointer_move;
    i32 old_y = (i32)at_y;
    u64 now = gs_uptime();
    last_input = gs_uptime();
    switch (e->kind) {
    case GS_INPUT_AT:
        /* 0 is the left (top) edge of the screen, 65535 the right (bottom). */
        move_pointer(((i64)e->x * screen.width + 32767) / 65535, ((i64)e->y * screen.height + 32767) / 65535);
        moved = true;
        if (desktop && have_screen)
            desktop_moved();
        if (peek_available() && !peek && at_y < pts(PEEK_PUSH_AT) && old_y > at_y &&
            ((old_y - at_y >= pts(2) && now - last_pointer_move <= 60) ||
             old_y - at_y >= pts(32)))
            peek_go(true);
        last_pointer_move = now;
        break;
    case GS_INPUT_MOVE:
        /* One mouse step is one dot for now; speed and acceleration
         * come with the Mouse panel. */
        move_pointer(at_x + e->x, at_y + e->y);
        moved = true;
        if (desktop && have_screen)
            desktop_moved();
        if (peek_available() && !peek && at_y < pts(PEEK_PUSH_AT) && old_y > at_y &&
            ((old_y - at_y >= pts(2) && now - last_pointer_move <= 60) ||
             old_y - at_y >= pts(32)))
            peek_go(true);
        last_pointer_move = now;
        break;
    case GS_INPUT_BUTTON_DOWN:
    case GS_INPUT_BUTTON_UP:
        if (sending()) {
            if (moved)
                queue(WS_MOVED, 0, NULL, 0);   /* so the click lands where the pointer is */
            moved = false;
            queue(e->kind == GS_INPUT_BUTTON_DOWN ? WS_BUTTON_DOWN : WS_BUTTON_UP, e->code, NULL, 0);
            break;
        }
        if (!have_screen)
            break;                    /* GS/Term has no use for clicks yet */
        if (desktop) {
            desktop_button(e->kind == GS_INPUT_BUTTON_DOWN, e->code);
            break;
        }
        printf(C_GREY "  [windowserver] %s button %s at %ld, %ld" C_RESET "\n", button_name(e->code),
               e->kind == GS_INPUT_BUTTON_DOWN ? "down" : "up", at_x, at_y);
        break;
    case GS_INPUT_WHEEL:
        if (desktop && have_screen && open_menu >= 0 && e->y) {
            open_top += e->y > 0 ? 1 : -1;   /* a tall menu scrolls */
            if (open_top < 0)
                open_top = 0;
            open_item = -1;
            damage_open();
            break;
        }
        if (desktop && have_screen) {
            desktop_wheel(e->x, e->y);
            break;
        }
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
            drag_keys_changed();
            update_glow();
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
            drag_keys_changed();
            update_glow();
        }
        /* The front window hears keys being let go, so a game can
         * tell which are held (tb_key_held). Not while a menu or a
         * drag has the keys. */
        if (desktop && have_screen && lend != LEND_GIVEN && open_menu < 0 && !drag.on && front >= 0)
            tell(&windows[front], WS_KEY_UP, e->code, 0, 0, NULL, 0);
        if (e->code == held) {
            if (repeats && have_screen)
                printf(C_GREY "  [windowserver] it repeated %u times" C_RESET "\n", repeats);
            held = 0;
        }
        break;
    }
}

/* Show the pointer where it was (the middle, the first time). */
static void show_pointer(void)
{
    if (!have_pointer)
        return;
    if (at_x < 0)
        move_pointer(screen.width / 2, screen.height / 2);
    gs_screen_pointer_at((u32)at_x, (u32)at_y);
    if (!pointer_shown)
        make_pointer();
}

static void hide_pointer(void)
{
    if (pointer_shown)
        gs_screen_pointer(NULL, 0, 0);
    pointer_shown = false;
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
    if (desktop && picture_name[0] && !backdrop && !backdrop_gpu)
        draw_background();
    paint_all();                       /* the desktop, or plain grey */
    show_pointer();
}

/* The screen is free (ours to give): hand it to the borrower waiting,
 * and be rung when they give it back. */
static void give_screen(void)
{
    if (have_screen) {
        gs_screen_close();
        have_screen = false;
    } else if (gs_screen_open(&screen) == GS_OK) {
        gs_screen_close();                     /* only to learn its size, for the pointer */
    } else {
        gs_screen_bell(BELL_SCREEN);           /* not free after all: wait */
        return;
    }
    gs_screen_bell(BELL_SCREEN);
    if (strcmp(lend_box, SCREENSAVER_BOX) == 0)
        hide_pointer();                        /* the screen saver has no use for it */
    else
        show_pointer();
    out_count = 0;
    moved = false;
    lend = LEND_GIVEN;
    struct windowserver_message lent;
    memset(&lent, 0, sizeof(lent));
    lent.kind = WINDOWSERVER_LENT;
    gs_box_post(lend_box, &lent, sizeof(lent));
}

/* Someone allowed asked to borrow the screen. */
static void asked_to_lend(const struct windowserver_message *w)
{
    if (lend == LEND_GIVEN) {
        /* Lent already: this one is next, when it's given back. */
        next_waiting = true;
        memcpy(next_box, w->box, sizeof(next_box));
        next_box[sizeof(next_box) - 1] = '\0';
        return;
    }
    memcpy(lend_box, w->box, sizeof(lend_box));
    lend_box[sizeof(lend_box) - 1] = '\0';
    lend = LEND_WAITING;
    if (have_screen)
        give_screen();
    /* Otherwise the startup screen still has it: given when it's free. */
}

/* A letter asking to borrow the screen: system programs only (the
 * login screen, the screen savers). */
static void lend_letter(const struct gs_message *m)
{
    if (m->length < sizeof(struct windowserver_message) || !(m->from_who & GS_WHO_SYSTEM))
        return;
    struct windowserver_message w;
    memcpy(&w, m->data, sizeof(w));
    w.box[sizeof(w.box) - 1] = '\0';
    asked_to_lend(&w);
}

/* ---- The screen saver (windowserver.h) ---- */

/* Start the person's screen saver: it borrows the screen, and the desktop
 * is locked until login has checked their password. */
static void start_saver(void)
{
    last_input = gs_uptime();          /* not again straight away if it can't start */
    struct gs_volume_info vol;
    if (!desktop || !saver_name[0] || gs_volume(&vol) != GS_OK)
        return;
    char path[300];
    snprintf(path, sizeof(path), "/%s/%s/%s", vol.name, SCREEN_SAVERS_FOLDER, saver_name);
    char *args[2] = { saver_name, person.name };
    int id = gs_spawn(path, 2, args);
    if (id < 0) {
        printf(C_GREY "  [windowserver] can't start the screen saver %s: %s" C_RESET "\n",
               saver_name, gs_error_text(id));
        if (locked)
            locked = false, saver_failures = 0;   /* nothing to ask for the password */
        return;
    }
    if (open_menu >= 0)
        close_menus();
    drag_stop_now();
    peek_end();                        /* the saver takes the screen */
    locked = true;
    saver_started = gs_uptime();
}

/* How long until the screen saver is due (GS_FOREVER: not while lent,
 * dragging, holding a key, or with none chosen). */
static u64 saver_wait(u64 now)
{
    if (!desktop || !have_screen || lend != LEND_NONE || locked || !saver_name[0] ||
        !saver_after_ms || drag.on || held)
        return GS_FOREVER;
    u64 due = last_input + saver_after_ms;
    return due > now ? due - now : 0;
}

/* The session's over: the saver goes too. */
static void stop_saver(void)
{
    if (locked) {
        u32 stop = SCREENSAVER_STOP;
        gs_box_post(SCREENSAVER_BOX, &stop, sizeof(stop));
    }
    locked = false;
    saver_failures = 0;
}

/* The screen has been given back to the kernel. */
static void screen_free(void)
{
    if (lend == LEND_GIVEN && next_waiting) {
        next_waiting = false;                  /* straight on to the next borrower */
        memcpy(lend_box, next_box, sizeof(lend_box));
        lend = LEND_WAITING;
    }
    if (lend == LEND_WAITING) {
        give_screen();
        return;
    }
    lend = LEND_NONE;                          /* the borrower is done with it */
    if (locked && desktop) {
        /* The saver ended without the password: start it again, so the
         * desktop stays locked. Three quick ends in a row: give up. */
        saver_failures = gs_uptime() - saver_started < 3000 ? saver_failures + 1 : 0;
        if (saver_failures < 3) {
            start_saver();
            if (locked)
                return;                        /* it asks to borrow the screen again */
        } else {
            printf(C_RED "  [windowserver] the screen saver %s keeps ending, so the desktop is unlocked"
                   C_RESET "\n", saver_name);
            locked = false;
            saver_failures = 0;
        }
    }
    take_screen();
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

    /* Anyone may post: programs ask for windows. Lending the screen and
     * the desktop session are still for system programs only. */
    int box = gs_box_open(WINDOWSERVER_BOX, GS_POST_ANYONE);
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

    use_keyboard("");

    take_screen();

    struct gs_input_event events[32];
    for (;;) {
        /* Sleep until something rings, or the next key repeat is due. */
        u64 now = gs_uptime(), wait = GS_FOREVER;
        if (held)
            wait = next_repeat > now ? next_repeat - now : 0;
        if (drag.sliding && wait > SLIDE_EVERY_MS)
            wait = SLIDE_EVERY_MS;     /* the picture sliding back */
        if (desktop) {                 /* the menu bar's clock, each minute */
            u64 to_minute = (60 - gs_time() % 60) * 1000;
            if (to_minute < wait)
                wait = to_minute;
        }
        u64 to_saver = saver_wait(now);
        if (to_saver < wait)
            wait = to_saver;
        if (closing && wait > PEEK_EVERY_MS)
            wait = PEEK_EVERY_MS;      /* a frame of a window's shrink */
        if (switcher_animating && wait > PEEK_EVERY_MS)
            wait = PEEK_EVERY_MS;      /* a frame of the switcher's eased slide */
        if (tuck_animating() && wait > PEEK_EVERY_MS)
            wait = PEEK_EVERY_MS;      /* a window travelling into the switcher */
        if (switcher_hold_until > now && switcher_hold_until - now < wait)
            wait = switcher_hold_until - now;
        if (peek_anim && wait > PEEK_EVERY_MS)
            wait = PEEK_EVERY_MS;      /* a frame of the title bar's slide */
        if (peek_due && (peek_due > now ? peek_due - now : 0) < wait)
            wait = peek_due > now ? peek_due - now : 0;
        if (peek_away && (peek_away > now ? peek_away - now : 0) < wait)
            wait = peek_away > now ? peek_away - now : 0;
        u64 to_rest = wsgpu_overlay_rest(overlay_busy ? 0 : (u32)pts(BAR_H), now);
        if (to_rest < wait)
            wait = to_rest;                /* the overlay back to the bar's height */
        if (wait > FREE_RETRY_MS && frees_owed())
            wait = FREE_RETRY_MS;          /* a WS_FREE a full letterbox refused */
        if (pointer_shape == SHAPE_WAIT && wait > WAIT_EVERY_MS)
            wait = WAIT_EVERY_MS;          /* the wait watch's next frame */
        for (int i = 0; i < MAX_WINDOWS; i++)  /* a program that may be about to count as busy */
            if (windows[i].used && windows[i].ping_at) {
                u64 due = windows[i].ping_at + BUSY_MS;
                if (due > now && due - now < wait)
                    wait = due - now;     /* past it, it already counts */
            }
        u32 rang = gs_bell_wait(GS_BELL(BELL_INPUT) | GS_BELL(BELL_BOX) | GS_BELL(BELL_SCREEN) |
                                GS_BELL(BELL_GONE), wait);
        static u64 last_minute;
        if (desktop && gs_time() / 60 != last_minute) {
            last_minute = gs_time() / 60;
            damage(0, 0, (i32)screen.width, pts(BAR_H));
        }
        {   /* TEMP: is the loop spinning? */
            static u64 ct_sec; static u32 ct_loops;
            ct_loops++;
            if (gs_uptime() / 1000 != ct_sec) {
                if (ct_loops > 300)
                    ct("[closetrace] ws: loop ran %u times in a second (wait %u, shape %d, rang %x)",
                       ct_loops, (unsigned)wait, (int)pointer_shape, rang);
                ct_sec = gs_uptime() / 1000;
                ct_loops = 0;
            }
        }
        if (rang & GS_BELL(BELL_GONE)) {
            ct("[closetrace] ws: BELL_GONE");
            windows_gone();
            ct("[closetrace] ws: windows_gone done");
        }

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
        if (sending())
            send_events();
        else
            out_count = 0, moved = false;
        if (desktop && have_screen && lend == LEND_NONE) {
            static u64 last_wait_frame;
            int was = pointer_shape;
            update_shape();              /* a program now busy, or answering again */
            if (pointer_shape == SHAPE_WAIT && was == SHAPE_WAIT && pointer_shown &&
                now - last_wait_frame >= WAIT_EVERY_MS) {
                last_wait_frame = now;
                make_pointer();          /* the watch's hands and ring move on */
            }
        }

        /* Letters: a system program asking to borrow the screen. */
        if (rang & GS_BELL(BELL_BOX)) {
            struct gs_message m;
            int len;
            while ((len = gs_box_collect(box, &m, 0)) >= 0) {
                if (len < (int)sizeof(u32))
                    continue;
                u32 kind;
                memcpy(&kind, m.data, sizeof(kind));
                if (kind == WINDOWSERVER_LEND_SCREEN) {
                    lend_letter(&m);
                } else {
                    window_letter(&m, kind);
                }
            }
        }

        /* The screen has been given back. */
        if ((rang & GS_BELL(BELL_SCREEN)) && !have_screen)
            screen_free();

        if (drag.sliding)
            slide_step();
        closing_step();
        switcher_step();
        tuck_step();
        if (switcher_target && switcher_hold_until && gs_uptime() >= switcher_hold_until) {
            switcher_hold_until = 0;
            desktop_moved();
        }
        if (peek_due || peek_away || peek_anim || peek) {
            u64 t = gs_uptime();
            if (!peek_available()) {
                peek_end();
            } else {
                if (peek_due && t >= peek_due) {   /* rested at the top edge */
                    peek_due = 0;
                    if ((i32)at_y < pts(PEEK_AT))
                        peek_go(true);
                }
                if (peek && peek_away && t >= peek_away) {   /* away from it */
                    peek_away = 0;
                    if ((i32)at_y >= pts(TITLE_H) + pts(PEEK_GRACE))
                        peek_go(false);
                }
                peek_step();
            }
        }
        if (saver_wait(gs_uptime()) == 0)
            start_saver();
        paint();                       /* whatever changed on the desktop */
        send_frees();                  /* then the pictures shown over */
    }
}
