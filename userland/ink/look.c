/* Ink: pieces of the GS/OS look shared by the system's screens (the
 * startup screen, the login screen, and later the desktop's menu bar). */

#include "ink.h"
#include "math.h"

const ink_colour ink_rainbow[6] = {
    INK_HEX(0x61bb46), INK_HEX(0xfdb827), INK_HEX(0xf5821f),   /* green, yellow, orange */
    INK_HEX(0xe03a3e), INK_HEX(0x963d97), INK_HEX(0x009ddc),   /* red, purple, blue */
};

#define DISK    INK_HEX(0x3a3a46)
#define SHUTTER INK_HEX(0x9aa0a8)

static float whole(float v) { return floorf(v + 0.5f); }

/* A slim 3.5-inch disk with a six-stripe rainbow label, and a big round
 * bite from its top-right corner that cuts into the shutter (the mock-up
 * in designs.html). In badge units the disk is 72 wide and 80 high,
 * centred on (bx, by); 1 unit is `u` points. Straight edges sit on whole
 * points, so they're crisp. */
void ink_badge(ink_canvas *c, float bx, float by, float u)
{
    #define X(v) whole(bx + (v) * u)
    #define Y(v) whole(by + (v) * u)

    ink_path *shape = ink_new_path(), *bite = ink_new_path();
    if (!shape || !bite)
        goto out;

    /* The bite: a circle centred on the disk's top-right corner. */
    ink_add_circle(bite, bx + 36 * u, by - 40 * u, 26 * u);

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

    /* The label: six stripes, 7 units each, rounded to whole points (at
     * least one) so all six are the same height. Each is drawn down to
     * the label's bottom and the next goes over it, so no dark seam can
     * show between two colours. */
    float stripe = whole(7 * u), top = Y(-8);
    if (stripe < 1)
        stripe = 1;
    float bottom = top + 6 * stripe;
    for (int i = 0; i < 6; i++)
        ink_rect(c, X(-30), top + i * stripe, X(30) - X(-30), bottom - (top + i * stripe), ink_rainbow[i]);

out:
    ink_dispose_path(shape);
    ink_dispose_path(bite);
    #undef X
    #undef Y
}

/* Every dot of `was` (a copy of the whole canvas), mixed toward a colour:
 * keep is out of 256, so 256 leaves the picture as it was and 0 gives
 * plain `toward`. For fades: call it once a step, from the same copy, so
 * the colours stay true all the way. */
void ink_dim(ink_canvas *c, const u32 *was, ink_colour toward, int keep)
{
    if (c->engine)
        return;                          /* no dots to read */
    if (keep < 0) keep = 0;
    if (keep > 256) keep = 256;
    u32 k = (u32)keep, rest = 256 - k;
    u32 tr = ((toward >> 16) & 0xff) * rest, tg = ((toward >> 8) & 0xff) * rest, tb = (toward & 0xff) * rest;
    for (int y = 0; y < c->height; y++) {
        const u32 *from = was + (u64)y * c->stride;
        u32 *to = c->pixels + (u64)y * c->stride;
        for (int x = 0; x < c->width; x++) {
            u32 p = from[x];
            u32 r = (((p >> 16) & 0xff) * k + tr) >> 8;
            u32 g = (((p >> 8) & 0xff) * k + tg) >> 8;
            u32 b = ((p & 0xff) * k + tb) >> 8;
            to[x] = 0xff000000u | r << 16 | g << 8 | b;
        }
    }
    c->changed_x0 = 0;
    c->changed_y0 = 0;
    c->changed_x1 = c->width;
    c->changed_y1 = c->height;
}
