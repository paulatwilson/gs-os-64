/* The setup assistant: a brand new disk's first screens (Paul's choice,
 * 7 Dec 2026). Part of System/loginwindow, which runs it while nobody has
 * an account yet, in place of the people.
 *
 * Eight pages, one after another, sliding left and right:
 *
 *   1 Welcome        the badge lands on a rainbow, then "Let's go"
 *   2 Keyboard       the layouts in System/Keyboards; changes at once, with
 *                    a field to try it in
 *   3 Name           the user name, with their round icon as it'll look
 *   4 Password       typed twice
 *   5 You            their picture (System/Pictures/People) and colour
 *   6 Start in       Command line or Desktop, as two little pictures
 *   7 Computer       the computer's name, and drive 0's
 *   8 Finish         login saves it all; then confetti and their name
 *
 * A rainbow ribbon along the bottom fills as you go, in the six colours of
 * the startup bar. Return continues, Esc goes back, Tab moves between
 * things on a page. Everything can be clicked too.
 *
 * It saves nothing itself: the answers go to login in two letters
 * (loginwindow.h), and login, the only program that writes accounts, checks
 * and saves them. When login says it's done, the last page celebrates;
 * Start hands over to the ordinary login screen with the new person
 * already picked. */

#include "gs.h"
#include "ink.h"
#include "math.h"
#include "accounts.h"
#include "settings.h"
#include "keyboard.h"
#include "windowserver.h"
#include "loginwindow.h"
#include "look.h"
#include "toolbox.h"                      /* GS/OS's text cursor */

enum { WELCOME, KEYBOARD, NAME, PASSWORD, YOU, START_IN, COMPUTER, FINISH, PAGES };

/* Timings, in milliseconds */
#define TURN_MS      380                     /* sliding to the next page */
#define RIBBON_MS    500
#define SLIDE_MS     260                     /* the pictures moving along */
#define CONFETTI_MS  4000

/* Sizes, in points */
#define FIELD_W      380.0f
#define FIELD_H      46.0f
#define BUTTON_W     150.0f
#define BUTTON_H     38.0f
#define RIBBON_H     6.0f
#define PILL_W       360.0f
#define PILL_H       40.0f
#define PILL_GAP     10.0f
#define PICTURE_R    60.0f
#define SIDE_R       34.0f
#define PICTURE_GAP  130.0f
#define SWATCH_R     13.0f
#define SWATCH_GAP   40.0f
#define CARD_W       260.0f
#define CARD_H       200.0f
#define CARD_GAP     30.0f

#define MAX_LAYOUTS  8
#define MAX_PICTURES 48

static bool running;
static int page;
static int turn_from = -1;                   /* the page sliding away, -1 none */
static int turn_dir;                         /* 1 forward, -1 back */
static u64 turn_start;
static u64 began;                            /* the welcome's animation */
static float ribbon, ribbon_from, ribbon_to;
static u64 ribbon_start;
static bool cursor_drawn_lit;                /* the field's cursor as last drawn (cursor.c) */
static char problem[120];                    /* said in red under a page's fields */
static int focus;                            /* what has the keys on this page */
/* The page sliding away, if any, is drawn too: this tells a page it isn't
 * the one taking keys. */
static int drawing;
static bool turn_from_page(void) { return drawing != page; }

/* ---- Fields ---- */

struct field {
    char text[128];
    int  len;
    int  max;                                /* bytes */
    bool hidden;                             /* dots, for passwords */
    bool edited;                             /* typed in since it was filled */
};
static struct field name_f, pass_f, again_f, computer_f, drive_f, try_f;

static void field_set(struct field *f, const char *text)
{
    memset(f->text, 0, sizeof(f->text));
    strlcpy(f->text, text, (usize)f->max + 1 < sizeof(f->text) ? (usize)f->max + 1 : sizeof(f->text));
    f->len = (int)strlen(f->text);
}

static void field_type(struct field *f, const struct ws_event *e)
{
    for (int i = 0; i < e->count; i++) {
        u32 c = e->chars[i];
        char b[5];
        if (c < 32 || c == 127)
            continue;
        int n = gs_utf8(c, b);
        if (f->len + n > f->max)
            break;
        memcpy(f->text + f->len, b, (usize)n);
        f->len += n;
        f->text[f->len] = '\0';
        f->edited = true;
    }
}

static void field_back(struct field *f)
{
    if (!f->len)
        return;
    do                                       /* the last character, all of its bytes */
        f->text[--f->len] = '\0';
    while (f->len && (f->text[f->len] & 0xc0) == 0x80);
    f->edited = true;
}

static void forget(struct field *f)
{
    memset(f->text, 0, sizeof(f->text));
    f->len = 0;
}

/* ---- Choices ---- */

static char layouts[MAX_LAYOUTS][GS_KEYBOARD_NAME_MAX];
static int layout_count, layout_at;

static char picture_names[MAX_PICTURES][GS_PICTURE_NAME_MAX];
static ink_picture *pictures[MAX_PICTURES];
static int picture_count, picture_at;
static bool pictures_read;
static float picture_pos, picture_from;      /* where the row is, sliding to picture_at */
static u64 picture_start;

static int colour;                           /* 0 to 5 */
static bool desktop;                         /* start in the desktop */

/* ---- Finishing ---- */

enum { SAVING, SAVED, FAILED };
static int finish;
static u64 saved_at;
static bool people_ready;                    /* login has told us the person exists */

struct bit {
    float x, y, vx, vy, spin, turn;
    int colour;
};
#define BITS 110
static struct bit bits[BITS];

/* ---- Small helpers ---- */

static float clamp01(float t) { return t < 0 ? 0 : t > 1 ? 1 : t; }

static float overshoot(float t)              /* lands, goes a little past, settles */
{
    t = clamp01(t);
    const float c1 = 1.70158f, c3 = c1 + 1;
    return 1 + c3 * (t - 1) * (t - 1) * (t - 1) + c1 * (t - 1) * (t - 1);
}

static u32 random_number(void)
{
    u32 r = 0;
    gs_random(&r, sizeof(r));
    return r;
}

static float random_between(float a, float b)
{
    return a + (b - a) * (float)(random_number() % 10000) / 10000.0f;
}

static void text_at(const char *text, float size, float x, float y, ink_colour colour)
{
    if (font)
        ink_text(&canvas, font, size, whole(x), whole(y), text, colour);
}

static float width_of(const char *text, float size)
{
    return font ? ink_text_width(font, size, text) : 0;
}

/* A paragraph centred under a title, broken at spaces to fit. */
static void text_wrapped(const char *text, float size, float x, float y, float max_w, ink_colour colour)
{
    char line[200];
    const char *s = text;
    float lead = size * 1.6f;
    while (*s) {
        int fit = 0, last_space = -1, n = 0;
        while (s[n] && n < (int)sizeof(line) - 1) {
            line[n] = s[n];
            line[n + 1] = '\0';
            if (width_of(line, size) > max_w)
                break;
            if (s[n] == ' ')
                last_space = n;
            n++;
            fit = n;
        }
        if (s[fit] && last_space > 0)
            fit = last_space;
        memcpy(line, s, (usize)fit);
        line[fit] = '\0';
        text_centred(line, size, x, y, colour);
        y += lead;
        s += fit;
        while (*s == ' ')
            s++;
        if (!fit)
            break;
    }
}

static void shown_name(char *out, usize size)
{
    strlcpy(out, name_f.text, size);
    if (out[0] >= 'a' && out[0] <= 'z')
        out[0] = (char)(out[0] - 'a' + 'A');
}

/* ---- Where things are (points, before the page's slide) ---- */

static float title_y(void)    { return whole(cy - 190); }
static float subtitle_y(void) { return whole(cy - 155); }
static float buttons_y(void)  { return whole(cy + 175); }

/* Each page's two buttons: Back on the left, Continue on the right. The
 * welcome and the last page have one, in the middle. */
static bool one_button(void) { return page == WELCOME || page == FINISH; }

static void next_button(float *x, float *y, float *w)
{
    *y = buttons_y();
    *w = BUTTON_W;
    *x = one_button() ? whole(cx - BUTTON_W / 2) : whole(cx + 8);
}

static void back_button(float *x, float *y, float *w)
{
    *y = buttons_y();
    *w = BUTTON_W;
    *x = whole(cx - 8 - BUTTON_W);
}

static bool inside(float x, float y, float rx, float ry, float rw, float rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static float field_x(void) { return whole(cx - FIELD_W / 2); }

/* The fields on a page, top to bottom: their y (top of the box). */
static int page_fields(int p, struct field **list, float *ys)
{
    switch (p) {
    case KEYBOARD:
        list[0] = &try_f;
        ys[0] = whole(cy - 100 + layout_count * (PILL_H + PILL_GAP) + 34);
        return 1;
    case NAME:
        list[0] = &name_f;
        ys[0] = whole(cy + 10);
        return 1;
    case PASSWORD:
        list[0] = &pass_f;
        list[1] = &again_f;
        ys[0] = whole(cy - 70);
        ys[1] = whole(cy + 20);
        return 2;
    case COMPUTER:
        list[0] = &computer_f;
        list[1] = &drive_f;
        ys[0] = whole(cy - 70);
        ys[1] = whole(cy + 20);
        return 2;
    }
    return 0;
}

/* How many things take the keys on a page. */
static int focus_count(int p)
{
    struct field *list[2];
    float ys[2];
    switch (p) {
    case KEYBOARD: return 2;                 /* the list, the field */
    case YOU:      return 2;                 /* the pictures, the colours */
    case START_IN: return 1;
    }
    int n = page_fields(p, list, ys);
    return n ? n : 1;
}

/* The field with the keys, if any. */
static struct field *focused_field(void)
{
    struct field *list[2];
    float ys[2];
    int n = page_fields(page, list, ys);
    if (page == KEYBOARD)
        return focus == 1 ? &try_f : NULL;
    return focus < n ? list[focus] : NULL;
}

/* ---- Drawing pieces ---- */

static void draw_title(const char *title, const char *subtitle, float dx, float alpha)
{
    text_centred(title, LARGE, cx + dx, title_y(), faded(WHITE, alpha));
    if (subtitle)
        text_wrapped(subtitle, SMALL, cx + dx, subtitle_y(), 600, faded(GREY_TEXT, alpha));
}

static void draw_button(float x, float y, float w, const char *label, bool primary, float alpha)
{
    if (primary) {
        ink_round_rect(&canvas, x, y, w, BUTTON_H, BUTTON_H / 2, faded(HIGHLIGHT, alpha));
    } else {
        ink_round_rect(&canvas, x, y, w, BUTTON_H, BUTTON_H / 2, faded(EDGE, alpha));
        ink_round_rect(&canvas, x + 1, y + 1, w - 2, BUTTON_H - 2, BUTTON_H / 2 - 1, faded(PANEL, alpha));
    }
    text_centred(label, SMALL, x + w / 2, middle(y + BUTTON_H / 2, SMALL), faded(primary ? WHITE : TEXT, alpha));
}

static void draw_buttons(int p, float dx, float alpha, const char *next_label)
{
    int was = page;
    page = p;                                /* the button places depend on the page */
    float x, y, w;
    if (!one_button()) {
        back_button(&x, &y, &w);
        draw_button(x + dx, y, w, "Back", false, alpha);
    }
    next_button(&x, &y, &w);
    draw_button(x + dx, y, w, next_label, true, alpha);
    page = was;
}

static void draw_field(const struct field *f, const char *label, const char *placeholder, float y,
                       bool has_keys, ink_colour edge, float dx, float alpha)
{
    float x = field_x() + dx;
    text_at(label, SMALL, x + 4, y - 8, faded(GREY_TEXT, alpha));
    ink_round_rect(&canvas, x, y, FIELD_W, FIELD_H, FIELD_H / 2,
                   faded(has_keys ? HIGHLIGHT : edge, alpha));
    float thick = has_keys ? 2 : 1;
    ink_round_rect(&canvas, x + thick, y + thick, FIELD_W - 2 * thick, FIELD_H - 2 * thick,
                   FIELD_H / 2 - thick, faded(PANEL, alpha));

    float base = middle(y + FIELD_H / 2, LARGE), left = x + 20, after = left;
    if (f->hidden) {
        int room = (int)((FIELD_W - 60) / 16), shown = 0;
        for (const char *c = f->text; *c; c++)
            if ((*c & 0xc0) != 0x80)
                shown++;
        if (shown > room)
            shown = room;
        for (int i = 0; i < shown; i++)
            ink_circle(&canvas, left + 6 + i * 16, y + FIELD_H / 2, 5, faded(TEXT, alpha));
        after = left + shown * 16;
    } else if (f->len) {
        /* Too long to fit: show its end. */
        const char *s = f->text;
        while (*s && width_of(s, LARGE) > FIELD_W - 60) {
            s++;
            while ((*s & 0xc0) == 0x80)
                s++;
        }
        after = left + (font ? ink_text(&canvas, font, LARGE, whole(left), base, s, faded(TEXT, alpha)) : 0);
    }
    if (!f->len && placeholder)
        text_at(placeholder, LARGE, left + (has_keys ? tb_cursor_width(font, LARGE) + 4 : 0), base,
                faded(EDGE, alpha));
    if (has_keys && font) {
        cursor_drawn_lit = tb_cursor_lit();
        tb_draw_cursor(&canvas, after + (f->hidden && f->len ? 2 : 0), base, font, LARGE, faded(TEXT, alpha));
    }
}

static void draw_problem(float y, float dx, float alpha)
{
    if (problem[0])
        text_centred(problem, SMALL, cx + dx, y, faded(WARNING, alpha));
}

/* Someone's round icon: their picture in a ring of their colour, or their
 * letter on their colour. */
static void draw_face(float x, float y, float r, int pic, int col, const char *letter, float alpha)
{
    if (pic >= 0 && pictures[pic]) {
        ink_circle(&canvas, x, y, r + 4, faded(ink_rainbow[col], alpha));
        ink_draw_picture(&canvas, pictures[pic], x - r, y - r, 2 * r, 2 * r, alpha);
        return;
    }
    ink_circle(&canvas, x, y, r, faded(letter ? ink_rainbow[col] : EDGE, alpha));
    float size = r >= 50 ? 52.0f : LETTER;
    text_centred(letter ? letter : "?", size, x, middle(y, size), faded(WHITE, alpha));
}

/* ---- The pages ---- */

static void draw_welcome(u64 now, float dx, float alpha)
{
    float t = (float)(now - began);
    float by = whole(cy - 70);

    /* Six stripes sweep across, one after another, behind the badge. */
    float stripe = 9, top = by - 3 * stripe + 14;
    for (int i = 0; i < 6; i++) {
        float grow = ease(clamp01((t - (float)i * 70) / 700));
        if (grow > 0)
            ink_rect(&canvas, 0, top + i * stripe, whole(screen_w * grow), stripe, faded(ink_rainbow[i], alpha));
    }
    /* The badge lands on them, in a notch of its own. */
    float land = clamp01((t - 450) / 550);
    if (land > 0 && alpha > 0.5f) {
        float u = 1.25f * overshoot(land);
        ink_round_rect(&canvas, whole(cx + dx - 44 * u), whole(by - 48 * u), whole(88 * u), whole(96 * u),
                       10 * u, BACKGROUND);
        ink_badge(&canvas, cx + dx, by, u);
    }

    float words = clamp01((t - 900) / 400) * alpha;
    if (words > 0) {
        text_centred("Welcome to GS/OS 64", LARGE, cx + dx, whole(cy + 50), faded(WHITE, words));
        text_centred("Let's get this computer ready for you. It only takes a minute.", SMALL,
                     cx + dx, whole(cy + 82), faded(GREY_TEXT, words));
    }
    float button = clamp01((t - 1200) / 400) * alpha;
    if (button > 0)
        draw_buttons(WELCOME, dx, button, "Let's go");
}

static void draw_keyboard(float dx, float alpha)
{
    draw_title("Choose your keyboard", "So every key types what it says on it.", dx, alpha);
    float x = whole(cx - PILL_W / 2) + dx, y = whole(cy - 100);
    for (int i = 0; i < layout_count; i++, y += PILL_H + PILL_GAP) {
        bool on = i == layout_at;
        if (on) {
            ink_round_rect(&canvas, x, y, PILL_W, PILL_H, 10, faded(HIGHLIGHT, alpha));
            if (focus == 0)
                ink_round_rect(&canvas, x - 3, y - 3, PILL_W + 6, PILL_H + 6, 13, faded(WHITE, alpha * 0.25f));
            ink_round_rect(&canvas, x, y, PILL_W, PILL_H, 10, faded(HIGHLIGHT, alpha));
        } else {
            ink_round_rect(&canvas, x, y, PILL_W, PILL_H, 10, faded(EDGE, alpha));
            ink_round_rect(&canvas, x + 1, y + 1, PILL_W - 2, PILL_H - 2, 9, faded(PANEL, alpha));
        }
        text_at(layouts[i], SMALL, x + 18, middle(y + PILL_H / 2, SMALL), faded(on ? WHITE : TEXT, alpha));
        if (on)
            ink_circle(&canvas, x + PILL_W - 22, y + PILL_H / 2, 5, faded(WHITE, alpha));
    }
    struct field *list[1];
    float ys[1];
    page_fields(KEYBOARD, list, ys);
    draw_field(&try_f, "Try it here", "Type something", ys[0], page == KEYBOARD && focus == 1 && !turn_from_page(),
               EDGE, dx, alpha);
    draw_buttons(KEYBOARD, dx, alpha, "Continue");
}

static void draw_name(float dx, float alpha)
{
    draw_title("What's your name?", "This is the name you'll log in with. Letters, numbers, - _ and . are all fine.",
               dx, alpha);
    char letter[2] = { 0, 0 };
    char shown[ACCOUNT_NAME_MAX];
    shown_name(shown, sizeof(shown));
    letter[0] = shown[0];
    draw_face(cx + dx, whole(cy - 55), 42, -1, colour, name_f.len ? letter : NULL, alpha);
    struct field *list[1];
    float ys[1];
    page_fields(NAME, list, ys);
    draw_field(&name_f, "User name", "nibble", ys[0], page == NAME && !turn_from_page(), EDGE, dx, alpha);
    draw_problem(ys[0] + FIELD_H + 30, dx, alpha);
    draw_buttons(NAME, dx, alpha, "Continue");
}

static bool passwords_match(void)
{
    return pass_f.len >= 4 && pass_f.len == again_f.len && memcmp(pass_f.text, again_f.text, (usize)pass_f.len) == 0;
}

static void draw_password(float dx, float alpha)
{
    draw_title("Pick a password", "At least 4 characters. You'll type it each time you log in.", dx, alpha);
    struct field *list[2];
    float ys[2];
    page_fields(PASSWORD, list, ys);
    bool here = page == PASSWORD && !turn_from_page();
    ink_colour good = passwords_match() ? ink_rainbow[0] : EDGE;
    draw_field(&pass_f, "Password", NULL, ys[0], here && focus == 0, good, dx, alpha);
    draw_field(&again_f, "Type it again", NULL, ys[1], here && focus == 1, good, dx, alpha);
    if (passwords_match() && !problem[0])
        text_centred("They match.", SMALL, cx + dx, ys[1] + FIELD_H + 30, faded(ink_rainbow[0], alpha));
    draw_problem(ys[1] + FIELD_H + 30, dx, alpha);
    draw_buttons(PASSWORD, dx, alpha, "Continue");
}

static void read_pictures(void)
{
    if (pictures_read)
        return;
    pictures_read = true;
    static char names[GS_PICTURES_MAX][GS_PICTURE_NAME_MAX];
    int n = pictures_list(names, GS_PICTURES_MAX);
    char folder[400], path[500], why[100];
    pictures_path(folder, sizeof(folder));
    picture_count = 0;
    for (int i = 0; i < n && picture_count < MAX_PICTURES; i++) {
        path_join(path, sizeof(path), folder, names[i]);
        ink_picture *pic = ink_open_picture(path, why, sizeof(why));
        if (!pic)
            continue;
        strlcpy(picture_names[picture_count], names[i], GS_PICTURE_NAME_MAX);
        pictures[picture_count++] = pic;
    }
    picture_at = picture_count ? (int)(random_number() % (u32)picture_count) : -1;
    picture_pos = picture_from = (float)picture_at;
}

static float picture_x(int i)
{
    return cx + ((float)i - picture_pos) * PICTURE_GAP;
}

static void draw_you(float dx, float alpha)
{
    draw_title("Make it yours", "Pick a picture and a colour. You can change both later in System Settings.",
               dx, alpha);
    float py = whole(cy - 40);
    bool here = page == YOU && !turn_from_page();

    /* The pictures in a row, the chosen one big in the middle. The far
     * ones first, so the near ones are drawn over them. */
    for (int pass = 2; pass >= 0; pass--) {
        for (int i = 0; i < picture_count; i++) {
            float k = fabsf((float)i - picture_pos);
            if (k > 2.2f || (pass == 0 ? k >= 0.5f : pass == 1 ? (k < 0.5f || k >= 1.5f) : k < 1.5f))
                continue;
            float near = clamp01(1 - k);
            float r = SIDE_R + (PICTURE_R - SIDE_R) * near;
            float a = alpha * (k <= 1 ? 1 - 0.55f * k : 0.45f * clamp01((2.2f - k) / 1.2f));
            if (k < 0.5f)
                ink_circle(&canvas, picture_x(i) + dx, py, r + 5, faded(ink_rainbow[colour], a));
            ink_draw_picture(&canvas, pictures[i], picture_x(i) + dx - r, py - r, 2 * r, 2 * r, a);
        }
    }
    if (!picture_count)
        draw_face(cx + dx, py, PICTURE_R, -1, colour, "?", alpha);

    /* Arrows either side, brighter while the pictures have the keys. */
    ink_colour arrow = faded(here && focus == 0 ? TEXT : GREY_TEXT, alpha);
    for (int side = -1; side <= 1; side += 2) {
        float ax = cx + dx + side * 2.65f * PICTURE_GAP;
        ink_circle(&canvas, ax, py, 16, faded(EDGE, alpha));
        ink_circle(&canvas, ax, py, 15, faded(PANEL, alpha));
        text_centred(side < 0 ? "\xE2\x86\x90" : "\xE2\x86\x92", SMALL, ax, middle(py, SMALL), arrow);
    }

    char shown[ACCOUNT_NAME_MAX];
    shown_name(shown, sizeof(shown));
    text_centred(shown, SMALL, cx + dx, py + PICTURE_R + 30, faded(WHITE, alpha));

    /* The six colours. */
    float sy = whole(py + PICTURE_R + 72), sx = cx + dx - 2.5f * SWATCH_GAP;
    for (int i = 0; i < 6; i++) {
        float x = sx + i * SWATCH_GAP;
        if (i == colour) {
            ink_circle(&canvas, x, sy, SWATCH_R + 5, faded(here && focus == 1 ? WHITE : DIM_TEXT, alpha));
            ink_circle(&canvas, x, sy, SWATCH_R + 3, faded(BACKGROUND, alpha));
        }
        ink_circle(&canvas, x, sy, SWATCH_R, faded(ink_rainbow[i], alpha));
    }
    text_centred(gs_colour_names[colour], SMALL, cx + dx, sy + SWATCH_R + 26, faded(GREY_TEXT, alpha));
    draw_buttons(YOU, dx, alpha, "Continue");
}

static void card_place(int which, float *x, float *y)
{
    *x = whole(which == 0 ? cx - CARD_GAP / 2 - CARD_W : cx + CARD_GAP / 2);
    *y = whole(cy - 105);
}

static void draw_card(int which, float dx, float alpha)
{
    float x, y;
    card_place(which, &x, &y);
    x += dx;
    bool on = (which == 1) == desktop;
    ink_round_rect(&canvas, x, y, CARD_W, CARD_H, 14, faded(on ? HIGHLIGHT : EDGE, alpha));
    float t = on ? 3 : 1;
    ink_round_rect(&canvas, x + t, y + t, CARD_W - 2 * t, CARD_H - 2 * t, 14 - t, faded(PANEL, alpha));

    /* A little picture of each. */
    float sx = x + 22, sy = y + 20, sw = CARD_W - 44, sh = 108;
    if (which == 0) {
        ink_round_rect(&canvas, sx, sy, sw, sh, 6, faded(INK_HEX(0x101016), alpha));
        text_at("GS/OS 64", SMALL, sx + 12, sy + 24, faded(GREY_TEXT, alpha));
        float w = 0;
        if (font)
            w = ink_text(&canvas, font, SMALL, sx + 12, sy + 48, "Home", faded(ink_rainbow[colour], alpha));
        float w2 = font ? ink_text(&canvas, font, SMALL, sx + 12 + w, sy + 48, " ]", faded(WHITE, alpha)) : 0;
        text_at(CURSOR, SMALL, sx + 12 + w + w2 + 2, sy + 48, faded(WHITE, alpha));
    } else {
        ink_round_rect(&canvas, sx, sy, sw, sh, 6, faded(BACKGROUND, alpha));
        ink_rect(&canvas, sx, sy + 6, sw, 12, faded(BAR, alpha));
        ink_round_rect(&canvas, sx, sy, sw, 12, 6, faded(BAR, alpha));
        if (alpha > 0.5f)
            ink_badge(&canvas, sx + 10, sy + 6, 0.11f);
        /* A window with a title bar, and two icons. */
        ink_round_rect(&canvas, sx + 64, sy + 28, 130, 68, 5, faded(EDGE, alpha));
        ink_round_rect(&canvas, sx + 65, sy + 29, 128, 66, 4, faded(INK_HEX(0x23232c), alpha));
        ink_rect(&canvas, sx + 65, sy + 29, 128, 12, faded(BAR, alpha));
        for (int i = 0; i < 3; i++)
            ink_circle(&canvas, sx + 73 + i * 9, sy + 35, 2.5f, faded(ink_rainbow[3 - i], alpha));
        ink_round_rect(&canvas, sx + 14, sy + 30, 26, 22, 4, faded(ink_rainbow[colour], alpha));
        ink_round_rect(&canvas, sx + 14, sy + 66, 26, 22, 4, faded(ink_rainbow[(colour + 3) % 6], alpha));
    }
    text_centred(which == 0 ? "Command line" : "Desktop", SMALL, x + CARD_W / 2, y + CARD_H - 44,
                 faded(on ? WHITE : TEXT, alpha));
    text_centred(which == 0 ? "Just you and the prompt" : "Windows, icons and a pointer", SMALL,
                 x + CARD_W / 2, y + CARD_H - 22, faded(GREY_TEXT, alpha));
}

static void draw_start_in(float dx, float alpha)
{
    draw_title("How would you like to start?", "You can change this any time in System Settings.", dx, alpha);
    draw_card(0, dx, alpha);
    draw_card(1, dx, alpha);
    draw_buttons(START_IN, dx, alpha, "Continue");
}

static void draw_computer(float dx, float alpha)
{
    draw_title("Name this computer",
               "And drive 0, the drive it starts from. GS/OS always starts from drive 0, whatever its name.",
               dx, alpha);
    struct field *list[2];
    float ys[2];
    page_fields(COMPUTER, list, ys);
    bool here = page == COMPUTER && !turn_from_page();
    draw_field(&computer_f, "Computer name", NULL, ys[0], here && focus == 0, EDGE, dx, alpha);
    draw_field(&drive_f, "Drive 0", NULL, ys[1], here && focus == 1, EDGE, dx, alpha);
    draw_problem(ys[1] + FIELD_H + 30, dx, alpha);
    draw_buttons(COMPUTER, dx, alpha, "Finish");
}

static void draw_confetti(u64 now)
{
    float t = (float)(now - saved_at) / 1000.0f;
    if (t * 1000 > CONFETTI_MS)
        return;
    float fade = clamp01((CONFETTI_MS / 1000.0f - t) / 0.8f);
    for (int i = 0; i < BITS; i++) {
        struct bit *b = &bits[i];
        float x = b->x + b->vx * t, y = b->y + b->vy * t + 140 * t * t;
        if (y < BAR_H || y > screen_h)
            continue;
        float w = 2 + 5 * fabsf(cosf(b->spin + b->turn * t));
        ink_round_rect(&canvas, whole(x - w / 2), whole(y), whole(w), 9, 1.5f, faded(ink_rainbow[b->colour], fade));
    }
}

static void draw_finish(u64 now, float dx, float alpha)
{
    if (finish == SAVING) {
        draw_title("Setting things up...", "Saving your account and naming everything.", dx, alpha);
        float a = (float)(now % 1200) / 1200.0f * 2 * 3.14159265f;
        for (int i = 0; i < 6; i++) {
            float b = a + i * 2 * 3.14159265f / 6;
            ink_circle(&canvas, cx + dx + 30 * cosf(b), cy - 20 + 30 * sinf(b), 6, faded(ink_rainbow[i], alpha));
        }
        return;
    }
    if (finish == FAILED) {
        draw_title("Setup didn't finish", NULL, dx, alpha);
        text_wrapped(problem, SMALL, cx + dx, cy - 40, 520, faded(WARNING, alpha));
        text_centred("Go back, check your answers, and try again.", SMALL, cx + dx, cy + 10, faded(GREY_TEXT, alpha));
        draw_buttons(FINISH, dx, alpha, "Back");
        return;
    }
    float t = clamp01((float)(now - saved_at) / 700);
    char shown[ACCOUNT_NAME_MAX], hello[80];
    shown_name(shown, sizeof(shown));
    char letter[2] = { shown[0], 0 };
    draw_face(cx + dx, whole(cy - 70), 70 * overshoot(t), picture_at, colour, letter, alpha);
    snprintf(hello, sizeof(hello), "Welcome, %s!", shown);
    text_centred(hello, LARGE, cx + dx, whole(cy + 50), faded(WHITE, alpha));
    char sub[120];
    snprintf(sub, sizeof(sub), "%s is ready. Log in with your new password.", computer_f.text);
    text_centred(sub, SMALL, cx + dx, whole(cy + 82), faded(GREY_TEXT, alpha));
    draw_buttons(FINISH, dx, alpha * clamp01((float)(now - saved_at - 500) / 400), "Start");
}

/* The ribbon along the bottom: the six colours, filled as far as we've
 * come, the rest dim. */
static void draw_ribbon(void)
{
    float y = screen_h - RIBBON_H, band = screen_w / 6, filled = screen_w * ribbon;
    for (int i = 0; i < 6; i++) {
        float x0 = whole(band * i), x1 = whole(band * (i + 1));
        ink_rect(&canvas, x0, y, x1 - x0, RIBBON_H, faded(ink_rainbow[i], 0.18f));
        if (filled > x0)
            ink_rect(&canvas, x0, y, whole((filled < x1 ? filled : x1)) - x0, RIBBON_H, ink_rainbow[i]);
    }
}

static void draw_page(int p, u64 now, float dx, float alpha)
{
    drawing = p;
    switch (p) {
    case WELCOME:  draw_welcome(now, dx, alpha); break;
    case KEYBOARD: draw_keyboard(dx, alpha); break;
    case NAME:     draw_name(dx, alpha); break;
    case PASSWORD: draw_password(dx, alpha); break;
    case YOU:      draw_you(dx, alpha); break;
    case START_IN: draw_start_in(dx, alpha); break;
    case COMPUTER: draw_computer(dx, alpha); break;
    case FINISH:   draw_finish(now, dx, alpha); break;
    }
    drawing = page;
}

void setup_draw(u64 now)
{
    if (turn_from >= 0) {
        float t = ease(clamp01((float)(now - turn_start) / TURN_MS));
        float shift = screen_w * 0.35f;
        draw_page(turn_from, now, whole(-turn_dir * shift * t), 1 - t);
        draw_page(page, now, whole(turn_dir * shift * (1 - t)), t);
    } else {
        draw_page(page, now, 0, 1);
    }
    if (page == FINISH && finish == SAVED)
        draw_confetti(now);
    draw_ribbon();
}

/* ---- Moving between pages ---- */

static void tell_keyboard(void)
{
    struct ws_keyboard k;
    memset(&k, 0, sizeof(k));
    k.kind = WINDOWSERVER_KEYBOARD;
    strlcpy(k.name, layouts[layout_at], sizeof(k.name));
    gs_box_post(WINDOWSERVER_BOX, &k, sizeof(k));
}

static void wake_cursor(void)
{
    tb_cursor_typed();
}

static void go_to(int to)
{
    if (to < 0 || to >= PAGES || to == page)
        return;
    turn_from = page;
    turn_dir = to > page ? 1 : -1;
    turn_start = gs_uptime();
    page = to;
    focus = 0;
    problem[0] = '\0';
    ribbon_from = ribbon;
    ribbon_to = (float)to / (PAGES - 1);
    ribbon_start = turn_start;
    wake_cursor();

    if (to == YOU)
        read_pictures();
    if (to == COMPUTER && !computer_f.edited) {
        char shown[ACCOUNT_NAME_MAX], suggested[GS_COMPUTER_NAME_MAX];
        shown_name(shown, sizeof(shown));
        snprintf(suggested, sizeof(suggested), "%s's Computer", shown);
        field_set(&computer_f, gs_computer_name_ok(suggested) ? suggested : "My Computer");
    }
    dirty |= DRAW_ALL;
}

/* Sends everything to login, which saves it. */
static void send_answers(void)
{
    struct login_setup_computer c;
    memset(&c, 0, sizeof(c));
    c.kind = LOGIN_SETUP_COMPUTER;
    strlcpy(c.keyboard, layout_count ? layouts[layout_at] : "", sizeof(c.keyboard));
    strlcpy(c.computer, computer_f.text, sizeof(c.computer));
    strlcpy(c.drive, drive_f.text, sizeof(c.drive));
    gs_box_post(LOGIN_BOX, &c, sizeof(c));

    struct login_setup_person p;
    memset(&p, 0, sizeof(p));
    p.kind = LOGIN_SETUP_PERSON;
    strlcpy(p.name, name_f.text, sizeof(p.name));
    memcpy(p.password, pass_f.text, sizeof(p.password) - 1);
    p.colour = (u32)colour;
    if (picture_at >= 0)
        strlcpy(p.picture, picture_names[picture_at], sizeof(p.picture));
    strlcpy(p.mode, desktop ? "desktop" : "cli", sizeof(p.mode));
    gs_box_post(LOGIN_BOX, &p, sizeof(p));
    memset(&p, 0, sizeof(p));
}

/* Continue: checks this page's answers first. */
static void next(void)
{
    problem[0] = '\0';
    switch (page) {
    case NAME:
        if (!name_f.len)
            snprintf(problem, sizeof(problem), "Type a name first.");
        else if (account_name_reserved(name_f.text))
            snprintf(problem, sizeof(problem), "\"%s\" is kept for turning the computer off.", name_f.text);
        else if (!account_name_ok(name_f.text))
            snprintf(problem, sizeof(problem), "Use letters, numbers, - _ or . only, up to 31 of them.");
        break;
    case PASSWORD:
        if (pass_f.len < 4) {
            snprintf(problem, sizeof(problem), "Please use at least 4 characters.");
            focus = 0;
        } else if (!passwords_match()) {
            snprintf(problem, sizeof(problem), "Those don't match. Type it again.");
            forget(&again_f);
            focus = 1;
        }
        break;
    case COMPUTER:
        if (!gs_computer_name_ok(computer_f.text)) {
            snprintf(problem, sizeof(problem), "Name the computer: up to 31 letters, no / or spaces at the ends.");
            focus = 0;
        } else if (!gs_drive_name_ok(drive_f.text)) {
            snprintf(problem, sizeof(problem), "Name drive 0: up to 63 letters, no / or spaces at the ends.");
            focus = 1;
        }
        break;
    case FINISH:
        if (finish == FAILED) {
            finish = SAVING;
            go_to(NAME);
        } else if (finish == SAVED) {
            forget(&pass_f);
            forget(&again_f);
            running = false;                 /* over to the login screen */
            if (people_ready)
                show_people();
            tell_login(LOGIN_ON_SCREEN);
        }
        dirty |= DRAW_ALL;
        return;
    }
    if (problem[0]) {
        wake_cursor();
        dirty |= DRAW_ALL;
        return;
    }
    if (page == COMPUTER) {
        finish = SAVING;
        go_to(FINISH);
        send_answers();
        return;
    }
    go_to(page + 1);
}

static void back(void)
{
    if (page == WELCOME || page == FINISH)
        return;
    go_to(page - 1);
}

/* ---- Starting ---- */

void setup_begin(void)
{
    running = true;
    page = WELCOME;
    began = gs_uptime();
    ribbon = ribbon_from = ribbon_to = 0;
    name_f.max = ACCOUNT_NAME_MAX - 1;
    pass_f.max = again_f.max = 63;
    pass_f.hidden = again_f.hidden = true;
    computer_f.max = GS_COMPUTER_NAME_MAX - 1;
    drive_f.max = GS_DRIVE_NAME_MAX - 1;
    try_f.max = 40;

    layout_count = gs_keyboard_list(layouts, MAX_LAYOUTS);
    char chosen[GS_KEYBOARD_NAME_MAX];
    gs_keyboard_chosen(chosen, sizeof(chosen));
    for (int i = 0; i < layout_count; i++)
        if (strcmp(layouts[i], chosen) == 0)
            layout_at = i;

    struct gs_volume_info v;
    field_set(&drive_f, gs_volume(&v) == GS_OK ? v.name : "Main Drive");
    colour = (int)(random_number() % 6);
    dirty |= DRAW_ALL;
}

bool setup_running(void) { return running; }

bool setup_moving(void)
{
    u64 now = gs_uptime();
    if (turn_from >= 0 || ribbon != ribbon_to || picture_pos != (float)picture_at)
        return true;
    if (page == WELCOME && now - began < 1700)
        return true;
    if (page == FINISH && (finish == SAVING || (finish == SAVED && now - saved_at < CONFETTI_MS + 100)))
        return true;
    return false;
}

u64 setup_next_blink(void)
{
    u64 wait = tb_cursor_wait();
    return focused_field() && wait != TB_FOREVER ? gs_uptime() + wait : 0;
}

void setup_tick(u64 now)
{
    if (turn_from >= 0 && now - turn_start >= TURN_MS)
        turn_from = -1;
    if (ribbon != ribbon_to) {
        float t = clamp01((float)(now - ribbon_start) / RIBBON_MS);
        ribbon = t >= 1 ? ribbon_to : ribbon_from + (ribbon_to - ribbon_from) * ease(t);
    }
    if (picture_at >= 0 && picture_pos != (float)picture_at) {
        float t = clamp01((float)(now - picture_start) / SLIDE_MS);
        picture_pos = t >= 1 ? (float)picture_at : picture_from + ((float)picture_at - picture_from) * ease(t);
    }
    if (focused_field() && tb_cursor_lit() != cursor_drawn_lit)
        dirty |= DRAW_ALL;
    if (setup_moving())
        dirty |= DRAW_ALL;
}

/* ---- Keys and clicks ---- */

static void choose_picture(int i)
{
    if (i < 0 || i >= picture_count || i == picture_at)
        return;
    picture_from = picture_pos;
    picture_at = i;
    picture_start = gs_uptime();
}

static void choose_layout(int i)
{
    if (i < 0 || i >= layout_count || i == layout_at)
        return;
    layout_at = i;
    tell_keyboard();
}

void setup_key(const struct ws_event *e)
{
    u16 code = e->code;
    bool shift = e->mods & GS_MOD_SHIFT;
    if (turn_from >= 0)
        turn_from = -1;                      /* keys cut the slide short */
    wake_cursor();
    dirty |= DRAW_ALL;

    if (page == FINISH && finish == SAVING)
        return;
    if (code == GS_USB_RETURN || code == GS_USB_KEYPAD_ENTER) {
        struct field *list[2];
        float ys[2];
        int n = page_fields(page, list, ys);
        if (page != KEYBOARD && n > 1 && focus < n - 1)
            focus++;                         /* the next field first */
        else
            next();
        return;
    }
    if (code == GS_USB_ESCAPE) {
        back();
        return;
    }
    if (code == GS_USB_TAB) {
        int n = focus_count(page);
        focus = (focus + (shift ? n - 1 : 1)) % n;
        return;
    }

    struct field *f = focused_field();
    switch (page) {
    case KEYBOARD:
        if (code == GS_USB_UP_ARROW || code == GS_USB_DOWN_ARROW) {
            choose_layout(layout_at + (code == GS_USB_UP_ARROW ? -1 : 1));
            focus = 0;
            return;
        }
        if (!f && e->count && !(e->mods & (GS_MOD_CTRL | GS_MOD_SYSTEM))) {
            focus = 1;                       /* typing goes into the field to try */
            f = &try_f;
        }
        break;
    case YOU:
        if (code == GS_USB_UP_ARROW || code == GS_USB_DOWN_ARROW) {
            focus = code == GS_USB_UP_ARROW ? 0 : 1;
            return;
        }
        if (code == GS_USB_LEFT_ARROW || code == GS_USB_RIGHT_ARROW) {
            int step = code == GS_USB_LEFT_ARROW ? -1 : 1;
            if (focus == 0)
                choose_picture(picture_at + step);
            else
                colour = (colour + 6 + step) % 6;
            return;
        }
        if (e->count && e->chars[0] >= '1' && e->chars[0] <= '6') {
            colour = (int)(e->chars[0] - '1');
            focus = 1;
        }
        return;
    case START_IN:
        if (code == GS_USB_LEFT_ARROW || code == GS_USB_RIGHT_ARROW)
            desktop = code == GS_USB_RIGHT_ARROW;
        return;
    }
    if (!f)
        return;
    if (code == GS_USB_BACKSPACE)
        field_back(f);
    else if (!(e->mods & (GS_MOD_CTRL | GS_MOD_SYSTEM)))
        field_type(f, e);
    if (page == NAME || page == PASSWORD || page == COMPUTER)
        problem[0] = '\0';                   /* they're fixing it */
}

void setup_click(float x, float y)
{
    if (turn_from >= 0 || (page == FINISH && finish == SAVING))
        return;
    dirty |= DRAW_ALL;
    float bx, by, bw;
    next_button(&bx, &by, &bw);
    if (inside(x, y, bx, by, bw, BUTTON_H) && (page != WELCOME || gs_uptime() - began > 1200)) {
        next();
        return;
    }
    back_button(&bx, &by, &bw);
    if (!one_button() && inside(x, y, bx, by, bw, BUTTON_H)) {
        back();
        return;
    }

    struct field *list[2];
    float ys[2];
    int n = page_fields(page, list, ys);
    for (int i = 0; i < n; i++)
        if (inside(x, y, field_x(), ys[i], FIELD_W, FIELD_H)) {
            focus = page == KEYBOARD ? 1 : i;
            wake_cursor();
            return;
        }

    switch (page) {
    case KEYBOARD: {
        float px = whole(cx - PILL_W / 2), py = whole(cy - 100);
        for (int i = 0; i < layout_count; i++, py += PILL_H + PILL_GAP)
            if (inside(x, y, px, py, PILL_W, PILL_H)) {
                choose_layout(i);
                focus = 0;
            }
        break;
    }
    case YOU: {
        float py = whole(cy - 40);
        for (int side = -1; side <= 1; side += 2) {
            float ax = cx + side * 2.65f * PICTURE_GAP;
            if ((x - ax) * (x - ax) + (y - py) * (y - py) <= 20 * 20) {
                choose_picture(picture_at + side);
                focus = 0;
                return;
            }
        }
        for (int i = 0; i < picture_count; i++) {
            float k = fabsf((float)i - picture_pos), r = k < 0.5f ? PICTURE_R : SIDE_R;
            float px = picture_x(i);
            if (k <= 2 && (x - px) * (x - px) + (y - py) * (y - py) <= r * r) {
                choose_picture(i);
                focus = 0;
                return;
            }
        }
        float sy = whole(py + PICTURE_R + 72), sx = cx - 2.5f * SWATCH_GAP;
        for (int i = 0; i < 6; i++) {
            float dx = x - (sx + i * SWATCH_GAP), dy = y - sy;
            if (dx * dx + dy * dy <= (SWATCH_R + 6) * (SWATCH_R + 6)) {
                colour = i;
                focus = 1;
            }
        }
        break;
    }
    case START_IN:
        for (int i = 0; i < 2; i++) {
            float cxx, cyy;
            card_place(i, &cxx, &cyy);
            if (inside(x, y, cxx, cyy, CARD_W, CARD_H))
                desktop = i == 1;
        }
        break;
    }
}

/* ---- Login's answers ---- */

static void throw_confetti(void)
{
    for (int i = 0; i < BITS; i++) {
        struct bit *b = &bits[i];
        b->x = random_between(0, screen_w);
        b->y = random_between(-screen_h * 0.5f, BAR_H);
        b->vx = random_between(-50, 50);
        b->vy = random_between(60, 200);
        b->spin = random_between(0, 6.28f);
        b->turn = random_between(3, 9);
        b->colour = (int)(random_number() % 6);
    }
}

void setup_login_letter(const struct gs_message *m, u32 kind)
{
    switch (kind) {
    case LOGIN_SETUP_DONE:
        if (page != FINISH)
            break;
        finish = SAVED;
        saved_at = gs_uptime();
        ribbon_from = ribbon;
        ribbon_to = 1;
        ribbon_start = saved_at;
        throw_confetti();
        break;
    case LOGIN_SETUP_FAILED: {
        if (page != FINISH)
            break;
        struct login_setup_reply r;
        memset(&r, 0, sizeof(r));
        memcpy(&r, m->data, m->length < sizeof(r) ? m->length : sizeof(r));
        r.why[sizeof(r.why) - 1] = '\0';
        finish = FAILED;
        strlcpy(problem, r.why[0] ? r.why : gs_error_text(r.err), sizeof(problem));
        break;
    }
    case LOGIN_PEOPLE_CHANGED:
        people_ready = true;                 /* shown once Start is pressed */
        if (!running)
            show_people();
        break;
    }
    dirty |= DRAW_ALL;
}
