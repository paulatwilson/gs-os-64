/* windowtest: three plain windows, to try the window server (Phase 4,
 * stage 6, piece 2). Temporary, like tbdemo: real programs get windows
 * through the Toolbox from piece 3.
 *
 * Each window draws its inside with Ink into its two pictures (shares
 * given to the window server). It shows how many clicks it has had, a
 * dot where the last one landed, the keys typed into it, and whether
 * it's at the front. The close box closes a window; the program ends
 * when the last one has gone.
 *
 * Resizing (piece 3, step 4): Window 1 resizes by the point, Window 2
 * keeps its size, and Window 3 resizes by whole cells of 8 by 16 points,
 * as Toolbox windows will. Each shows its size and how long the last
 * resize took to make its two new pictures. Tab makes it pretend to be
 * a slow program (a second's wait before each resize), to see the old
 * picture kept in place while it catches up.
 *
 * Zooming (step 4, bit 3): Window 1 gives its own zoomed size (500 by
 * 300 points); Window 3 zooms to the most it may be (its largest);
 * Window 2, a fixed size, has no zoom box.
 *
 * Drag and drop (desktop-spec, "Drag and drop", bit 1): each window has a
 * chip, its colour with its name, at the top right. Press on it and move
 * 4 points to drag it, as a pretend file named after the window. Windows
 * 1 and 3 take drops (a move, or a copy with the system key held) and
 * show what came; Window 2 says no. The window it came from shows how
 * the drag ended. */

#include "gs.h"
#include "ink.h"
#include "windowserver.h"
#include "keyboard.h"

#define WINDOWS 3
#define BELL_BOX 0

/* Sizes are the inside's, in points. Window 3's are 20 + 8 a cell across
 * and 4 + 16 a cell down. */
static const struct {
    const char *title; u32 w, h; ink_colour colour;
    struct ws_size_rules rules;          /* step 0: a fixed size */
} specs[WINDOWS] = {
    { "Window 1", 360, 220, INK_HEX(0x2f6b3a), { 0, 0, 1, 1, 0, 0, 240, 140, 0, 0, 500, 300 } },
    { "Window 2", 320, 200, INK_HEX(0x6b3a2f), { 0 } },
    { "Window 3", 420, 260, INK_HEX(0x2f4a6b), { 0, 0, 8, 16, 20, 4, 260, 132, 640, 484, 0, 0 } },
};

struct win {
    struct gs_window w;
    bool open, front, dirty;
    int clicks;
    float dot_x, dot_y;                  /* points, -1 if no click yet */
    char typed[40];
    u32 want_w, want_h;                  /* dots: the size the window server gave it */
    u64 resize_ms;                       /* how long the last resize took; 0 none yet */
    bool pressed;                        /* the chip is pressed, no drag yet */
    i32 press_x, press_y;                /* where, in dots */
    bool over;                           /* a drag is over it, and it said yes */
    char dropped[120];                   /* what was dropped on it last */
    char drag_end[40];                   /* how its own last drag ended */
};

#define CHIP_W 70                        /* the chip, in points, from the inside's top right */
#define CHIP_H 26
#define CHIP_IN 18
#define DRAG_AFTER 4                     /* points moved before a press becomes a drag */

static struct win wins[WINDOWS];
static ink_font *font;
static bool slow;                        /* Tab: wait a second before each resize */

static void draw(int i)
{
    struct win *v = &wins[i];
    if (v->want_w && (v->want_w != v->w.width || v->want_h != v->w.height)) {
        if (slow)
            gs_sleep(1000);
        u64 started = gs_uptime();
        if (gs_window_resize(&v->w, v->want_w, v->want_h) == GS_OK)
            v->resize_ms = gs_uptime() - started + 1;    /* 1 so 0 ms still shows */
    }
    int b = gs_window_back(&v->w);
    if (b < 0)
        return;                          /* both busy: wait for WS_FREE */
    ink_canvas c;
    ink_canvas_init(&c, v->w.pictures[b], (int)v->w.width, (int)v->w.height, (int)v->w.width, (int)v->w.scale);
    ink_fill(&c, specs[i].colour);
    float w = (float)(v->w.width / v->w.scale), h = (float)(v->w.height / v->w.scale);
    ink_round_rect(&c, 12, 12, w - 24, 34, 6, INK_HEX(0x000000) & 0x40ffffff);
    if (font) {
        char line[80];
        ink_text(&c, font, 26, 20, 40, specs[i].title, INK_HEX(0xffffff));
        snprintf(line, sizeof(line), "%s  ·  clicks: %d", v->front ? "at the front" : "at the back", v->clicks);
        ink_text(&c, font, 13, 20, 72, line, INK_HEX(0xe6e6ee));
        snprintf(line, sizeof(line), "typed: %s", v->typed);
        ink_text(&c, font, 13, 20, 94, line, INK_HEX(0xe6e6ee));
        const struct ws_size_rules *r = &specs[i].rules;
        if (r->step_w) {
            if (r->step_w > 1)
                snprintf(line, sizeof(line), "size: %d by %d points  \xc2\xb7  %d by %d cells", (int)w, (int)h,
                         (int)((w - r->base_w) / r->step_w), (int)((h - r->base_h) / r->step_h));
            else
                snprintf(line, sizeof(line), "size: %d by %d points", (int)w, (int)h);
            ink_text(&c, font, 13, 20, 116, line, INK_HEX(0xe6e6ee));
            if (v->resize_ms) {
                snprintf(line, sizeof(line), "last resize: %d ms for two %d KB pictures",
                         (int)(v->resize_ms - 1), (int)((u64)v->w.width * v->w.height * 4 / 1024));
                ink_text(&c, font, 13, 20, 138, line, INK_HEX(0xe6e6ee));
            }
        }
        ink_text(&c, font, 13, 20, h - 14,
                 !r->step_w ? "This one keeps its size." :
                 slow ? "Slow: on (Tab to switch). Drag the grip to resize." :
                 "Drag the grip in the corner to resize. Tab: slow.",
                 INK_HEX(0xc8c8d4));
    }
    float cx = w - CHIP_W - CHIP_IN, cy = 16;
    ink_round_rect(&c, cx - 2, cy - 2, CHIP_W + 4, CHIP_H + 4, 7, INK_HEX(0xffffff));
    ink_round_rect(&c, cx, cy, CHIP_W, CHIP_H, 5, specs[i].colour);
    if (font) {
        char chip[12];
        snprintf(chip, sizeof(chip), "chip %d", i + 1);
        ink_text(&c, font, 13, cx + 12, cy + 18, chip, INK_HEX(0xffffff));
        if (v->dropped[0])
            ink_text(&c, font, 13, 20, h - 58, v->dropped, INK_HEX(0xffffff));
        if (v->drag_end[0])
            ink_text(&c, font, 13, 20, h - 36, v->drag_end, INK_HEX(0xffffff));
    }
    if (v->over)                         /* lit while a drag it takes is over it */
        for (float k = 0; k < 3; k++) {
            ink_rect(&c, k, k, w - 2 * k, 1, INK_HEX(0xffffff));
            ink_rect(&c, k, h - 1 - k, w - 2 * k, 1, INK_HEX(0xffffff));
            ink_rect(&c, k, k, 1, h - 2 * k, INK_HEX(0xffffff));
            ink_rect(&c, w - 1 - k, k, 1, h - 2 * k, INK_HEX(0xffffff));
        }
    if (v->dot_x >= 0)
        ink_circle(&c, v->dot_x, v->dot_y, 6, INK_HEX(0xffffff));
    gs_window_show(&v->w, b, 0, 0, (i32)v->w.width, (i32)v->w.height);
    v->dirty = false;
}

/* The chip, faded, under the pointer: drawn with Ink into the drag's
 * picture, held where it was pressed. */
static void start_drag(struct win *v)
{
    int me = (int)(v - wins);
    u32 s = v->w.scale, pw = (CHIP_W + 4) * s, ph = (CHIP_H + 4) * s;
    float cx = (float)(v->w.width / s) - CHIP_W - CHIP_IN;
    i32 hot_x = v->press_x - (i32)((cx - 2) * (float)s), hot_y = v->press_y - (i32)(14 * s);
    gs_drag *d = gs_drag_new(pw, ph, hot_x, hot_y);
    if (!d)
        return;
    ink_canvas c;
    ink_canvas_init(&c, gs_drag_picture(d), (int)pw, (int)ph, (int)pw, (int)s);
    ink_round_rect(&c, 0, 0, CHIP_W + 4, CHIP_H + 4, 7, INK_HEX(0xffffff) & 0xb0ffffff);
    ink_round_rect(&c, 2, 2, CHIP_W, CHIP_H, 5, specs[me].colour & 0xb0ffffff);
    if (font) {
        char chip[12];
        snprintf(chip, sizeof(chip), "chip %d", me + 1);
        ink_text(&c, font, 13, 14, 20, chip, INK_HEX(0xffffff) & 0xb0ffffff);
    }
    char path[48];
    snprintf(path, sizeof(path), "/Pretend/%s chip", specs[me].title);
    gs_drag_add_file(d, path, NULL);
    gs_window_drag(&v->w, d);
}

static void event(struct win *v, const struct ws_event *e)
{
    if (gs_window_note(&v->w, e))
        return;
    switch (e->kind) {
    case WS_FRONT: v->front = true; break;
    case WS_BACK:  v->front = false; break;
    case WS_RESIZED:
        v->want_w = (u32)e->x;
        v->want_h = (u32)e->y;
        break;
    case WS_BUTTON_DOWN: {
        v->clicks++;
        v->dot_x = (float)e->x / v->w.scale;
        v->dot_y = (float)e->y / v->w.scale;
        float wd = (float)(v->w.width / v->w.scale);
        float cx = wd - CHIP_W - CHIP_IN;
        v->pressed = e->code == 1 && v->dot_x >= cx && v->dot_x < cx + CHIP_W && v->dot_y >= 16 &&
                     v->dot_y < 16 + CHIP_H;
        v->press_x = e->x;
        v->press_y = e->y;
        break;
    }
    case WS_BUTTON_UP:
        v->pressed = false;
        return;
    case WS_MOVED: {
        i32 far = DRAG_AFTER * (i32)v->w.scale;
        if (!v->pressed || (e->x - v->press_x < far && v->press_x - e->x < far &&
                            e->y - v->press_y < far && v->press_y - e->y < far))
            return;
        v->pressed = false;              /* one drag a press */
        start_drag(v);
        return;
    }
    case WS_DRAG_OVER: {
        /* Window 2 says no; the others move, or copy with the system key. */
        int me = (int)(v - wins);
        u32 answer = me == 1 ? WS_DRAG_NO : (e->mods & GS_MOD_SYSTEM) ? WS_DRAG_COPY : WS_DRAG_MOVE;
        gs_window_drag_answer(&v->w, e->code, answer);
        if (v->over == (answer != WS_DRAG_NO))
            return;
        v->over = answer != WS_DRAG_NO;
        break;
    }
    case WS_DRAG_LEFT:
        if (!v->over)
            return;
        v->over = false;
        break;
    case WS_DROP: {
        struct gs_drop d;
        if (gs_drop_open(e, &d) != GS_OK) {
            snprintf(v->dropped, sizeof(v->dropped), "a drop came, but its list couldn't be read");
            break;
        }
        const char *path = gs_drop_file(&d, 0, NULL);
        snprintf(v->dropped, sizeof(v->dropped), "dropped (%s, %u item%s): %s",
                 d.how == WS_DRAG_COPY ? "copy" : "move", d.count, d.count == 1 ? "" : "s",
                 path ? path : "?");
        gs_drop_close(&d);
        break;
    }
    case WS_DRAG_DONE:
        snprintf(v->drag_end, sizeof(v->drag_end), "my last drag: %s",
                 e->x == WS_DRAG_MOVE ? "moved" : e->x == WS_DRAG_COPY ? "copied" : "nobody took it");
        break;
    case WS_KEY:
        for (int k = 0; k < e->count; k++) {
            u32 ch = e->chars[k];
            usize len = strlen(v->typed);
            if (ch == '\t') {
                slow = !slow;
                for (int k2 = 0; k2 < WINDOWS; k2++)
                    wins[k2].dirty = true;
            } else if (ch == '\r') {
                v->typed[0] = '\0';
            } else if (ch == 8 || ch == 127) {
                while (len > 0 && (v->typed[len - 1] & 0xc0) == 0x80)
                    len--;                       /* back over a whole UTF-8 letter */
                if (len > 0)
                    v->typed[len - 1] = '\0';
            } else if (ch >= 32 && len + 5 < sizeof(v->typed)) {
                len += (usize)gs_utf8(ch, v->typed + len);
                v->typed[len] = '\0';
            }
        }
        break;
    case WS_REFUSED: {
        static bool said;
        if (!said)
            printf("windowtest: the window server refused its windows: windows need the desktop\n"
                   "(Desktop mode, on the screen).\n");
        said = true;
    }
        /* fall through */
    case WS_CLOSE:
        gs_window_close(&v->w);
        v->open = false;
        return;
    default:
        return;
    }
    v->dirty = true;
}

int main(void)
{
    struct gs_user_info me;
    gs_get_user(&me);
    char box_name[GS_BOX_NAME];
    snprintf(box_name, sizeof(box_name), "%s/windowtest", me.name);
    int box = gs_box_open(box_name, GS_POST_SAME_USER);
    if (box < 0) {
        printf("windowtest: can't open its letterbox: %s\n", gs_error_text(box));
        return 1;
    }
    gs_box_bell(box, BELL_BOX);

    struct gs_volume_info vol;
    char path[300], why[120];
    gs_volume(&vol);
    snprintf(path, sizeof(path), "/%s/System/Fonts/Ada.64", vol.name);
    font = ink_open_font(path, why, sizeof(why));

    int open = 0;
    for (int i = 0; i < WINDOWS; i++) {
        int err = gs_window_new(&wins[i].w, box_name, (u32)i, specs[i].title, specs[i].w, specs[i].h,
                                WS_PLACE_ANY, 0, 0);
        if (err) {
            printf("windowtest: can't open a window: %s\n", gs_error_text(err));
            break;
        }
        wins[i].open = true;
        wins[i].dot_x = -1;
        if (specs[i].rules.step_w) {
            struct ws_size_rules r = specs[i].rules;
            gs_window_size_rules(&wins[i].w, &r);
        }
        draw(i);
        open++;
    }

    while (open) {
        gs_bell_wait(GS_BELL(BELL_BOX), GS_FOREVER);
        struct gs_message m;
        while (gs_box_collect(box, &m, 0) >= 0) {
            u32 window;
            struct ws_event ev[WS_WINDOW_EVENTS_MAX];
            int n = gs_window_events(&m, &window, ev);
            if (n < 0 || window >= WINDOWS || !wins[window].open)
                continue;
            for (int k = 0; k < n && wins[window].open; k++)
                event(&wins[window], &ev[k]);
        }
        open = 0;
        for (int i = 0; i < WINDOWS; i++) {
            if (!wins[i].open)
                continue;
            open++;
            if (wins[i].dirty)
                draw(i);
        }
    }
    return 0;
}
