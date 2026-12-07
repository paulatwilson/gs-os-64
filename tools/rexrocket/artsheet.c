/* Rex Rocket art sheets: draft 2's new art, laid out on 320 by 200
 * pictures the way the game will draw it, saved at 3 times size.
 *
 *     artsheet PICTURES-FOLDER
 *
 * The sprites are the game's own (rexrocket/art.h). The scenes here (the
 * briefing, the sticker close-up, the record shop) are first drafts for
 * Paul's notes; they move into the game at build steps 4 and 6. */
#include "game.h"

static const u32 INK = 0xff0a0812, AMBER = 0xffffc860, AMBER_DIM = 0xffd98a00;

/* Rex with his hands free: rex_stand without draft 1's gun. */
static const char *rex_hands_rows[24];
static struct sprite rex_hands = {16, 24, rex_hands_rows};
static void make_rex_hands(void)
{
    for (int j = 0; j < 24; j++)
        rex_hands_rows[j] = rex_stand.rows[j];
    rex_hands_rows[12] = "...kVvvtttsk....";
    rex_hands_rows[13] = "...kVvvtttsk....";
}

/* GS/OS's cursor, as in Ada.64 (U+F814): a 5 by 5 checker, top left
 * filled, standing on the baseline of our letters at y. */
static void cursor_at(int x, int y, u32 c)
{
    for (int j = 0; j < 5; j++)
        for (int i = 0; i < 5; i++)
            if ((i + j) % 2 == 0)
                pixel(x + i, y + 2 + j, c);
}

static void label(int x, int y, const char *s, u32 c) { text_shadow(x, y, s, 1, c); }
static void label_centre(int cx, int y, const char *s, u32 c) { label(cx - text_width(s, 1) / 2, y, s, c); }

/* A box with a dark edge and a lighter top edge. */
static void panel(int x, int y, int w, int h, u32 face, u32 edge, u32 light)
{
    box(x, y, w, h, edge);
    box(x + 1, y + 1, w - 2, h - 2, face);
    box(x + 1, y + 1, w - 2, 1, light);
}

static void save(const char *dir, const char *name)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.png", dir, name);
    if (!rr_save_fb(path, 3)) {
        fprintf(stderr, "can't save %s\n", path);
        exit(1);
    }
}

/* ---- Shrapnel's briefing ---- */

static void studs(int y)
{
    box(0, y, VW, 20, 0xff1c1822);
    box(0, y, VW, 1, 0xff2e2836);
    for (int x = 6; x < VW; x += 14) {
        box(x, y + 8, 4, 4, 0xff8a92a0);
        pixel(x, y + 8, 0xffe8eef6);
    }
}

static void amber_screen(int x, int y, int w, int h)
{
    box(x - 3, y - 3, w + 6, h + 6, 0xff0c0a08);
    box(x, y, w, h, 0xff241200);
    for (int j = 1; j < h; j += 2)          /* scanlines */
        shade(x, y + j, w, 1, 0xff000000, 70);
}

static void tape(int x, int y, int w, int h)
{
    box(x, y, w, h, 0xff8e8e94);
    for (int i = 0; i < w; i += 3)
        pixel(x + i, y + (i * 7) % h, 0xff6e6e76);
    box(x, y, w, 1, 0xffb0b0b8);
}

static void safety_pin(int x, int y)
{
    box(x, y, 14, 1, 0xffd8dee8);
    box(x, y + 3, 14, 1, 0xffd8dee8);
    box(x + 13, y, 2, 4, 0xffd8dee8);
    box(x - 2, y - 1, 3, 6, 0xffb8c0cc);
}

static void briefing(void)
{
    box(0, 0, VW, VH, 0xff120e18);
    studs(0);
    studs(180);
    panel(22, 14, 276, 172, 0xff3a3944, 0xff16141c, 0xff5a5866);
    tape(22, 20, 34, 9);
    tape(262, 160, 36, 9);
    safety_pin(250, 22);
    safety_pin(36, 166);
    /* The stickers' edges peep out round the screen. */
    box(270, 70, 20, 22, 0xfff0ece0);
    box(30, 96, 14, 26, 0xffc02850);
    amber_screen(48, 34, 224, 128);
    sprite(&shrapnel_face, 58, 46, false, 0, false, 2);
    text(120, 46, "LEVEL 1: DOWNTOWN", 1, AMBER);
    text(120, 60, "BUILD:  THE BOARD", 1, AMBER_DIM);
    text(120, 72, "NEEDS:  2 CHIPS", 1, AMBER_DIM);
    text(120, 84, "        1 DISK", 1, AMBER_DIM);
    text(120, 96, "FIND:   THE KEYTAR", 1, AMBER_DIM);
    text(58, 112, "WAKE UP, REX. THE CITY'S ON", 1, AMBER);
    text(58, 122, "FIRE AND YOUR HAIR'S STILL", 1, AMBER);
    text(58, 132, "PERFECT.", 1, AMBER);
    cursor_at(108, 132, AMBER);
    text(58, 148, "(PAUL WRITES)", 1, 0xff8a5a10);
}

/* ---- The back of Shrapnel's case ---- */

static void sticker(int x, int y, int w, int h, u32 face, const char *a, const char *b, int size, u32 ink)
{
    box(x + 3, y + 3, w, h, 0xff101014);     /* shadow */
    box(x, y, w, h, 0xfff4f0e6);             /* the white edge */
    box(x + 2, y + 2, w - 4, h - 4, face);
    int line = 8 * size;
    int top = y + (h - (b ? 2 * line - size : line - size)) / 2;
    text(x + (w - text_width(a, size)) / 2, top, a, size, ink);
    if (b)
        text(x + (w - text_width(b, size)) / 2, top + line, b, size, ink);
    for (int i = 0; i < 6; i++)              /* a peeling corner */
        box(x + w - 6 + i, y + i, 6 - i, 1, 0xffd8d2c4);
}

static void close_up(void)
{
    box(0, 0, VW, VH, 0xff120e18);
    studs(0);
    studs(180);
    panel(22, 14, 276, 172, 0xff767c8a, 0xff2a2c34, 0xffa8aebc);
    for (int y = 18; y < 184; y += 3)       /* brushed */
        shade(24, y, 272, 1, 0xffffffff, 18);
    for (int i = 0; i < 4; i++) {           /* screws */
        int x = i % 2 ? 282 : 30, y = i / 2 ? 170 : 22;
        box(x, y, 7, 7, 0xff4a4e58);
        box(x + 1, y + 3, 5, 1, 0xff202228);
    }
    sticker(40, 30, 112, 58, INK, "DEPECHE", "MODE", 2, 0xffe8e8f0);
    sticker(170, 26, 110, 62, 0xff30b8c8, "PET SHOP", "BOYS", 2, INK);
    sticker(44, 104, 104, 58, 0xffe05a9a, "NEW", "ORDER", 2, 0xfffff4fa);
    sticker(166, 100, 112, 62, 0xff6a7a3a, "THE", "CLASH", 2, 0xfff0e8c8);
    tape(150, 86, 30, 10);
    label_centre(VW / 2, 168, "OI. EYES UP HERE. (PAUL WRITES)", AMBER);
}

/* ---- Maddox Grim's record shop ---- */

static void poster(int x, int y, u32 face, u32 shape, const char *a, const char *b, u32 ink, int kind)
{
    box(x, y, 52, 60, 0xff0c0a10);
    box(x + 1, y + 1, 50, 58, face);
    if (kind == 0)                           /* a ring */
        for (int j = -14; j <= 14; j++)
            for (int i = -14; i <= 14; i++)
                if (i * i + j * j <= 196 && i * i + j * j >= 100)
                    pixel(x + 26 + i, y + 22 + j, shape);
    if (kind == 1)                           /* a slope */
        for (int i = 0; i < 40; i++)
            box(x + 6 + i, y + 36 - i * 3 / 4, 2, 2, shape);
    if (kind == 2) {                         /* a 5 1/4 inch disk */
        box(x + 11, y + 5, 30, 30, INK);
        box(x + 12, y + 6, 28, 28, 0xff2a2834);
        box(x + 38, y + 13, 3, 4, face);     /* the write notch */
        box(x + 15, y + 8, 20, 6, 0xfff0eef6);
        box(x + 16, y + 10, 10, 1, 0xffe0283c);
        for (int j = -4; j <= 4; j++)
            for (int i = -4; i <= 4; i++)
                if (i * i + j * j <= 16)
                    pixel(x + 26 + i, y + 21 + j, i * i + j * j <= 4 ? face : 0xff6a5a48);
        box(x + 25, y + 27, 3, 6, 0xff6a5a48);
        pixel(x + 18, y + 21, 0xff6a5a48);
        (void)shape;
    }
    if (kind == 3)                           /* a zigzag */
        for (int i = 0; i < 4; i++) {
            box(x + 14 + i * 2, y + 6 + i * 7, 12, 4, shape);
            box(x + 22 - i * 2, y + 9 + i * 7, 12, 4, shape);
        }
    text(x + 26 - text_width(a, 1) / 2, y + 40, a, 1, ink);
    text(x + 26 - text_width(b, 1) / 2, y + 49, b, 1, ink);
}

static void record_bin(int x, int y, int w)
{
    static const u32 sleeves[] = {0xffe04050, 0xff3d6fd0, 0xffffcc33, 0xff39c46a, 0xff8a5cf0, 0xfff0ece0, 0xffff8a3a, 0xff2a2a34};
    for (int i = 0; i < (w - 6) / 5; i++) {
        int h = 12 + (i * 7) % 5;
        u32 c = sleeves[(i * 5 + x) % 8];
        box(x + 3 + i * 5, y - h + 4, 5, h, INK);
        box(x + 4 + i * 5, y - h + 5, 3, h - 1, c);
    }
    panel(x, y, w, 26, 0xff8a5a30, 0xff2a1a0e, 0xffb07a44);
    box(x + 4, y + 10, w - 8, 2, 0xff5a3a1e);
}

static void shop(void)
{
    for (int x = 0; x < VW; x++)
        box(x, 0, 1, 146, x % 8 < 4 ? 0xff2a1838 : 0xff301c40);
    box(0, 140, VW, 6, 0xff1a1020);
    for (int y = 146; y < VH; y += 8)        /* lino */
        for (int x = 0; x < VW; x += 8)
            box(x, y, 8, 8, ((x + y) / 8) % 2 ? 0xff1c1a24 : 0xffcac6d4);
    /* The sign. */
    panel(96, 4, 128, 24, 0xff3a2210, 0xff140a04, 0xff6b4322);
    text(160 - text_width("MADDOX GRIM", 1) / 2, 8, "MADDOX GRIM", 1, 0xffffd447);
    text(160 - text_width("RECORDS", 1) / 2, 17, "RECORDS", 1, 0xffd19a1f);
    /* The window: the street at night, and the flyer. */
    box(6, 30, 66, 94, 0xff0c0a10);
    box(9, 33, 60, 88, 0xff141634);
    for (int i = 0; i < 40; i++)
        pixel(10 + (i * 37) % 58, 60 + (i * 23) % 58, i % 3 ? 0xffffe08a : 0xff50e0ff);
    box(9, 76, 60, 2, 0xff0c0a10);
    box(38, 33, 2, 88, 0xff0c0a10);
    box(14, 60, 52, 54, 0xfff0e8d0);
    box(14, 60, 52, 1, 0xffffffff);
    text(17, 64, "SECRET!", 1, 0xffe0303a);
    text(17, 75, "IN A", 1, INK);
    text(17, 84, "BRIEFING", 1, INK);
    text(17, 95, "DOWN,", 1, INK);
    text(17, 104, "DOWN, S", 1, INK);
    box(36, 57, 8, 5, 0xffb0b0b8);           /* tape */
    /* Posters of the four bands: our own drawings and our own letters. */
    poster(84, 32, 0xffc0303a, INK, "DEPECHE", "MODE", 0xfff0f0f0, 0);
    poster(142, 32, 0xffff9a3a, 0xfff4f0e6, "PET SHOP", "BOYS", INK, 1);
    poster(200, 32, 0xff2f6fd6, 0xff8ae0ff, "NEW", "ORDER", 0xfff0f0f0, 2);
    poster(258, 32, 0xff16121c, 0xffe05a9a, "THE", "CLASH", 0xffe05a9a, 3);
    /* The counter, Maddox behind it, his hat on top. */
    sprite(&maddox, 270, 98, true, 0, false, 1);
    panel(236, 118, 80, 28, 0xff6b4322, 0xff2a1a0e, 0xff9a6838);
    box(236, 118, 80, 3, 0xff9a6838);
    sprite(&tricorn, 240, 112, false, 0, false, 1);
    panel(292, 106, 22, 12, 0xff4a4e58, 0xff16141c, 0xff6c7686);   /* the record player */
    box(296, 108, 14, 3, INK);
    /* The record bins, and Rex. */
    record_bin(84, 120, 66);
    record_bin(160, 120, 66);
    sprite(&rex_hands, 44, 122, false, 0, false, 1);
    /* What Maddox says. */
    const char *line = "AH. A CUSTOMER. WE GET ONE A DECADE.";
    int w = text_width(line, 1) + 8;
    box(VW - w - 6, 154, w, 13, 0xfff4f0e6);
    text(VW - w - 2, 157, line, 1, INK);
    box(VW - 40, 150, 6, 4, 0xfff4f0e6);
    box(0, 176, VW, 24, 0xff0c0a10);
    label_centre(VW / 2, 182, "MADDOX GRIM RECORDS: HIDDEN IN EVERY LEVEL", 0xffc0bcd8);
}

/* ---- The weapons ---- */

static void weapons(void)
{
    box(0, 0, VW, VH, 0xff16121c);
    centred(6, "THE WEAPONS", 2, 0xffffd447);
    static const struct { const char *name, *does; const struct sprite *icon, *held; int hx, hy; } w[] = {
        {"KEYTAR", "SOUND WAVES", &keytar, &keytar_held, 2, 10},
        {"ARC GLOVE", "A CHAIN SPARK", &arc_glove, &glove_held, 9, 9},
        {"DEBUGGER", "SYNTAX ERROR", &debugger, &debugger_held, 10, 10},
    };
    for (int i = 0; i < 3; i++) {
        int cx = 54 + i * 106;
        box(cx - 50, 28, 100, 166, 0xff201a2a);
        label_centre(cx, 34, w[i].name, 0xffffffff);
        sprite(w[i].icon, cx - 24, 46, false, 0, false, 3);
        int rx = cx - 44, ry = 104;
        sprite(&rex_hands, rx, ry, false, 0, false, 2);
        sprite(w[i].held, rx + w[i].hx * 2, ry + w[i].hy * 2, false, 0, false, 2);
        label_centre(cx, 182, w[i].does, 0xffc0bcd8);
    }
    /* What each does. */
    for (int k = 0; k < 3; k++)
        sprite(&wave, 66 + k * 10, 120, false, 0, false, 2);
    sprite(&spark, 160, 124, false, 0, false, 1);
    sprite(&walker1, 194, 130, true, 0, false, 1);
    sprite(&drone1, 180, 108, true, 0, false, 1);
    box(260, 126, 30, 9, 0xff0e3a1a);
    text(262, 127, "0X1F", 1, 0xff39c46a);
    sprite(&walker1, 280, 146, true, 0, true, 1);
    text(244, 166, "SYNTAX ERROR", 1, 0xffff2f45);
}

/* ---- The people, big ---- */

static void people(void)
{
    box(0, 0, VW, VH, 0xff16121c);
    box(4, 4, 124, 192, 0xff201a2a);
    sprite(&maddox, 36, 24, false, 0, false, 3);
    sprite(&tricorn, 42, 116, false, 0, false, 3) ;
    label_centre(66, 140, "MADDOX GRIM", 0xffffd447);
    label_centre(66, 152, "ONCE OF MADDOX", 0xffc0bcd8);
    label_centre(66, 162, "AND THE REAPERS", 0xffc0bcd8);
    box(134, 4, 182, 112, 0xff201a2a);
    static const struct sprite *faces[] = {&shrapnel_face, &shrapnel_blink, &shrapnel_wink};
    for (int i = 0; i < 3; i++) {
        amber_screen(142 + i * 58, 14, 52, 56);
        sprite(faces[i], 144 + i * 58, 18, false, 0, false, 2);
    }
    label_centre(225, 80, "SHRAPNEL", AMBER);
    label_centre(225, 92, "TALKING, BLINKING, WINKING", 0xffc0bcd8);
    box(134, 122, 182, 74, 0xff201a2a);
    box(160, 128, 64, 64, 0xff2a1838);
    sprite(&shop_door, 168, 112 + 16, false, 0, false, 2);
    sprite(&rex_hands, 250, 140, false, 0, false, 2);
    label_centre(196 + 60, 128, "THE SHOP DOOR", 0xffc0bcd8);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: artsheet PICTURES-FOLDER\n");
        return 2;
    }
    rr_init();
    make_rex_hands();
    briefing();
    save(argv[1], "art-1-briefing");
    close_up();
    save(argv[1], "art-2-stickers");
    shop();
    save(argv[1], "art-3-record-shop");
    weapons();
    save(argv[1], "art-4-weapons");
    people();
    save(argv[1], "art-5-people");
    return 0;
}
