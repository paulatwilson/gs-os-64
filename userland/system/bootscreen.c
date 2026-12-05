/* bootscreen: the startup screen. The first thing init starts.
 *
 * GS/OS 64 always starts with the same screen: dark, the disk badge in
 * the centre, "GS/OS 64" beneath in our font, Ada.64, and a slim rainbow
 * bar that fills as init starts things. When start-up is done, the screen
 * fades to black. (docs/desktop-spec.md, "How GS/OS 64 starts".)
 *
 *   1. Open the screen and our letterbox, "bootscreen" (only the system
 *      may post to it, so only init moves the bar).
 *   2. Show the empty screen for a moment, then fade in the badge, the
 *      name and the empty bar (Paul's design). Right after the 4 of
 *      "GS/OS 64", the cursor from Ada.64 (U+F814, the Apple IIe's
 *      checkerboard) flashes twice a second, like a computer waiting to
 *      be typed at (Paul's idea).
 *   3. Each message from init says how far start-up has got (step 3 of 5,
 *      say), and the bar glides there at a steady speed, so the filling
 *      can be seen: real progress, never ahead of init. The bar is six
 *      fixed bands, green to blue, uncovered left to right (Paul's
 *      choice). About a second after the logo starts to come up, the
 *      boot chime plays.
 *   4. When the last step is done and the bar has caught up, fade to
 *      black: 30 steps over half a second. The fade waits for the chime
 *      to finish, so the sound is never cut short.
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

/* The cursor: Ada.64's U+F814, in UTF-8. On for a quarter of a second,
 * off for a quarter, so it flashes twice a second. */
#define CURSOR        "\xEF\xA0\x94"
#define CURSOR_CODE   0xF814
#define BLINK_MS      250

/* The animation (Paul's design): the screen comes up empty for a moment,
 * then the logo fades in; the bar glides, at a steady speed, to wherever
 * init has got to. Frames every 20 ms (50 a second). */
#define EMPTY_MS      300
#define FADE_IN_MS    700
#define BAR_FILL_MS   1500.0f              /* empty to full, gliding */
#define FRAME_MS      20

/* The boot chime: it starts about a second after the logo begins to come
 * up (the spec's sequence), and the fade waits for it to end. */
#define CHIME_START_MS 1000
#define CHIME_MS       2000                /* the silent chime's length */
#define CHIME_PATH     "System/Sounds/Startup"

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

/* A file in the system, by its full path: "/Hard Disk/System/...". */
static void system_path(char *path, usize size, const char *in_system)
{
    struct gs_volume_info vol;
    char root[300] = "/";
    if (gs_volume(&vol) == GS_OK)
        strlcat(root, vol.name, sizeof(root));
    path_join(path, size, root, in_system);
}

/* ---- The name and the cursor ---- */

static ink_font *font;                     /* Ada.64, kept open for the cursor */
static float cursor_x, cursor_y;           /* the cursor's place: left edge, baseline */
static bool has_cursor, cursor_on;

static void draw_name(void)
{
    char path[512];
    system_path(path, sizeof(path), FONT_PATH);

    char why[80];
    font = ink_open_font(path, why, sizeof(why));
    if (!font) {
        /* Ada.64 is the system font, so there's nothing to fall back on:
         * the screen just goes without its name, and says why. */
        printf(C_GREY "  [bootscreen] %s %s, so the name isn't shown" C_RESET "\n", FONT_PATH, why);
        return;
    }
    const char *name = "GS/OS 64";
    float w = ink_text_width(font, NAME_SIZE, name);
    float x = whole(cx - w / 2), y = whole(cy + NAME_Y);
    ink_text(&canvas, font, NAME_SIZE, x, y, name, NAME_COLOUR);

    /* The cursor goes in the next letter's place, straight after the 4.
     * The name stays centred on its own, so the cursor doesn't shift it.
     * The name's width is whole points, so the cursor's edges stay sharp. */
    has_cursor = ink_font_has(font, CURSOR_CODE);
    cursor_x = x + w;
    cursor_y = y;
}

/* Show the cursor, or put the background back where it was. */
static void draw_cursor(bool on)
{
    if (!has_cursor)
        return;
    cursor_on = on;
    if (on) {
        ink_text(&canvas, font, NAME_SIZE, cursor_x, cursor_y, CURSOR, NAME_COLOUR);
    } else {
        float ascent, descent, width = ink_text_width(font, NAME_SIZE, CURSOR);
        ink_font_metrics(font, NAME_SIZE, &ascent, &descent, NULL);
        ink_rect(&canvas, cursor_x, floorf(cursor_y - ascent), width,
                 ceilf(cursor_y + descent) - floorf(cursor_y - ascent), BACKGROUND);
    }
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

static u64 blink;                          /* when the cursor next changes */

/* Turn the cursor on or off, if it's due. */
static void flash_cursor(u64 now)
{
    if (!has_cursor || now < blink)
        return;
    draw_cursor(!cursor_on);
    blink += BLINK_MS;
    if (blink <= now)                  /* fell behind: keep in step, don't rush */
        blink = now + BLINK_MS;
}

/* ---- Fading in ---- */

/* The screen comes up empty, then the badge, the name, the cursor and the
 * empty bar fade in over FADE_IN_MS. They're drawn first into a picture
 * of their own, then mixed into the screen a little more each frame,
 * from the background colour to the picture. Only the area they cover is
 * mixed and shown. If there's no memory for the picture, they just
 * appear. */
static u32 mix(u32 from, u32 to, u32 k)    /* k: 0 = from, 256 = to */
{
    u32 r = (((from >> 16) & 0xff) * (256 - k) + ((to >> 16) & 0xff) * k) >> 8;
    u32 g = (((from >> 8) & 0xff) * (256 - k) + ((to >> 8) & 0xff) * k) >> 8;
    u32 b = ((from & 0xff) * (256 - k) + (to & 0xff) * k) >> 8;
    return 0xff000000u | r << 16 | g << 8 | b;
}

static void draw_picture(void)
{
    draw_badge(cx, cy + BADGE_Y, BADGE_UNIT);
    draw_name();
    draw_cursor(true);
    draw_empty_bar();
}

static void fade_in(struct gs_screen_info *screen)
{
    int stride = (int)(screen->row_bytes / 4);
    u64 dots = (u64)screen->height * (u64)stride;
    u32 *screen_dots = (u32 *)screen->pixels;
    u32 *picture = malloc(dots * 4);
    if (!picture) {
        draw_picture();                /* straight onto the screen */
        show_changes();
        return;
    }
    /* Draw the picture off screen, and note the area it covers. */
    for (u64 i = 0; i < dots; i++)
        picture[i] = BACKGROUND;
    ink_canvas_init(&canvas, picture, (int)screen->width, (int)screen->height, stride, (int)screen->scale);
    draw_picture();
    int x, y, w, h;
    bool any = ink_take_changed(&canvas, &x, &y, &w, &h);

    if (any) {
        u64 start = gs_uptime();
        for (;;) {
            u64 now = gs_uptime();
            u32 k = now >= start + FADE_IN_MS ? 256 : (u32)(256 * (now - start) / FADE_IN_MS);
            k = k * k / 256;           /* ease in: slow at first, like a screen warming up */
            for (int row = y; row < y + h; row++) {
                u32 *from = picture + (u64)row * stride, *to = screen_dots + (u64)row * stride;
                for (int col = x; col < x + w; col++)
                    to[col] = mix(BACKGROUND, from[col], k);
            }
            gs_screen_show((u32)x, (u32)y, (u32)w, (u32)h);
            if (k >= 256)
                break;
            gs_sleep(FRAME_MS);
        }
    }
    free(picture);
    /* From now on, draw straight onto the screen, which now matches. */
    ink_canvas_init(&canvas, screen_dots, (int)screen->width, (int)screen->height, stride, (int)screen->scale);
}

/* ---- The chime ---- */

/* Start the boot chime (System/Sounds/Startup, a WAV) and say how long
 * it rings, in ms. With no sound card, or a chime that can't be played,
 * a silent chime of CHIME_MS stands in (Paul's choice), so the startup
 * screen stays up just as long, and says why on the system console. */
static u64 start_chime(void)
{
    char path[512];
    system_path(path, sizeof(path), CHIME_PATH);
    u64 ms;
    int err = gs_play_sound(path, &ms);
    if (err == GS_OK)
        return ms;
    struct gs_file_info info;
    if (err == GS_ERR_NOT_FOUND && gs_info(path, &info) == GS_OK)
        return CHIME_MS;                   /* no sound card: quietly silent */
    printf(C_GREY "  [bootscreen] the chime can't play: %s" C_RESET "\n", gs_error_text(err));
    return CHIME_MS;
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
    /* Open the letterbox straight away, so init's messages wait here
     * while we draw. */
    int box = gs_box_open(BOOTSCREEN_BOX, GS_POST_SYSTEM);
    if (box < 0)
        printf(C_RED "  [bootscreen] can't open its letterbox: %s" C_RESET "\n", gs_error_text(box));

    ink_canvas_init(&canvas, (u32 *)screen.pixels, (int)screen.width, (int)screen.height,
                    (int)(screen.row_bytes / 4), (int)screen.scale);
    cx = whole(ink_width(&canvas) / 2);
    cy = whole(ink_height(&canvas) / 2);

    /* 1. The empty screen, for a moment. */
    ink_fill(&canvas, BACKGROUND);
    show_changes();
    u64 up = gs_uptime();
    gs_sleep(EMPTY_MS);

    /* 2. The badge, the name and the cursor fade in. */
    fade_in(&screen);

    /* 3. Then, all at once: the cursor flashes, the chime rings about a
     * second after the logo came up, and the bar glides to wherever init
     * has got to. The bar moves at a steady speed (empty to full in
     * BAR_FILL_MS), so its filling can be seen; it never runs ahead of
     * init. The screen fades out once start-up is done, the bar has
     * caught up and the chime has finished. Whichever comes next decides
     * how long to wait for a message. */
    u64 now = gs_uptime(), heard = now, last_frame = now;
    u64 chime_at = up + EMPTY_MS + CHIME_START_MS, chime_ends = 0;
    bool chimed = false, done = box < 0;
    float target = 0, shown = 0;
    blink = now + BLINK_MS;
    for (;;) {
        now = gs_uptime();
        if (!done && now >= heard + QUIET_MS)
            done = true;               /* init has gone quiet: don't stay for ever */
        if (!chimed && now >= chime_at) {
            chime_ends = now + start_chime();
            chimed = true;
        }
        if (shown < target) {
            shown += (float)(now - last_frame) / BAR_FILL_MS;
            if (shown > target)
                shown = target;
            ink_fill_path(&canvas, bar_track, DISK);
            fill_bar(shown);
        }
        last_frame = now;
        flash_cursor(now);
        show_changes();
        if (done && shown >= target && chimed && now >= chime_ends) {
            /* The card may be a moment behind the clock: let it finish. */
            i64 left = gs_sound_left();
            if (left <= 0)
                break;
            chime_ends = now + (u64)left;
        }

        /* Wait for a message until the next thing is due. */
        u64 until = done ? ~0ULL : heard + QUIET_MS;
        if (has_cursor && blink < until)
            until = blink;
        if (shown < target && now + FRAME_MS < until)
            until = now + FRAME_MS;
        if (!chimed && chime_at < until)
            until = chime_at;
        if (chimed && chime_ends < until)
            until = chime_ends;
        u64 wait = until > now ? until - now : 0;
        if (done || box < 0) {
            if (wait)
                gs_sleep(wait);
            continue;
        }
        struct gs_message m;
        int n = gs_box_collect(box, &m, wait);
        if (n < 0)
            continue;                  /* nothing yet: something else is due */
        heard = gs_uptime();
        if (n < (int)sizeof(struct bootscreen_progress))
            continue;
        struct bootscreen_progress p;
        memcpy(&p, m.data, sizeof(p));
        if (p.steps == 0)
            continue;
        float amount = (float)p.step / (float)p.steps;
        if (amount > 1)
            amount = 1;
        if (amount > target)
            target = amount;
        if (p.step >= p.steps)
            done = true;
    }

    /* 4. Fade to black, give the screen back, and end. */
    fade();
    ink_dispose_path(bar_track);
    if (font)
        ink_dispose_font(font);
    if (box >= 0)
        gs_box_close(box);
    gs_screen_close();                 /* black stays on screen */
    return 0;
}
