/* Screen savers: what each saver gives, and what saver.c does for it.
 *
 * A saver is a system program in System/Screen Savers, built from
 * saver.c and one file of its own. The window server starts it after the
 * person's idle minutes (windowserver.h, "The desktop picture and the
 * screen saver"). saver.c borrows the screen, keeps a copy of the desktop
 * as it was (the base), runs the frames, and does the waking: a key, a
 * click or a move brings up the password box, and only login's "that's
 * right" ends it.
 *
 * Each frame:
 *   1. saver_update: move things on. Lasting changes (a bite out of the
 *      desktop, a brick laid) go into the base, each area told with
 *      saver_changed.
 *   2. saver.c copies the base back over everything drawn last frame and
 *      everything changed.
 *   3. saver_draw: draw the moving things on the screen, each area told
 *      with saver_drawn, so it's wiped next frame.
 * Only those areas are sent to the display. Sizes are in points. */
#ifndef SAVER_H
#define SAVER_H

#include "gs.h"
#include "ink.h"
#include "math.h"

struct saver {
    ink_canvas *screen;        /* draw the moving things here, in saver_draw */
    ink_canvas *base;          /* the desktop as the saver has left it */
    float w, h;                /* the screen, in points */
    float t;                   /* seconds since it started */
    ink_font *font;            /* Ada.64, or NULL */
};

/* The saver's own. */
void saver_start(struct saver *s);
void saver_update(struct saver *s, float dt);    /* dt: seconds since the last frame */
void saver_draw(struct saver *s);

/* From saver.c. */
void  saver_changed(float x, float y, float w, float h);   /* the base changed there */
void  saver_drawn(float x, float y, float w, float h);     /* drawn on the screen there */
float saver_random(void);                                   /* 0 to just under 1 */
int   saver_random_below(int n);
/* The base's colour at a point (for crumbs). */
ink_colour saver_base_colour(float x, float y);
/* A copy of the whole base as it is now (malloc'd; NULL if no memory),
 * and putting part of such a copy back into the base. */
u32  *saver_copy_base(void);
void  saver_restore(const u32 *copy, float x, float y, float w, float h);
/* Part of the base as dots (malloc'd, NULL if no memory; *w_dots and
 * *h_dots its size), and putting such a piece back, into the base or on
 * the screen (for one frame). Parts off the screen are skipped. */
u32  *saver_take(float x, float y, float w, float h, int *w_dots, int *h_dots);
void  saver_place(const u32 *piece, int w_dots, int h_dots, float x, float y, bool on_screen);
/* The whole base mixed toward a colour, `keep` out of 256 left as it was. */
void  saver_dim_base(ink_colour toward, int keep);
/* Pixel art: rows of characters; each character found in `keys` is drawn
 * as a square `px` points wide in the colour at the same place in
 * `colours` (a colour with no alpha, 0, is skipped). `flip` mirrors it. */
void  saver_pixels(ink_canvas *c, const char *const *rows, int count, float x, float y, float px,
                   const char *keys, const ink_colour *colours, bool flip);

#define SAVER_DARK  INK_HEX(0x1c1c24)

static inline float saver_min(float a, float b) { return a < b ? a : b; }
/* x wrapped into 0 to m (m > 0), counting on round past m. */
static inline float saver_wrap(float x, float m) { return x - floorf(x / m) * m; }

#endif
