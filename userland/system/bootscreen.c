/* bootscreen: the startup screen. The first thing init starts.
 *
 * GS/OS 64 always starts with the same screen: dark, the disk badge in
 * the centre, "GS/OS 64" beneath, and a rainbow progress bar that fills
 * as init starts things. Then it fades to black. (docs/desktop-spec.md,
 * "How GS/OS 64 starts".)
 *
 * Built in pieces. So far: the screen in our dark grey (piece 1), and
 * the badge and the empty bar, drawn with Ink (piece 2). Next: init
 * telling us each step, the bar filling, and the fade (piece 3); the
 * name in Ada.64 (piece 4).
 *
 * The layout comes from the approved mock-up (docs/designs.html, the
 * startup screen), scaled so its "GS/OS 64" would be 28 points, the size
 * the spec starts from. Everything is in points, so it's the same size
 * at 720p, 1080p and 4K.
 *
 * With no screen (make run-text) it ends at once, quietly. */

#include "gs.h"
#include "ink.h"
#include "math.h"

/* Colours (designs.html and design-notes.md) */
#define BACKGROUND  INK_HEX(0x1c1c24)      /* the startup screen */
#define DISK        INK_HEX(0x3a3a46)      /* the badge's body, and the bar's track */
#define SHUTTER     INK_HEX(0x9aa0a8)

static const ink_colour rainbow[6] = {
    INK_HEX(0x61bb46), INK_HEX(0xfdb827), INK_HEX(0xf5821f),   /* green, yellow, orange */
    INK_HEX(0xe03a3e), INK_HEX(0x963d97), INK_HEX(0x009ddc),   /* red, purple, blue */
};

/* The mock-up's units become points: its "GS/OS 64" is 16 units high and
 * ours is 28 points. */
#define MOCK          1.75f
/* The badge is drawn at 0.8 of the mock-up's scale there. */
#define BADGE_UNIT    (0.8f * MOCK)        /* points per badge unit: 1.4 */

/* Where things sit, from the centre of the screen, in points. */
#define BADGE_Y       (-13 * MOCK)         /* the badge's centre */
#define BAR_WIDTH     (120 * MOCK)         /* 210 points */
#define BAR_HEIGHT    (4 * MOCK)           /* 7 points */
#define BAR_Y         (63 * MOCK)          /* the bar's top */

/* Straight edges sit on whole points, so they're crisp at 1080p. */
static float whole(float v) { return floorf(v + 0.5f); }

/* The badge: a slim 3.5-inch disk with a six-stripe rainbow label, and a
 * big round bite from its top-right corner that cuts into the shutter.
 * In badge units (as in the mock-up), the disk is 72 wide and 80 high,
 * centred on (cx, cy); 1 unit is `u` points. */
static void draw_badge(ink_canvas *c, float cx, float cy, float u)
{
    #define X(v) whole(cx + (v) * u)
    #define Y(v) whole(cy + (v) * u)

    ink_path *shape = ink_new_path(), *bite = ink_new_path();
    if (!shape || !bite)
        goto out;

    /* The bite: a circle centred on the disk's top-right corner. */
    ink_add_circle(bite, cx + 36 * u, cy - 40 * u, 26 * u);

    /* The disk, with soft corners, bitten. */
    ink_add_round_rect(shape, X(-36), Y(-40), X(36) - X(-36), Y(40) - Y(-40), 4 * u);
    ink_fill_cut(c, shape, bite, DISK);

    /* The metal shutter along the top, bitten too, and its window. */
    ink_clear_path(shape);
    ink_add_rect(shape, X(-18), Y(-40), X(18) - X(-18), Y(-20) - Y(-40));
    ink_fill_cut(c, shape, bite, SHUTTER);
    ink_clear_path(shape);
    ink_add_rect(shape, X(2), Y(-36), X(10) - X(2), Y(-24) - Y(-36));
    ink_fill_cut(c, shape, bite, DISK);

    /* The label: six stripes, 7 units each, rounded to whole points so
     * all six are the same height. Each is drawn down to the label's
     * bottom and the next goes over it, so no dark seam can show between
     * two colours. */
    float stripe = whole(7 * u), top = Y(-8), bottom = top + 6 * stripe;
    for (int i = 0; i < 6; i++)
        ink_rect(c, X(-30), top + i * stripe, X(30) - X(-30), bottom - (top + i * stripe), rainbow[i]);

out:
    ink_dispose_path(shape);
    ink_dispose_path(bite);
    #undef X
    #undef Y
}

/* The progress bar: a slim, rounded dark track. (It fills in the rainbow
 * colours from piece 3.) */
static void draw_bar(ink_canvas *c, float cx, float cy)
{
    float x = whole(cx - BAR_WIDTH / 2), y = whole(cy + BAR_Y);
    ink_round_rect(c, x, y, whole(BAR_WIDTH), whole(BAR_HEIGHT), BAR_HEIGHT / 2, DISK);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    struct gs_screen_info screen;
    int err = gs_screen_open(&screen);
    if (err == GS_ERR_NOT_FOUND)
        return 0;                      /* no screen: text only */
    if (err) {
        printf(C_RED "  [bootscreen] can't use the screen: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }

    ink_canvas c;
    ink_canvas_init(&c, (u32 *)screen.pixels, (int)screen.width, (int)screen.height,
                    (int)(screen.row_bytes / 4), (int)screen.scale);
    float cx = whole(ink_width(&c) / 2), cy = whole(ink_height(&c) / 2);

    ink_fill(&c, BACKGROUND);
    draw_badge(&c, cx, cy + BADGE_Y, BADGE_UNIT);
    draw_bar(&c, cx, cy);

    int x, y, w, h;
    if (ink_take_changed(&c, &x, &y, &w, &h))
        gs_screen_show((u32)x, (u32)y, (u32)w, (u32)h);

    gs_screen_close();                 /* the picture stays on screen */
    return 0;
}
