/* The part every screen saver shares (saver.h): borrowing the screen,
 * the frames, and waking up, which always asks for the person's password
 * (Paul's choice, 7 Dec 2026). Login checks it; this only asks.
 *
 * Arguments: the saver's name, then the person's (for the box). */

#include "saver.h"
#include "windowserver.h"
#include "loginwindow.h"
#include "keyboard.h"
#include "toolbox.h"                      /* GS/OS's text cursor */

#define FRAME_MS     33                /* about 30 frames a second */
#define ASK_FOR_MS   30000             /* the box goes again after this long untouched */
#define WAKE_MOVE    12                /* points the pointer must move to wake it */
#define MAX_AREAS    96                /* more areas than this: the whole screen is sent */
#define PASSWORD_MAX 63
#define FONT_PATH    "System/Fonts/Ada.64"

#define PANEL   INK_HEX(0x2c2c38)
#define EDGE    INK_HEX(0x4a4a58)
#define TEXT    INK_HEX(0xe8e8ee)
#define GREY    INK_HEX(0x9a9aa8)
#define RED     INK_HEX(0xff6b6b)
#define BLUE    INK_HEX(0x009ddc)

static struct gs_screen_info screen;
static ink_canvas screen_canvas, base_canvas;
static u32 *base;
static struct saver s;

/* ---- Areas to wipe and to send ---- */

struct area { i32 x0, y0, x1, y1; };            /* in dots */
static struct area wipe[MAX_AREAS], drawn[MAX_AREAS];
static int wipe_count, drawn_count;
static bool wipe_all, drawn_all;

static bool to_dots(float x, float y, float w, float h, struct area *a)
{
    float k = (float)screen.scale;
    a->x0 = (i32)floorf(x * k) - 1;
    a->y0 = (i32)floorf(y * k) - 1;
    a->x1 = (i32)ceilf((x + w) * k) + 1;
    a->y1 = (i32)ceilf((y + h) * k) + 1;
    if (a->x0 < 0) a->x0 = 0;
    if (a->y0 < 0) a->y0 = 0;
    if (a->x1 > (i32)screen.width) a->x1 = (i32)screen.width;
    if (a->y1 > (i32)screen.height) a->y1 = (i32)screen.height;
    return a->x0 < a->x1 && a->y0 < a->y1;
}

static void add(struct area *list, int *count, bool *all, float x, float y, float w, float h)
{
    struct area a;
    if (*all || !to_dots(x, y, w, h, &a))
        return;
    if (*count == MAX_AREAS)
        *all = true;
    else
        list[(*count)++] = a;
}

void saver_changed(float x, float y, float w, float h) { add(wipe, &wipe_count, &wipe_all, x, y, w, h); }
void saver_drawn(float x, float y, float w, float h)   { add(drawn, &drawn_count, &drawn_all, x, y, w, h); }

static void copy_base(const struct area *a)
{
    u32 stride = screen.row_bytes / 4;
    for (i32 y = a->y0; y < a->y1; y++)
        memcpy((u32 *)screen.pixels + (u64)y * stride + a->x0, base + (u64)y * screen.width + a->x0,
               (u64)(a->x1 - a->x0) * 4);
}

static void show(const struct area *a)
{
    gs_screen_show((u32)a->x0, (u32)a->y0, (u32)(a->x1 - a->x0), (u32)(a->y1 - a->y0));
}

static struct area all_screen;

/* ---- Helpers ---- */

static u32 seed;

static u32 random32(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

float saver_random(void) { return (float)(random32() >> 8) / 16777216.0f; }
int saver_random_below(int n) { return n > 0 ? (int)(random32() % (u32)n) : 0; }

ink_colour saver_base_colour(float x, float y)
{
    i32 dx = (i32)(x * screen.scale), dy = (i32)(y * screen.scale);
    if (dx < 0 || dy < 0 || dx >= (i32)screen.width || dy >= (i32)screen.height)
        return SAVER_DARK;
    return base[(u64)dy * screen.width + dx] | 0xff000000u;
}

u32 *saver_copy_base(void)
{
    u32 *copy = malloc((u64)screen.width * screen.height * 4);
    if (copy)
        memcpy(copy, base, (u64)screen.width * screen.height * 4);
    return copy;
}

void saver_restore(const u32 *copy, float x, float y, float w, float h)
{
    /* Exactly the area, to the nearest dot: no margin, or a brick put
     * back would nick its neighbours' edges. */
    float k = (float)screen.scale;
    struct area a = { (i32)floorf(x * k + 0.5f), (i32)floorf(y * k + 0.5f),
                      (i32)floorf((x + w) * k + 0.5f), (i32)floorf((y + h) * k + 0.5f) };
    if (a.x0 < 0) a.x0 = 0;
    if (a.y0 < 0) a.y0 = 0;
    if (a.x1 > (i32)screen.width) a.x1 = (i32)screen.width;
    if (a.y1 > (i32)screen.height) a.y1 = (i32)screen.height;
    if (!copy || a.x0 >= a.x1 || a.y0 >= a.y1)
        return;
    for (i32 r = a.y0; r < a.y1; r++)
        memcpy(base + (u64)r * screen.width + a.x0, copy + (u64)r * screen.width + a.x0,
               (u64)(a.x1 - a.x0) * 4);
    saver_changed(x, y, w, h);
}

u32 *saver_take(float x, float y, float w, float h, int *w_dots, int *h_dots)
{
    i32 x0 = (i32)(x * screen.scale), y0 = (i32)(y * screen.scale);
    i32 dw = (i32)(w * screen.scale), dh = (i32)(h * screen.scale);
    if (dw <= 0 || dh <= 0)
        return NULL;
    u32 *piece = malloc((u64)dw * dh * 4);
    if (!piece)
        return NULL;
    for (i32 r = 0; r < dh; r++)
        for (i32 c = 0; c < dw; c++) {
            i32 sx = x0 + c, sy = y0 + r;
            piece[(u64)r * dw + c] = sx >= 0 && sy >= 0 && sx < (i32)screen.width && sy < (i32)screen.height
                ? base[(u64)sy * screen.width + sx] : SAVER_DARK;
        }
    *w_dots = dw;
    *h_dots = dh;
    return piece;
}

void saver_place(const u32 *piece, int w_dots, int h_dots, float x, float y, bool on_screen)
{
    if (!piece)
        return;
    i32 x0 = (i32)(x * screen.scale), y0 = (i32)(y * screen.scale);
    u32 stride = on_screen ? screen.row_bytes / 4 : screen.width;
    u32 *to = on_screen ? (u32 *)screen.pixels : base;
    for (i32 r = 0; r < h_dots; r++) {
        i32 ty = y0 + r;
        if (ty < 0 || ty >= (i32)screen.height)
            continue;
        for (i32 c = 0; c < w_dots; c++) {
            i32 tx = x0 + c;
            if (tx >= 0 && tx < (i32)screen.width)
                to[(u64)ty * stride + tx] = piece[(u64)r * w_dots + c];
        }
    }
    float k = (float)screen.scale;
    if (on_screen)
        saver_drawn(x, y, (float)w_dots / k, (float)h_dots / k);
    else
        saver_changed(x, y, (float)w_dots / k, (float)h_dots / k);
}

void saver_dim_base(ink_colour toward, int keep)
{
    ink_dim(&base_canvas, base, toward, keep);
    wipe_all = true;
}

void saver_pixels(ink_canvas *c, const char *const *rows, int count, float x, float y, float px,
                  const char *keys, const ink_colour *colours, bool flip)
{
    for (int r = 0; r < count; r++) {
        int n = (int)strlen(rows[r]);
        for (int k = 0; k < n; k++) {
            const char *p = strchr(keys, rows[r][k]);
            if (!p || rows[r][k] == '\0' || !(colours[p - keys] >> 24))
                continue;
            int col = flip ? n - 1 - k : k;
            ink_rect(c, x + col * px, y + r * px, px + 0.3f, px + 0.3f, colours[p - keys]);
        }
    }
}

/* ---- The password box ---- */

enum { PLAYING, ASKING, CHECKING };
static int phase = PLAYING;
static char password[PASSWORD_MAX + 1];
static int typed;
static u64 asked_at, shake_at;
static bool wrong;
static const char *person = "";
static float first_x = -1, first_y;

#define BOX_W 380
#define BOX_H 168

static void box_area(float *x, float *y)
{
    *x = floorf((s.w - BOX_W) / 2);
    *y = floorf((s.h - BOX_H) / 2);
}

static void centred(const char *text, float size, float cx, float y, ink_colour colour)
{
    if (s.font)
        ink_text(s.screen, s.font, size, cx - ink_text_width(s.font, size, text) / 2, y, text, colour);
}

static void draw_box(u64 now)
{
    float x, y;
    box_area(&x, &y);
    float shake = 0;
    if (shake_at && now - shake_at < 500)
        shake = 10 * sinf((float)(now - shake_at) / 500 * 6.2832f * 4) * (1 - (float)(now - shake_at) / 500);
    struct area a;
    if (to_dots(x - 24, y - 6, BOX_W + 48, BOX_H + 12, &a))
        copy_base(&a);
    x += floorf(shake);
    ink_round_rect(s.screen, x - 1, y - 1, BOX_W + 2, BOX_H + 2, 13, EDGE);
    ink_round_rect(s.screen, x, y, BOX_W, BOX_H, 12, PANEL);
    for (int i = 0; i < 6; i++)                    /* the six colours, as on the badge */
        ink_rect(s.screen, x + 24 + i * 12, y + 22, 12, 4, ink_rainbow[i]);
    char line[96], name[40];
    strlcpy(name, person, sizeof(name));
    if (name[0] >= 'a' && name[0] <= 'z')
        name[0] = (char)(name[0] - 'a' + 'A');      /* paul: Paul */
    snprintf(line, sizeof(line), "Welcome back%s%s", name[0] ? ", " : "", name);
    centred(line, 17, x + BOX_W / 2, y + 56, TEXT);
    centred(wrong ? "That's not it. Try again." : "Type your password to carry on.", 12,
            x + BOX_W / 2, y + 78, wrong ? RED : GREY);

    float fx = x + 40, fy = y + 94, fw = BOX_W - 80, fh = 30;
    ink_round_rect(s.screen, fx, fy, fw, fh, fh / 2, phase == CHECKING ? EDGE : BLUE);
    ink_round_rect(s.screen, fx + 1.5f, fy + 1.5f, fw - 3, fh - 3, fh / 2 - 1.5f, SAVER_DARK);
    int dots = typed > 24 ? 24 : typed;
    for (int i = 0; i < dots; i++)
        ink_circle(s.screen, fx + 18 + i * 13, fy + fh / 2, 4, phase == CHECKING ? GREY : TEXT);
    if (phase == ASKING && s.font) {
        /* GS/OS's text cursor (toolbox-spec, "The text cursor"), as the
         * login window's: lit while typing, then blinking in step. */
        float ascent, descent, gap;
        ink_font_metrics(s.font, 13, &ascent, &descent, &gap);
        if (descent < 0)
            descent = -descent;
        tb_draw_cursor(s.screen, fx + 14 + dots * 13, fy + fh / 2 + (ascent - descent) / 2, s.font, 13, TEXT);
    }
    centred(phase == CHECKING ? "Checking..." : "Return to unlock      Esc to go back", 11,
            x + BOX_W / 2, y + BOX_H - 18, GREY);
    if (to_dots(x - 24, y - 6, BOX_W + 48, BOX_H + 12, &a))
        show(&a);
}

static void hide_box(void)
{
    float x, y;
    box_area(&x, &y);
    saver_changed(x - 24, y - 6, BOX_W + 48, BOX_H + 12);
    memset(password, 0, sizeof(password));
    typed = 0;
    wrong = false;
    phase = PLAYING;
}

static void ask(void)
{
    if (phase == PLAYING) {
        phase = ASKING;
        wrong = false;
    }
    asked_at = gs_uptime();
    tb_cursor_typed();                             /* a key: the cursor stays lit */
}

static void send_password(void)
{
    struct login_message l;
    memset(&l, 0, sizeof(l));
    l.kind = LOGIN_UNLOCK;
    memcpy(l.password, password, sizeof(l.password) - 1);
    memset(password, 0, sizeof(password));
    typed = 0;
    if (gs_box_post(LOGIN_BOX, &l, sizeof(l)) == GS_OK)
        phase = CHECKING;
    memset(&l, 0, sizeof(l));
}

static void key(const struct ws_event *e)
{
    bool was_playing = phase == PLAYING;
    ask();
    if (phase != ASKING)
        return;
    if (e->code == GS_USB_ESCAPE) {
        if (!was_playing)
            hide_box();
        return;
    }
    if (e->code == GS_USB_RETURN || e->code == GS_USB_KEYPAD_ENTER) {
        if (typed)
            send_password();
        return;
    }
    if (e->code == GS_USB_BACKSPACE) {
        if (typed) {                               /* the last character, all its bytes */
            do
                typed--;
            while (typed && (password[typed] & 0xc0) == 0x80);
            memset(password + typed, 0, sizeof(password) - (usize)typed);
        }
        return;
    }
    if (e->mods & (GS_MOD_CTRL | GS_MOD_SYSTEM))
        return;
    for (int i = 0; i < e->count; i++) {
        u32 c = e->chars[i];
        char b[5];
        if (c < 32 || c == 127)
            continue;
        int n = gs_utf8(c, b);
        if (typed + n > PASSWORD_MAX)
            break;
        memcpy(password + typed, b, (usize)n);
        typed += n;
        wrong = false;
    }
}

static void events(const struct gs_message *m)
{
    struct windowserver_events letter;
    memset(&letter, 0, sizeof(letter));
    memcpy(&letter, m->data, m->length < sizeof(letter) ? m->length : sizeof(letter));
    u32 n = letter.count;
    if (n > WS_EVENTS_MAX || 2 * sizeof(u32) + n * sizeof(struct ws_event) > m->length)
        return;
    for (u32 i = 0; i < n; i++) {
        const struct ws_event *e = &letter.events[i];
        float px = (float)e->x / screen.scale, py = (float)e->y / screen.scale;
        switch (e->kind) {
        case WS_KEY:
            key(e);
            break;
        case WS_BUTTON_DOWN:
            ask();
            break;
        case WS_MOVED:
            if (first_x < 0)
                first_x = px, first_y = py;
            else if (fabsf(px - first_x) + fabsf(py - first_y) > WAKE_MOVE)
                ask();
            break;
        }
    }
}

/* ---- The frames ---- */

static void frame(float dt)
{
    s.t += dt;
    wipe_count = 0;
    wipe_all = false;
    for (int i = 0; i < drawn_count; i++)         /* last frame's drawing, wiped */
        wipe[wipe_count++] = drawn[i];
    wipe_all = drawn_all;
    saver_update(&s, dt);
    if (wipe_all)
        copy_base(&all_screen);
    else
        for (int i = 0; i < wipe_count; i++)
            copy_base(&wipe[i]);
    drawn_count = 0;
    drawn_all = false;
    saver_draw(&s);
    if (wipe_all || drawn_all || wipe_count + drawn_count > MAX_AREAS) {
        show(&all_screen);
        return;
    }
    for (int i = 0; i < wipe_count; i++)
        show(&wipe[i]);
    for (int i = 0; i < drawn_count; i++)
        show(&drawn[i]);
}

int main(int argc, char **argv)
{
    if (argc > 1)
        person = argv[1];
    int box = gs_box_open(SCREENSAVER_BOX, GS_POST_SYSTEM);
    if (box < 0) {
        printf(C_RED "  [screen saver] can't open its letterbox: %s" C_RESET "\n", gs_error_text(box));
        return 1;
    }
    int err = gs_borrow_screen(box, SCREENSAVER_BOX, &screen);
    if (err) {
        printf(C_RED "  [screen saver] can't use the screen: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }
    gs_box_bell(box, 0);
    ink_canvas_init(&screen_canvas, (u32 *)screen.pixels, (int)screen.width, (int)screen.height,
                    (int)(screen.row_bytes / 4), (int)screen.scale);
    base = malloc((u64)screen.width * screen.height * 4);
    if (!base) {
        printf(C_RED "  [screen saver] not enough memory" C_RESET "\n");
        return 1;
    }
    for (u32 y = 0; y < screen.height; y++)           /* the desktop, as it was */
        memcpy(base + (u64)y * screen.width, (u32 *)screen.pixels + (u64)y * (screen.row_bytes / 4),
               (u64)screen.width * 4);
    ink_canvas_init(&base_canvas, base, (int)screen.width, (int)screen.height, (int)screen.width,
                    (int)screen.scale);
    all_screen = (struct area){ 0, 0, (i32)screen.width, (i32)screen.height };

    struct gs_volume_info vol;
    if (gs_volume(&vol) == GS_OK) {
        char path[300], why[80];
        snprintf(path, sizeof(path), "/%s/%s", vol.name, FONT_PATH);
        s.font = ink_open_font(path, why, sizeof(why));
    }
    seed = (u32)gs_uptime() * 2654435761u | 1;
    s.screen = &screen_canvas;
    s.base = &base_canvas;
    s.w = ink_width(&screen_canvas);
    s.h = ink_height(&screen_canvas);
    saver_start(&s);
    copy_base(&all_screen);
    show(&all_screen);

    u64 last = gs_uptime();
    for (;;) {
        u64 now = gs_uptime();
        if (phase == PLAYING) {
            float dt = (float)(now - last) / 1000;
            frame(dt > 0.1f ? 0.1f : dt);
        } else {
            if (phase == ASKING && now - asked_at > ASK_FOR_MS)
                hide_box();
            else
                draw_box(now);
        }
        last = now;
        u64 spent = gs_uptime() - now, wait = spent < FRAME_MS ? FRAME_MS - spent : 0;
        if (gs_bell_wait(GS_BELL(0), wait) & GS_BELL(0)) {
            struct gs_message m;
            while (gs_box_collect(box, &m, 0) >= 0) {
                u32 kind;
                if (!(m.from_who & GS_WHO_SYSTEM) || m.length < sizeof(kind))
                    continue;
                memcpy(&kind, m.data, sizeof(kind));
                if (kind == WINDOWSERVER_EVENTS)
                    events(&m);
                else if (kind == SCREENSAVER_STOP)
                    return 0;
                else if (kind == LOGIN_OK && phase == CHECKING)
                    return 0;                  /* the window server takes the screen back */
                else if (kind == LOGIN_WRONG && phase == CHECKING) {
                    phase = ASKING;
                    wrong = true;
                    shake_at = gs_uptime();
                    asked_at = shake_at;
                }
            }
        }
    }
}
