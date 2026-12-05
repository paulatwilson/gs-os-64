/* bootscreen: the startup screen. The first thing init starts.
 *
 * GS/OS 64 always starts with the same screen: dark, the disk badge in
 * the centre, "GS/OS 64" beneath in our font, Ada.64, and a slim rainbow
 * bar that fills as init starts things. When start-up is done, the screen
 * fades to black. (docs/desktop-spec.md, "How GS/OS 64 starts".)
 *
 *   1. Open the screen and our letterbox, "bootscreen" (only the system
 *      may post to it, so only init moves the bar).
 *   2. Draw the badge, the name and the empty bar.
 *   3. Each message from init says how far start-up has got (step 3 of 5,
 *      say), and the bar fills to match: real progress, no made-up time.
 *      The bar is six fixed bands, green to blue, uncovered left to right
 *      (Paul's choice).
 *   4. When the last step is done, fade to black: 30 steps over half a
 *      second. (When the boot chime comes, in stage 2, the fade will wait
 *      for it to finish.)
 *   5. Give the screen back and end. In stage 1 it stays black; the login
 *      is the text one, on the serial line.
 *
 * The layout comes from the approved mock-up (docs/designs.html, the
 * startup screen), in points, so it's the same size at 720p, 1080p and 4K.
 *
 * With no screen (make run-text) it ends at once, quietly. If init goes
 * quiet for a minute (it never should), it fades anyway, so the screen is
 * never left for good. */

#include "gs.h"
#include "ink.h"
#include "math.h"
#include "bootscreen.h"

/* Colours (designs.html and design-notes.md) */
#define BACKGROUND  INK_HEX(0x1c1c24)      /* the startup screen */
#define DISK        INK_HEX(0x3a3a46)      /* the badge's body, and the bar's track */
#define SHUTTER     INK_HEX(0x9aa0a8)
#define NAME_COLOUR INK_HEX(0xffffff)

static const ink_colour rainbow[6] = {
    INK_HEX(0x61bb46), INK_HEX(0xfdb827), INK_HEX(0xf5821f),   /* green, yellow, orange */
    INK_HEX(0xe03a3e), INK_HEX(0x963d97), INK_HEX(0x009ddc),   /* red, purple, blue */
};

/* The mock-up's units become points: its "GS/OS 64" is 16 units high, and
 * ours is 26 points (NAME_SIZE), so everything is scaled to match. */
#define MOCK          (26.0f / 16)
/* The badge is drawn at 0.8 of the mock-up's scale there. */
#define BADGE_UNIT    (0.8f * MOCK)        /* points per badge unit: 1.3 */

/* Where things sit, from the centre of the screen, in points. */
#define BADGE_Y       (-13 * MOCK)         /* the badge's centre */
#define NAME_Y        (47 * MOCK)          /* the name's baseline */
#define BAR_WIDTH     (120 * MOCK)         /* 195 points */
#define BAR_HEIGHT    (4 * MOCK)           /* 6.5, drawn as 7 points */
#define BAR_Y         (63 * MOCK)          /* the bar's top */

/* Ada.64 is drawn on a grid of whole dots at 13 points and twice that, so
 * the name is 26 points (Paul's choice), where every stroke is sharp. */
#define FONT_PATH     "System/Fonts/Ada.64"
#define NAME_SIZE     26.0f

#define FADE_STEPS    30
#define FADE_MS       500
#define QUIET_MS      60000                /* init silent this long: fade anyway */

/* Straight edges sit on whole points, so they're crisp at 1080p. */
static float whole(float v) { return floorf(v + 0.5f); }

static ink_canvas canvas;
static float cx, cy;                       /* the middle of the screen, in points */

/* ---- The badge ---- */

/* A slim 3.5-inch disk with a six-stripe rainbow label, and a big round
 * bite from its top-right corner that cuts into the shutter. In badge
 * units (as in the mock-up), the disk is 72 wide and 80 high, centred on
 * (bx, by); 1 unit is `u` points. */
static void draw_badge(float bx, float by, float u)
{
    ink_canvas *c = &canvas;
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

/* ---- The name ---- */

static void draw_name(void)
{
    struct gs_volume_info vol;
    char root[300] = "/", path[512];
    if (gs_volume(&vol) == GS_OK)
        strlcat(root, vol.name, sizeof(root));
    path_join(path, sizeof(path), root, FONT_PATH);

    char why[80];
    ink_font *font = ink_open_font(path, why, sizeof(why));
    if (!font) {
        /* Ada.64 is the system font, so there's nothing to fall back on:
         * the screen just goes without its name, and says why. */
        printf(C_GREY "  [bootscreen] %s %s, so the name isn't shown" C_RESET "\n", FONT_PATH, why);
        return;
    }
    const char *name = "GS/OS 64";
    float w = ink_text_width(font, NAME_SIZE, name);
    ink_text(&canvas, font, NAME_SIZE, whole(cx - w / 2), whole(cy + NAME_Y), name, NAME_COLOUR);
    ink_dispose_font(font);
}

/* ---- The bar ---- */

static float bar_x, bar_y, bar_w, bar_h;
static ink_path *bar_track;                /* the rounded track: the fill stays inside it */

static void draw_empty_bar(void)
{
    bar_x = whole(cx - BAR_WIDTH / 2);
    bar_y = whole(cy + BAR_Y);
    bar_w = whole(BAR_WIDTH);
    bar_h = whole(BAR_HEIGHT);
    bar_track = ink_new_path();
    if (!bar_track)
        return;
    ink_add_round_rect(bar_track, bar_x, bar_y, bar_w, bar_h, BAR_HEIGHT / 2);
    ink_fill_path(&canvas, bar_track, DISK);
}

/* Fill the bar to `amount` (0 to 1): six fixed bands, green to blue, each
 * a sixth of the bar, uncovered left to right. */
static void fill_bar(float amount)
{
    if (!bar_track)
        return;
    if (amount > 1)
        amount = 1;
    float end = bar_x + bar_w * amount;
    ink_path *band = ink_new_path();
    if (!band)
        return;
    for (int i = 0; i < 6; i++) {
        /* Band edges on whole points, so neighbouring bands meet cleanly. */
        float from = whole(bar_x + bar_w * i / 6), to = whole(bar_x + bar_w * (i + 1) / 6);
        if (from >= end)
            break;
        if (to > end)
            to = end;
        ink_clear_path(band);
        ink_add_rect(band, from, bar_y, to - from, bar_h);
        ink_fill_within(&canvas, band, bar_track, rainbow[i]);
    }
    ink_dispose_path(band);
}

/* ---- Showing, and the fade ---- */

static void show_changes(void)
{
    int x, y, w, h;
    if (ink_take_changed(&canvas, &x, &y, &w, &h))
        gs_screen_show((u32)x, (u32)y, (u32)w, (u32)h);
}

/* Dim the whole picture to black, a step at a time, over FADE_MS. Each
 * step is worked out from the picture as it was, so the colours stay true
 * all the way down. Steps the CPU can't keep up with are skipped, so the
 * fade takes the same time anyway. */
static void fade(void)
{
    u64 dots = (u64)canvas.height * canvas.stride;
    u32 *was = malloc(dots * 4);
    if (was)
        memcpy(was, canvas.pixels, dots * 4);
    u64 start = gs_uptime();
    for (int step = 1; step <= FADE_STEPS; step++) {
        u64 due = start + (u64)FADE_MS * step / FADE_STEPS;
        u64 now = gs_uptime();
        if (now < due)
            gs_sleep(due - now);
        else if (step < FADE_STEPS && now >= start + (u64)FADE_MS * (step + 1) / FADE_STEPS)
            continue;                      /* behind: skip to the next step */
        u32 keep = (u32)(256 * (FADE_STEPS - step) / FADE_STEPS);   /* 256 = all of it */
        for (u64 i = 0; i < dots; i++) {
            u32 p = was ? was[i] : canvas.pixels[i];
            u32 r = ((p >> 16) & 0xff) * keep >> 8, g = ((p >> 8) & 0xff) * keep >> 8, b = (p & 0xff) * keep >> 8;
            canvas.pixels[i] = 0xff000000u | r << 16 | g << 8 | b;
        }
        gs_screen_show(0, 0, (u32)canvas.width, (u32)canvas.height);
    }
    free(was);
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
    /* Open the letterbox straight away, so init's first message waits
     * here while we draw. */
    int box = gs_box_open(BOOTSCREEN_BOX, GS_POST_SYSTEM);
    if (box < 0)
        printf(C_RED "  [bootscreen] can't open its letterbox: %s" C_RESET "\n", gs_error_text(box));

    ink_canvas_init(&canvas, (u32 *)screen.pixels, (int)screen.width, (int)screen.height,
                    (int)(screen.row_bytes / 4), (int)screen.scale);
    cx = whole(ink_width(&canvas) / 2);
    cy = whole(ink_height(&canvas) / 2);

    ink_fill(&canvas, BACKGROUND);
    draw_badge(cx, cy + BADGE_Y, BADGE_UNIT);
    draw_name();
    draw_empty_bar();
    show_changes();

    /* Fill the bar as init reports; done when the last step is. */
    while (box >= 0) {
        struct gs_message m;
        int n = gs_box_collect(box, &m, QUIET_MS);
        if (n == GS_ERR_NO_MESSAGE)
            break;                     /* init has gone quiet: don't stay for ever */
        if (n < (int)sizeof(struct bootscreen_progress))
            continue;
        struct bootscreen_progress p;
        memcpy(&p, m.data, sizeof(p));
        if (p.steps == 0)
            continue;
        fill_bar((float)p.step / (float)p.steps);
        show_changes();
        if (p.step >= p.steps)
            break;
    }

    fade();
    ink_dispose_path(bar_track);
    if (box >= 0)
        gs_box_close(box);
    gs_screen_close();                 /* black stays on screen */
    return 0;
}
