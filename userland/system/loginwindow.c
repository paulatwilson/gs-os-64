/* loginwindow: the login screen (Phase 4, stage 4).
 *
 * Login (System/login) starts it whenever nobody is logged in. It borrows
 * the screen from the window server, which keeps the pointer and sends
 * keys and clicks to our letterbox (windowserver.h). It never checks a
 * password itself: it posts it to login (loginwindow.h), so serial and
 * the screen share one check. Paul's design, like macOS but our own:
 *
 *   - A slim menu bar along the top, the same bar the desktop will have:
 *     the disk badge on the left, the time and date on the right.
 *     Clicking the badge (or Ctrl-Space) opens a menu with Restart and
 *     Shut Down, which act at once: nobody is logged in, so nothing can
 *     be lost.
 *   - Each person as their round picture (System/Pictures/People, their
 *     own "picture" setting: Paul's set of 20, drawn from SVG by Ink), with
 *     a thin ring in their own colour, and their name under it. Anyone
 *     without a picture yet gets a circle in their colour with their
 *     first letter. Nobody is picked at first, unless there's only
 *     one person. Click one, or move with Left and Right and press Return.
 *   - Picking someone: the others fade away and the picked icon glides
 *     to the middle. The password field appears under it, with a small
 *     back button beside it (Esc does the same). Return logs in. A wrong
 *     password shakes the field and empties it.
 *   - Logged in (here or on serial): the screen fades to the background
 *     and this program ends. GS/Term borrows the screen next.
 *   - A brand new disk, with nobody yet: the setup assistant
 *     (loginwindow/setup.c, Paul's choice, 7 Dec 2026). It hands its
 *     answers to login, which saves them, then shows the new person here.
 *
 * Everything is in points (the mock-up in designs.html), drawn with Ink
 * in Ada.64. With no screen it ends at once. */

#include "gs.h"
#include "ink.h"
#include "math.h"
#include "accounts.h"
#include "settings.h"
#include "timezone.h"
#include "keyboard.h"
#include "windowserver.h"
#include "loginwindow.h"
#include "loginwindow/look.h"

#define FONT_PATH    "System/Fonts/Ada.64"   /* the menu bar's font: Kare.12 later, here only */

/* The menu bar */
#define BADGE_X      20.0f                   /* the badge's centre */
#define BADGE_UNIT   0.225f                  /* 16 by 18 points */
#define CLOCK_RIGHT  14.0f                   /* from the right edge */

/* The badge menu */
#define MENU_X       6.0f
#define MENU_W       150.0f
#define ITEM_H       24.0f
#define MENU_PAD     5.0f

/* People */
#define ICON_R       42.0f
#define ICON_GAP     150.0f                  /* centre to centre */
#define RING_GAP     4.0f                    /* the keyboard's ring, outside the icon */
#define COLOUR_RING  3.0f                    /* the person's colour, round their picture */
#define NAME_GAP     26.0f                   /* icon's bottom to the name's baseline */

/* The password field, under the picked person's name */
#define FIELD_W      210.0f
#define FIELD_H      30.0f
#define FIELD_GAP    18.0f                   /* name's baseline to the field's top */
#define BACK_R       14.0f
#define DOT_R        3.5f
#define DOT_STEP     11.0f
#define PASSWORD_MAX 63

/* Timings */
#define PICK_MS      350
#define SHAKE_MS     450
#define LEAVE_MS     350

/* Bells */
#define BELL_EVENTS  0                       /* keys and clicks from the window server */
#define BELL_LOGIN   1                       /* letters from login */

float whole(float v) { return floorf(v + 0.5f); }

ink_canvas canvas;
ink_font *font;
float cx, cy, screen_w, screen_h;            /* in points */

/* ---- People ---- */

struct person {
    char name[ACCOUNT_NAME_MAX];             /* "paul" */
    char shown[ACCOUNT_NAME_MAX];            /* "Paul" */
    int  colour;                             /* 0 to 5 */
    ink_picture *picture;                    /* NULL: their first letter instead */
};
static struct person people[MAX_ACCOUNTS];
static int count;

/* Their colour is their own setting (Home/Settings/System Settings.ini),
 * with the one from their account as the fallback. */
/* Their picture, if they have one and it can be drawn. */
static ink_picture *picture_of(const struct account *a)
{
    char name[GS_PICTURE_NAME_MAX], folder[400], path[500], why[100];
    if (!account_picture(a, name, sizeof(name)))
        return NULL;
    pictures_path(folder, sizeof(folder));
    path_join(path, sizeof(path), folder, name);
    ink_picture *pic = ink_open_picture(path, why, sizeof(why));
    if (!pic)
        printf(C_GREY "  [loginwindow] the picture %s %s" C_RESET "\n", name, why);
    return pic;
}

static void read_people(void)
{
    static struct account list[MAX_ACCOUNTS];
    for (int i = 0; i < count; i++)
        ink_dispose_picture(people[i].picture);
    int n = accounts_load(list, MAX_ACCOUNTS, NULL);
    count = 0;
    for (int i = 0; i < n; i++) {
        struct person *p = &people[count++];
        strlcpy(p->name, list[i].name, sizeof(p->name));
        strlcpy(p->shown, list[i].name, sizeof(p->shown));
        if (p->shown[0] >= 'a' && p->shown[0] <= 'z')
            p->shown[0] = (char)(p->shown[0] - 'a' + 'A');
        p->colour = account_colour(&list[i]);
        p->picture = picture_of(&list[i]);
    }
    memset(list, 0, sizeof(list));           /* no hashes left lying about */
}

/* ---- What's happening ---- */

enum { CHOOSING, PASSWORD, CHECKING, LEAVING, TURNING_OFF };
static int phase = CHOOSING;
static int focus = -1;                       /* the keyboard's ring, -1 none */
static int picked = -1;
static float spread;                         /* 0: the row; 1: the picked one alone, centred */
static float spread_from, spread_to;
static u64 spread_start;
static u64 shake_start;                      /* 0 when not shaking */
static char password[PASSWORD_MAX + 1];
static int typed;
static bool menu_open;
static int menu_item = -1;                   /* highlighted, -1 none */
static bool cursor_on = true;
static u64 next_blink;
static u64 off_asked;                        /* when Shut Down or Restart was sent */

static const char *const menu_names[2] = { "Restart", "Shut Down" };

float ease(float t)                          /* slow, fast, slow */
{
    if (t <= 0) return 0;
    if (t >= 1) return 1;
    return t < 0.5f ? 4 * t * t * t : 1 - (-2 * t + 2) * (-2 * t + 2) * (-2 * t + 2) / 2;
}

ink_colour faded(ink_colour c, float amount)   /* amount 0 to 1 solid */
{
    if (amount >= 1) return c;
    if (amount <= 0) return c & 0x00ffffffu;
    return (c & 0x00ffffffu) | (u32)(amount * 255 + 0.5f) << 24;
}

/* ---- Where things are ---- */

static float row_x(int i)
{
    float gap = ICON_GAP;
    if (count > 1 && (count - 1) * gap > screen_w - 2 * ICON_GAP)
        gap = (screen_w - 2 * ICON_GAP) / (count - 1);
    return whole(cx - gap * (count - 1) / 2 + gap * i);
}

static float icon_y(void)  { return whole(cy - 60); }
static float name_y(void)  { return icon_y() + ICON_R + NAME_GAP; }
static float field_y(void) { return name_y() + FIELD_GAP; }

static float icon_x(int i)
{
    if (i == picked)
        return whole(row_x(i) + (cx - row_x(i)) * spread);
    return row_x(i);
}

static float shake_offset(u64 now)
{
    if (!shake_start)
        return 0;
    float t = (float)(now - shake_start) / SHAKE_MS;
    if (t >= 1)
        return 0;
    return whole(12 * sinf(t * 2 * 3.14159265f * 4) * (1 - t));
}

/* ---- Drawing ---- */

float text_centred(const char *text, float size, float x, float y, ink_colour colour)
{
    if (!font)
        return 0;
    float w = ink_text_width(font, size, text);
    ink_text(&canvas, font, size, whole(x - w / 2), whole(y), text, colour);
    return w;
}

/* The baseline that centres a line of text on y. */
float middle(float y, float size)
{
    float ascent = size * 0.75f, descent = size * 0.25f;
    if (font)
        ink_font_metrics(font, size, &ascent, &descent, NULL);
    return whole(y + (ascent - descent) / 2);
}

static void draw_clock(void)
{
    static const char *days[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    static const char *months[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    struct gs_local_time l;                 /* the computer's time zone */
    gs_local_time(gs_time(), &l);
    char text[48];
    snprintf(text, sizeof(text), "%s %d %s  %02d:%02d", days[l.weekday], l.when.day,
             months[l.when.month - 1], l.when.hour, l.when.minute);
    if (!font)
        return;
    float w = ink_text_width(font, SMALL, text);
    ink_text(&canvas, font, SMALL, whole(screen_w - CLOCK_RIGHT - w), middle(BAR_H / 2, SMALL), text, TEXT);
}

static void draw_bar(void)
{
    ink_rect(&canvas, 0, 0, screen_w, BAR_H, BAR);
    if (menu_open)
        ink_round_rect(&canvas, BADGE_X - 13, 2, 26, BAR_H - 4, 5, faded(HIGHLIGHT, 0.35f));
    ink_badge(&canvas, BADGE_X, BAR_H / 2, BADGE_UNIT);
    draw_clock();
}

static void draw_menu(void)
{
    if (!menu_open)
        return;
    float h = MENU_PAD * 2 + ITEM_H * 2;
    ink_round_rect(&canvas, MENU_X, BAR_H + 2, MENU_W, h, 8, EDGE);
    ink_round_rect(&canvas, MENU_X + 1, BAR_H + 3, MENU_W - 2, h - 2, 7, PANEL);
    for (int i = 0; i < 2; i++) {
        float y = BAR_H + 2 + MENU_PAD + i * ITEM_H;
        if (i == menu_item)
            ink_round_rect(&canvas, MENU_X + 5, y, MENU_W - 10, ITEM_H, 4, HIGHLIGHT);
        if (font)
            ink_text(&canvas, font, SMALL, MENU_X + 16, middle(y + ITEM_H / 2, SMALL), menu_names[i],
                     i == menu_item ? WHITE : TEXT);
    }
}

/* The inside of the circle: their picture, or their first letter on
 * their colour. One place, so it's easy to change. */
static void draw_face(const struct person *p, float x, float y, float alpha)
{
    if (p->picture) {
        ink_circle(&canvas, x, y, ICON_R + COLOUR_RING, faded(ink_rainbow[p->colour], alpha));
        ink_draw_picture(&canvas, p->picture, x - ICON_R, y - ICON_R, 2 * ICON_R, 2 * ICON_R, alpha);
        return;
    }
    ink_circle(&canvas, x, y, ICON_R, faded(ink_rainbow[p->colour], alpha));
    char letter[2] = { p->shown[0], '\0' };
    text_centred(letter, LETTER, x, middle(y, LETTER), faded(WHITE, alpha));
}

static void draw_icon(int i, float alpha)
{
    struct person *p = &people[i];
    float x = icon_x(i), y = icon_y();
    if (i == focus && phase == CHOOSING) {
        float r = ICON_R + COLOUR_RING + RING_GAP;
        ink_circle(&canvas, x, y, r + 2, faded(WHITE, alpha));
        ink_circle(&canvas, x, y, r, BACKGROUND);
    }
    draw_face(p, x, y, alpha);
    text_centred(p->shown, SMALL, x, name_y(), faded(i == picked ? WHITE : DIM_TEXT, alpha));
}

static bool can_go_back(void) { return count > 1; }

/* The field and its back button sit in one band across the screen, so
 * the field can be redrawn on its own (typing, the cursor, shaking). */
static void field_band(float *y, float *h)
{
    *y = field_y() - 2;
    *h = FIELD_H + 4;
}

static void draw_field(u64 now)
{
    float band_y, band_h;
    field_band(&band_y, &band_h);
    ink_rect(&canvas, 0, band_y, screen_w, band_h, BACKGROUND);
    if (picked < 0)
        return;
    float alpha = (spread - 0.5f) * 2;
    if (alpha <= 0)
        return;
    float x = whole(cx - FIELD_W / 2 + shake_offset(now)), y = field_y();

    if (can_go_back()) {
        float bx = x - BACK_R - 10, by = y + FIELD_H / 2;
        ink_circle(&canvas, bx, by, BACK_R, faded(EDGE, alpha));
        ink_circle(&canvas, bx, by, BACK_R - 1, faded(PANEL, alpha));
        text_centred("\xE2\x86\x90", SMALL, bx, middle(by, SMALL), faded(TEXT, alpha));   /* ← */
    }

    ink_round_rect(&canvas, x, y, FIELD_W, FIELD_H, FIELD_H / 2, faded(EDGE, alpha));
    ink_round_rect(&canvas, x + 1, y + 1, FIELD_W - 2, FIELD_H - 2, FIELD_H / 2 - 1, faded(PANEL, alpha));

    float dot_x = x + 16, base = middle(y + FIELD_H / 2, SMALL);
    ink_colour ink = faded(phase == CHECKING ? GREY_TEXT : TEXT, alpha);
    int shown = typed;
    int room = (int)((FIELD_W - 40) / DOT_STEP);
    if (shown > room)
        shown = room;                         /* more than fits: the field stays full */
    for (int i = 0; i < shown; i++)
        ink_circle(&canvas, dot_x + DOT_R + i * DOT_STEP, y + FIELD_H / 2, DOT_R, ink);
    float after = dot_x + shown * DOT_STEP;
    if (!typed && font)
        ink_text(&canvas, font, SMALL, after + whole(ink_text_width(font, SMALL, CURSOR)) + 6, base,
                 "Password", faded(GREY_TEXT, alpha));
    if (phase == PASSWORD && cursor_on && font)
        ink_text(&canvas, font, SMALL, after, base, CURSOR, faded(TEXT, alpha));
}

static void draw_all(u64 now)
{
    ink_fill(&canvas, BACKGROUND);
    draw_bar();
    if (setup_running()) {
        setup_draw(now);
    } else if (count) {
        for (int i = 0; i < count; i++) {
            if (i == picked)
                continue;
            float alpha = picked >= 0 ? 1 - spread : 1;
            if (alpha > 0)
                draw_icon(i, alpha);
        }
        if (picked >= 0)
            draw_icon(picked, 1);
        draw_field(now);
    }
    draw_menu();
}

static void show(void)
{
    int x, y, w, h;
    if (ink_take_changed(&canvas, &x, &y, &w, &h))
        gs_screen_show((u32)x, (u32)y, (u32)w, (u32)h);
}

/* What needs drawing again (look.h). */
int dirty = DRAW_ALL;

/* ---- Fading out ---- */

/* Fade everything to a colour over LEAVE_MS, from the picture as it is. */
static void fade_to(ink_colour to)
{
    u64 dots = (u64)canvas.height * canvas.stride;
    u32 *was = malloc(dots * 4);
    if (!was) {
        ink_fill(&canvas, to);
        show();
        return;
    }
    memcpy(was, canvas.pixels, dots * 4);
    u64 start = gs_uptime();
    for (;;) {
        u64 now = gs_uptime();
        float t = (float)(now - start) / LEAVE_MS;
        if (t > 1)
            t = 1;
        ink_dim(&canvas, was, to, (int)(256 * (1 - ease(t))));
        show();
        if (t >= 1)
            break;
        gs_sleep(FRAME_MS);
    }
    free(was);
}

/* ---- Doing things ---- */

void tell_login(u32 kind)
{
    struct login_message m;
    memset(&m, 0, sizeof(m));
    m.kind = kind;
    if (kind == LOGIN_CHECK && picked >= 0) {
        strlcpy(m.name, people[picked].name, sizeof(m.name));
        memcpy(m.password, password, sizeof(m.password) - 1);
    }
    gs_box_post(LOGIN_BOX, &m, sizeof(m));
    memset(&m, 0, sizeof(m));
}

static void forget_password(void)
{
    memset(password, 0, sizeof(password));
    typed = 0;
}

static void glide(float to)
{
    spread_from = spread;
    spread_to = to;
    spread_start = gs_uptime();
}

static void pick(int i)
{
    if (i < 0 || i >= count)
        return;
    picked = i;
    focus = i;
    forget_password();
    phase = PASSWORD;
    cursor_on = true;
    next_blink = gs_uptime() + BLINK_MS;
    glide(1);
    dirty |= DRAW_ALL;
}

static void unpick(void)
{
    if (!can_go_back() || picked < 0)
        return;
    forget_password();
    phase = CHOOSING;
    glide(0);
    dirty |= DRAW_ALL;
}

static void open_menu(bool open)
{
    menu_open = open;
    menu_item = -1;
    dirty |= DRAW_ALL;
}

static void choose_menu(int item)
{
    open_menu(false);
    draw_all(gs_uptime());
    show();
    fade_to(INK_HEX(0));                     /* then the power goes */
    phase = TURNING_OFF;
    off_asked = gs_uptime();
    dirty = 0;
    tell_login(item == 0 ? LOGIN_RESTART : LOGIN_SHUT_DOWN);
}

static int menu_item_at(float x, float y)
{
    float top = BAR_H + 2 + MENU_PAD;
    if (x < MENU_X || x >= MENU_X + MENU_W || y < top || y >= top + 2 * ITEM_H)
        return -1;
    return (int)((y - top) / ITEM_H);
}

static int person_at(float x, float y)
{
    for (int i = 0; i < count; i++) {
        float dx = x - icon_x(i), dy = y - icon_y();
        if (dx * dx + dy * dy <= ICON_R * ICON_R)
            return i;
        /* Their name counts too. */
        if (fabsf(dx) < ICON_GAP / 2 - 4 && y > icon_y() + ICON_R && y < name_y() + 8)
            return i;
    }
    return -1;
}

static bool on_back(float x, float y)
{
    if (!can_go_back() || phase != PASSWORD)
        return false;
    float bx = cx - FIELD_W / 2 - BACK_R - 10, by = field_y() + FIELD_H / 2;
    float dx = x - bx, dy = y - by;
    return dx * dx + dy * dy <= (BACK_R + 4) * (BACK_R + 4);
}

static void key(const struct ws_event *e)
{
    u16 code = e->code;
    bool ctrl = e->mods & GS_MOD_CTRL;

    if (code == GS_USB_SPACE && ctrl) {          /* Ctrl-Space: the badge menu */
        open_menu(!menu_open);
        if (menu_open)
            menu_item = 0;
        return;
    }
    if (menu_open) {
        if (code == GS_USB_ESCAPE)
            open_menu(false);
        else if (code == GS_USB_UP_ARROW || code == GS_USB_DOWN_ARROW) {
            menu_item = menu_item < 0 ? 0 : (menu_item + 1) % 2;
            dirty |= DRAW_ALL;
        } else if ((code == GS_USB_RETURN || code == GS_USB_KEYPAD_ENTER) && menu_item >= 0)
            choose_menu(menu_item);
        return;
    }

    if (setup_running()) {
        setup_key(e);
        return;
    }
    if (phase == CHOOSING) {
        if (code == GS_USB_LEFT_ARROW || code == GS_USB_RIGHT_ARROW) {
            if (focus < 0)
                focus = code == GS_USB_LEFT_ARROW ? count - 1 : 0;
            else if (code == GS_USB_LEFT_ARROW && focus > 0)
                focus--;
            else if (code == GS_USB_RIGHT_ARROW && focus < count - 1)
                focus++;
            dirty |= DRAW_ALL;
        } else if ((code == GS_USB_RETURN || code == GS_USB_KEYPAD_ENTER || code == GS_USB_SPACE) && focus >= 0) {
            pick(focus);
        }
        return;
    }

    if (phase != PASSWORD)
        return;
    if (code == GS_USB_ESCAPE) {
        unpick();
    } else if (code == GS_USB_RETURN || code == GS_USB_KEYPAD_ENTER) {
        if (!typed)
            return;
        phase = CHECKING;
        tell_login(LOGIN_CHECK);
        dirty |= DRAW_FIELD;
    } else if (code == GS_USB_BACKSPACE) {
        if (typed) {
            /* Take off the last character (and all of its UTF-8 bytes). */
            do
                password[--typed] = '\0';
            while (typed && (password[typed] & 0xc0) == 0x80);
            dirty |= DRAW_FIELD;
        }
    } else if (!ctrl && !(e->mods & GS_MOD_SYSTEM)) {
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
            dirty |= DRAW_FIELD;
        }
    }
    cursor_on = true;
    next_blink = gs_uptime() + BLINK_MS;
}

static void click(const struct ws_event *e)
{
    float x = (float)e->x / canvas.scale, y = (float)e->y / canvas.scale;
    if (e->code != 1)
        return;                                  /* the left button only */

    if (menu_open) {
        int item = menu_item_at(x, y);
        if (item >= 0)
            choose_menu(item);
        else
            open_menu(false);
        return;
    }
    if (y < BAR_H && x < BADGE_X + 16 && phase != CHECKING) {
        open_menu(true);
        return;
    }
    if (setup_running()) {
        setup_click(x, y);
    } else if (phase == CHOOSING) {
        int i = person_at(x, y);
        if (i >= 0)
            pick(i);
    } else if (phase == PASSWORD && on_back(x, y)) {
        unpick();
    }
}

static void pointer_moved(const struct ws_event *e)
{
    if (!menu_open)
        return;
    int item = menu_item_at((float)e->x / canvas.scale, (float)e->y / canvas.scale);
    if (item >= 0 && item != menu_item) {
        menu_item = item;
        dirty |= DRAW_ALL;
    }
}

static void events_letter(const struct gs_message *m)
{
    if (!(m->from_who & GS_WHO_SYSTEM) || m->length < 2 * sizeof(u32))
        return;
    struct windowserver_events letter;
    memset(&letter, 0, sizeof(letter));
    memcpy(&letter, m->data, m->length < sizeof(letter) ? m->length : sizeof(letter));
    if (letter.kind != WINDOWSERVER_EVENTS)
        return;
    u32 n = letter.count;
    if (n > WS_EVENTS_MAX || 2 * sizeof(u32) + n * sizeof(struct ws_event) > m->length)
        return;
    for (u32 i = 0; i < n; i++) {
        const struct ws_event *e = &letter.events[i];
        if (phase == LEAVING || phase == TURNING_OFF)
            break;
        switch (e->kind) {
        case WS_KEY:         key(e); break;
        case WS_BUTTON_DOWN: click(e); break;
        case WS_MOVED:       pointer_moved(e); break;
        }
    }
}

/* The people, read again: after setup, or a change from login. */
void show_people(void)
{
    read_people();
    picked = focus = -1;
    spread = spread_to = spread_from = 0;
    phase = CHOOSING;
    if (count == 1) {
        pick(0);
        spread = spread_to;                  /* already in place */
    }
    dirty |= DRAW_ALL;
}

static void login_letter(const struct gs_message *m)
{
    if (!(m->from_who & GS_WHO_SYSTEM) || m->length < sizeof(u32))
        return;
    u32 kind;
    memcpy(&kind, m->data, sizeof(kind));
    switch (kind) {
    case LOGIN_OK:
    case LOGIN_GO_AWAY:
        forget_password();
        phase = LEAVING;
        break;
    case LOGIN_WRONG:
        if (phase != CHECKING)
            break;
        forget_password();
        phase = PASSWORD;
        shake_start = gs_uptime();
        cursor_on = true;
        next_blink = shake_start + BLINK_MS;
        dirty |= DRAW_FIELD;
        break;
    case LOGIN_PEOPLE_CHANGED:
        if (setup_running()) {
            setup_login_letter(m, kind);     /* the assistant hands over when it's ready */
            break;
        }
        show_people();
        tell_login(LOGIN_ON_SCREEN);         /* so login knows we're showing them */
        break;
    case LOGIN_SETUP_DONE:
    case LOGIN_SETUP_FAILED:
        if (setup_running())
            setup_login_letter(m, kind);
        break;
    }
}

/* ---- Running ---- */

void system_path(char *path, usize size, const char *in_system)
{
    struct gs_volume_info vol;
    char root[300] = "/";
    if (gs_volume(&vol) == GS_OK)
        strlcat(root, vol.name, sizeof(root));
    path_join(path, size, root, in_system);
}

/* Moves the animations on. */
static void tick(u64 now)
{
    if (setup_running())
        setup_tick(now);
    if (spread != spread_to) {
        float t = (float)(now - spread_start) / PICK_MS;
        spread = t >= 1 ? spread_to : spread_from + (spread_to - spread_from) * ease(t);
        if (spread == 0 && spread_to == 0)
            picked = -1;
        dirty |= DRAW_ALL;
    }
    if (shake_start) {
        if (now - shake_start >= SHAKE_MS)
            shake_start = 0;
        dirty |= DRAW_FIELD;
    }
    if (phase == PASSWORD && now >= next_blink) {
        cursor_on = !cursor_on;
        next_blink += BLINK_MS;
        if (next_blink <= now)
            next_blink = now + BLINK_MS;
        dirty |= DRAW_FIELD;
    }
    static u64 minute;
    u64 m = gs_time() / 60;
    if (m != minute) {
        minute = m;
        dirty |= DRAW_BAR;
    }
}

/* How long to sleep before something's due. */
static u64 next_wait(u64 now)
{
    if (spread != spread_to || shake_start || (setup_running() && setup_moving()))
        return FRAME_MS;
    u64 wait = (60 - gs_time() % 60) * 1000;        /* the clock */
    u64 blink = setup_running() ? setup_next_blink() : 0;
    if (blink) {
        u64 b = blink > now ? blink - now : 0;
        if (b < wait)
            wait = b;
    }
    if (phase == PASSWORD) {
        u64 b = next_blink > now ? next_blink - now : 0;
        if (b < wait)
            wait = b;
    }
    if (phase == TURNING_OFF && wait > 1000)
        wait = 1000;
    return wait;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    int login_box = gs_box_open(LOGINWINDOW_BOX, GS_POST_SYSTEM);
    int events_box = gs_box_open("loginwindow.input", GS_POST_SYSTEM);
    if (login_box < 0 || events_box < 0) {
        printf(C_RED "  [loginwindow] can't open its letterboxes: %s" C_RESET "\n",
               gs_error_text(login_box < 0 ? login_box : events_box));
        return 1;
    }

    struct gs_screen_info screen;
    int err = gs_borrow_screen(events_box, "loginwindow.input", &screen);
    if (err == GS_ERR_NOT_FOUND)
        return 0;                            /* no screen: the serial login is all there is */
    if (err) {
        printf(C_RED "  [loginwindow] can't use the screen: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }
    gs_box_bell(events_box, BELL_EVENTS);
    gs_box_bell(login_box, BELL_LOGIN);
    ink_canvas_init(&canvas, (u32 *)screen.pixels, (int)screen.width, (int)screen.height,
                    (int)(screen.row_bytes / 4), (int)screen.scale);
    screen_w = ink_width(&canvas);
    screen_h = ink_height(&canvas);
    cx = whole(screen_w / 2);
    cy = whole(screen_h / 2);

    char path[512], why[80];
    system_path(path, sizeof(path), FONT_PATH);
    font = ink_open_font(path, why, sizeof(why));
    if (!font)
        printf(C_GREY "  [loginwindow] %s %s, so there's no text" C_RESET "\n", FONT_PATH, why);

    read_people();
    if (!count)
        setup_begin();                       /* a brand new disk */
    if (count == 1) {
        pick(0);
        spread = spread_to;                  /* the only one: already in place */
    }

    for (;;) {
        u64 now = gs_uptime();
        tick(now);
        if (phase == TURNING_OFF)
            dirty = 0;                       /* black until the power goes */
        if (dirty & DRAW_ALL) {
            draw_all(now);
        } else {
            if (dirty & DRAW_BAR) {
                draw_bar();
                draw_menu();
            }
            if (dirty & DRAW_FIELD)
                draw_field(now);
        }
        dirty = 0;
        show();
        static bool said;                    /* once: login quietens serial */
        if (!said) {
            tell_login(LOGIN_ON_SCREEN);
            said = true;
        }

        if (phase == LEAVING) {
            fade_to(BACKGROUND);             /* GS/Term starts on the same colour */
            return 0;
        }
        if (phase == TURNING_OFF && gs_uptime() - off_asked > 10000) {
            /* Still here: something cancelled it (a program asked to quit
             * said no). Come back. */
            phase = picked >= 0 ? PASSWORD : CHOOSING;
            dirty |= DRAW_ALL;
        }

        u32 rang = gs_bell_wait(GS_BELL(BELL_EVENTS) | GS_BELL(BELL_LOGIN), next_wait(gs_uptime()));
        struct gs_message m;
        if (rang & GS_BELL(BELL_LOGIN))
            while (gs_box_collect(login_box, &m, 0) >= 0)
                login_letter(&m);
        if (rang & GS_BELL(BELL_EVENTS))
            while (gs_box_collect(events_box, &m, 0) >= 0)
                events_letter(&m);
        memset(&m, 0, sizeof(m));
    }
}
