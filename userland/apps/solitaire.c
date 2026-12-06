/* Solitaire: Klondike for the GS/OS 64 desktop.
 *
 * The four suits are four 8-bit computers, drawn as little pictures of
 * the machines (not their makers' logos): the Apple ][ and the ZX
 * Spectrum are red, the Commodore 64 and the IBM PC are black. The backs
 * carry the GS/OS 64 badge. Paul's choices (6 Dec 2026): red and black,
 * Draw 1 by default with Draw 3 in the Game menu, and moves and time in
 * the info bar.
 *
 * Play: drag cards (a run of face-up cards moves together); click the
 * deck to turn cards over; double-click a card to send it up to its
 * foundation; right-click sends everything that can go up. Space or
 * Return turns the deck over too. When every card is face up and the
 * deck is used, the rest go up by themselves, and winning sets the
 * cards bouncing.
 *
 * The program draws its own window with Ink through the window server
 * (like windowtest), since the Toolbox has no drawing area yet. All
 * sizes are in points; the window server's dots are points times
 * `scale`. The game itself (dealing, the rules, undo) knows nothing of
 * drawing, so it can be tested on its own.
 *
 * Settings: Home/Settings/Solitaire.ini, `draw = 1` or `3`. */

#include "gs.h"
#include "ink.h"
#include "math.h"
#include "settings.h"
#include "windowserver.h"
#include "keyboard.h"
#include "musicshop.h"
#include "ensoniq.h"                         /* DOC_CLOCK */

/* ---- The game ---- */

#define CARDS     52
#define FACE_UP   0x80          /* a card is its number (suit * 13 + rank) and this bit */
#define RANK(c)   (((c) & 0x7f) % 13)          /* 0 is the ace, 12 the king */
#define SUIT(c)   (((c) & 0x7f) / 13)
#define RED(c)    (SUIT(c) % 2 == 0)

enum { APPLE2, C64, SPECTRUM, IBMPC };          /* the suits */
enum { STOCK, WASTE, FOUND, TABLE = FOUND + 4, PILES = TABLE + 7 };

struct game {
    u8  count[PILES];
    u8  cards[PILES][CARDS];
    u8  draw;                   /* 1 or 3 */
    u32 moves;
};

#define UNDO_MAX 256
static struct game g, undo_stack[UNDO_MAX];
static int undo_count;

static u8 *top(int p) { return g.count[p] ? &g.cards[p][g.count[p] - 1] : NULL; }

static u32 random32(void)
{
    u32 r;
    gs_random(&r, sizeof(r));
    return r;
}

static void deal(int draw)
{
    u8 deck[CARDS];
    for (int i = 0; i < CARDS; i++)
        deck[i] = (u8)i;
    for (int i = CARDS - 1; i > 0; i--) {
        int j = (int)(random32() % (u32)(i + 1));
        u8 t = deck[i]; deck[i] = deck[j]; deck[j] = t;
    }
    memset(&g, 0, sizeof(g));
    g.draw = (u8)draw;
    int n = 0;
    for (int col = 0; col < 7; col++)
        for (int k = 0; k <= col; k++)
            g.cards[TABLE + col][g.count[TABLE + col]++] = deck[n++] | (k == col ? FACE_UP : 0);
    while (n < CARDS)
        g.cards[STOCK][g.count[STOCK]++] = deck[n++];
    undo_count = 0;
}

static void remember(void)
{
    if (undo_count == UNDO_MAX) {                   /* forget the oldest */
        memmove(undo_stack, undo_stack + 1, sizeof(undo_stack[0]) * (UNDO_MAX - 1));
        undo_count--;
    }
    undo_stack[undo_count++] = g;
}

static bool undo(void)
{
    if (!undo_count)
        return false;
    u32 moves = g.moves;
    g = undo_stack[--undo_count];
    g.moves = moves + 1;                            /* undoing is a move too */
    return true;
}

/* Can `card` (with any cards above it) go onto pile p? */
static bool fits(u8 card, int p, int moving)
{
    u8 *t = top(p);
    if (p >= FOUND && p < TABLE)
        return moving == 1 && (t ? SUIT(*t) == SUIT(card) && RANK(*t) + 1 == RANK(card) : RANK(card) == 0);
    if (p >= TABLE)
        return t ? (*t & FACE_UP) && RED(*t) != RED(card) && RANK(*t) == RANK(card) + 1 : RANK(card) == 12;
    return false;
}

static void flip_tops(void)
{
    for (int p = TABLE; p < PILES; p++)
        if (g.count[p])
            *top(p) |= FACE_UP;
}

/* Moves `n` cards from the top of `from` to `to`, if the rules allow. */
static bool move(int from, int n, int to)
{
    if (from == to || n < 1 || n > g.count[from])
        return false;
    u8 first = g.cards[from][g.count[from] - n];
    if (!(first & FACE_UP) || !fits(first, to, n))
        return false;
    remember();
    memcpy(&g.cards[to][g.count[to]], &g.cards[from][g.count[from] - n], (usize)n);
    g.count[to] += (u8)n;
    g.count[from] -= (u8)n;
    flip_tops();
    g.moves++;
    return true;
}

/* The deck: turn over 1 or 3, or turn the waste back when it's empty. */
static bool turn_deck(void)
{
    if (!g.count[STOCK] && !g.count[WASTE])
        return false;
    remember();
    if (g.count[STOCK]) {
        for (int k = 0; k < g.draw && g.count[STOCK]; k++)
            g.cards[WASTE][g.count[WASTE]++] = g.cards[STOCK][--g.count[STOCK]] | FACE_UP;
    } else {
        while (g.count[WASTE])
            g.cards[STOCK][g.count[STOCK]++] = g.cards[WASTE][--g.count[WASTE]] & (u8)~FACE_UP;
    }
    g.moves++;
    return true;
}

/* Sends the top of `from` to whichever foundation takes it. */
static bool send_up(int from)
{
    for (int f = FOUND; f < TABLE; f++)
        if (g.count[from] && move(from, 1, f))
            return true;
    return false;
}

/* The lowest card that can go up from the waste or the table: the next
 * step when the game finishes itself. Returns its pile, or -1. */
static int next_up(void)
{
    int best = -1, rank = 99;
    for (int p = WASTE; p < PILES; p++) {
        if (p >= FOUND && p < TABLE)
            continue;
        u8 *t = top(p);
        if (!t || !(*t & FACE_UP) || RANK(*t) >= rank)
            continue;
        for (int f = FOUND; f < TABLE; f++)
            if (fits(*t, f, 1)) {
                best = p;
                rank = RANK(*t);
                break;
            }
    }
    return best;
}

static bool won(void)
{
    for (int f = FOUND; f < TABLE; f++)
        if (g.count[f] != 13)
            return false;
    return true;
}

/* Every card is face up and the deck is used: nothing's left to decide. */
static bool all_open(void)
{
    if (g.count[STOCK] || g.count[WASTE] > 1)
        return false;
    for (int p = TABLE; p < PILES; p++)
        for (int k = 0; k < g.count[p]; k++)
            if (!(g.cards[p][k] & FACE_UP))
                return false;
    return true;
}

/* ---- The table's layout, in points ---- */

#define CW      72              /* a card */
#define CH      100
#define GAP     14
#define EDGE    14
#define WIN_W   (2 * EDGE + 7 * CW + 6 * GAP)
#define WIN_H   480
#define TOP_Y   EDGE
#define TABLE_Y (TOP_Y + CH + 18)
#define DOWN    8               /* how much of a face-down card shows under the next */
#define UP      24              /* the same for a face-up card, when there's room */
#define FAN3    15              /* Draw 3: how far apart the waste's top three sit */

static float pile_x(int p)
{
    int col = p == STOCK ? 0 : p == WASTE ? 1 : p < TABLE ? 3 + p - FOUND : p - TABLE;
    return (float)(EDGE + col * (CW + GAP));
}

/* How much of each face-up card shows in table pile p: less in a long one. */
static float up_step(int p)
{
    int downs = 0, ups = 0;
    for (int k = 0; k < g.count[p]; k++)
        (g.cards[p][k] & FACE_UP) ? ups++ : downs++;
    float room = WIN_H - EDGE - TABLE_Y - CH - downs * DOWN;
    return ups > 1 && room < UP * (ups - 1) ? room / (float)(ups - 1) : UP;
}

/* Where card k of pile p sits (its top left). */
static void card_place(int p, int k, float *x, float *y)
{
    *x = pile_x(p);
    *y = p < TABLE ? TOP_Y : TABLE_Y;
    if (p == WASTE) {
        int shown = g.draw == 3 ? 3 : 1, from = g.count[WASTE] - shown;
        if (from < 0) from = 0;
        if (k > from) *x += (float)(k - from) * FAN3;
    } else if (p >= TABLE) {
        float step = up_step(p);
        for (int i = 0; i < k; i++)
            *y += (g.cards[p][i] & FACE_UP) ? step : DOWN;
    }
}

/* ---- Drawing the cards ---- */

#define FELT      INK_HEX(0x1f6e43)
#define FELT_LINE INK_HEX(0x3c8a5e)
#define INK_RED   INK_HEX(0xd0262d)
#define INK_BLACK INK_HEX(0x1c1c24)
#define BACK      INK_HEX(0x34508c)

static ink_font *font;
static ink_path *shape, *cut;

/* Six thin stripes of the GS/OS rainbow filling a box. */
static void rainbow(ink_canvas *c, float x, float y, float w, float h)
{
    for (int i = 0; i < 6; i++)
        ink_rect(c, x, y + h * (float)i / 6, w, h / 6 + 0.05f, ink_rainbow[i]);
}

/* The four machines, drawn in a 32 by 32 box at (x, y), `size` points
 * across: a chunky body in the suit's colour (red or black, so the game
 * still reads at a glance), with a splash of GS/OS colour on each, the
 * way the system's icons are drawn. */
static void machine(ink_canvas *c, int suit, float x, float y, float size, ink_colour colour)
{
    float f = size / 32;
    #define X(v) (x + (v) * f)
    #define Y(v) (y + (v) * f)
    #define S(v) ((v) * f)
    ink_colour white = INK_HEX(0xffffff);
    ink_clear_path(shape);
    ink_clear_path(cut);
    switch (suit) {
    case APPLE2:                /* a monitor on the case, the keyboard sloping in front */
        ink_add_round_rect(shape, X(6), Y(1), S(20), S(15), S(3));
        ink_add_round_rect(shape, X(2.5f), Y(17), S(27), S(6.5f), S(1.5f));
        ink_move_to(shape, X(3), Y(23));
        ink_line_to(shape, X(29), Y(23));
        ink_line_to(shape, X(31.5f), Y(30));
        ink_line_to(shape, X(0.5f), Y(30));
        ink_close(shape);
        ink_fill_path(c, shape, colour);
        rainbow(c, X(9), Y(4), S(14), S(9));            /* the screen */
        ink_rect(c, X(5), Y(25), S(22), S(1.4f), white);
        ink_rect(c, X(4), Y(27.4f), S(24), S(1.4f), white);
        ink_rect(c, X(20), Y(19.2f), S(6), S(1.8f), white);   /* a disk slot */
        break;
    case C64:                   /* the breadbin, with a rainbow over the keys */
        ink_move_to(shape, X(0.5f), Y(29));
        ink_line_to(shape, X(0.5f), Y(16));
        ink_quad_to(shape, X(0.5f), Y(7), X(9), Y(7));
        ink_line_to(shape, X(23), Y(7));
        ink_quad_to(shape, X(31.5f), Y(7), X(31.5f), Y(16));
        ink_line_to(shape, X(31.5f), Y(29));
        ink_close(shape);
        ink_fill_path(c, shape, colour);
        rainbow(c, X(5), Y(10), S(22), S(4));
        for (int row = 0; row < 2; row++)
            for (int k = 0; k < 6; k++)
                ink_round_rect(c, X(3.5f + k * 3.6f), Y(16.5f + row * 4), S(2.6f), S(2.6f), S(0.6f), white);
        ink_round_rect(c, X(8), Y(25), S(13), S(2), S(0.8f), white);
        for (int k = 0; k < 2; k++)
            ink_round_rect(c, X(26), Y(16.5f + k * 4), S(3), S(2.6f), S(0.6f), white);
        break;
    case SPECTRUM:              /* flat, rubber keys, its stripes across one corner */
        ink_add_round_rect(shape, X(0.5f), Y(8), S(31), S(18), S(2.5f));
        ink_add_round_rect(shape, X(2), Y(25), S(28), S(4), S(1.5f));
        ink_fill_path(c, shape, colour);
        for (int row = 0; row < 4; row++)
            for (int k = 0; k < 6; k++)
                ink_round_rect(c, X(3.5f + k * 3), Y(11 + row * 3.4f), S(2), S(2), S(1), white);
        {
            static const u32 stripe[4] = { 0xe03a3e, 0xfdb827, 0x61bb46, 0x009ddc };
            for (int i = 0; i < 4; i++) {           /* red, yellow, green, cyan */
                float a = 20 + i * 2.6f;
                ink_clear_path(cut);
                ink_move_to(cut, X(a), Y(26));
                ink_line_to(cut, X(a + 2), Y(26));
                ink_line_to(cut, X(31.5f), Y(26 - (31.5f - a - 2)));
                ink_line_to(cut, X(31.5f), Y(26 - (31.5f - a)));
                ink_close(cut);
                ink_fill_path(c, cut, INK_HEX(stripe[i]));
            }
        }
        break;
    case IBMPC:                 /* a monitor on the box, two drives, a flat keyboard */
        ink_add_round_rect(shape, X(4.5f), Y(0.5f), S(23), S(14), S(2.5f));
        ink_add_rect(shape, X(13), Y(14), S(6), S(2.4f));
        ink_add_round_rect(shape, X(0.5f), Y(16), S(31), S(8.5f), S(1.5f));
        ink_add_round_rect(shape, X(2.5f), Y(26), S(27), S(5), S(1.5f));
        ink_fill_path(c, shape, colour);
        ink_round_rect(c, X(7.5f), Y(3.5f), S(17), S(8), S(1.2f), INK_HEX(0x009ddc));
        ink_rect(c, X(9.5f), Y(5.5f), S(9), S(1.3f), white);    /* a prompt on the screen */
        ink_rect(c, X(9.5f), Y(8.3f), S(5), S(1.3f), white);
        ink_rect(c, X(15.5f), Y(8.3f), S(1.8f), S(1.3f), INK_HEX(0xfdb827));
        for (int k = 0; k < 2; k++) {
            ink_round_rect(c, X(16 + k * 7.5f), Y(18), S(6.5f), S(4.5f), S(0.8f), white);
            ink_rect(c, X(17 + k * 7.5f), Y(19.7f), S(4.5f), S(1), colour);
        }
        ink_rect(c, X(3.5f), Y(19.5f), S(3), S(1.4f), ink_rainbow[0]);   /* the power light */
        ink_rect(c, X(5), Y(27.8f), S(22), S(1.3f), white);
        break;
    }
    #undef X
    #undef Y
    #undef S
}

static const char *const rank_name[13] = { "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K" };

/* Where the pips go for 2 to 10: (column 0 to 2, row 0 to 12), as on a
 * normal deck. */
static const u8 pips[11][10][2] = {
    [2]  = { {1,0}, {1,12} },
    [3]  = { {1,0}, {1,6}, {1,12} },
    [4]  = { {0,0}, {2,0}, {0,12}, {2,12} },
    [5]  = { {0,0}, {2,0}, {1,6}, {0,12}, {2,12} },
    [6]  = { {0,0}, {2,0}, {0,6}, {2,6}, {0,12}, {2,12} },
    [7]  = { {0,0}, {2,0}, {1,3}, {0,6}, {2,6}, {0,12}, {2,12} },
    [8]  = { {0,0}, {2,0}, {1,3}, {0,6}, {2,6}, {1,9}, {0,12}, {2,12} },
    [9]  = { {0,0}, {2,0}, {0,4}, {2,4}, {1,6}, {0,8}, {2,8}, {0,12}, {2,12} },
    [10] = { {0,0}, {2,0}, {1,2}, {0,4}, {2,4}, {0,8}, {2,8}, {1,10}, {0,12}, {2,12} },
};

static void card_back(ink_canvas *c, float x, float y)
{
    ink_round_rect(c, x, y, CW, CH, 6, INK_HEX(0xffffff));
    ink_round_rect(c, x + 4, y + 4, CW - 8, CH - 8, 4, BACK);
    for (int i = 0; i < 6; i++) {                  /* a rainbow along the top and bottom */
        ink_rect(c, x + 4, y + 12 + i * 1.5f, CW - 8, 1.5f, ink_rainbow[i]);
        ink_rect(c, x + 4, y + CH - 21 + i * 1.5f, CW - 8, 1.5f, ink_rainbow[i]);
    }
    ink_badge(c, x + CW / 2, y + CH / 2, 0.42f);
}

/* ---- The court cards: three original 8-bit characters ----
 *
 * King: a gorilla in a crown. Queen: a wisp in a crown, arms up, her
 * tail trailing away. Jack: a one-eyed alien with an aerial. Our own characters, drawn
 * as pixel art in the suit's red or black (Paul's notes), on a light
 * panel 52 by 62 points with the suit's machine at its top left.
 *
 * Each is a grid 13 pixels wide: # the suit colour, l a lighter shade
 * of it, w white, g gold (the crowns), k near black, . nothing. */

#define PANEL_W 52
#define PANEL_H 62

static const char *const king_px[] = {
    "...g..g..g...",
    "...gggwggg...",
    "...#######...",
    "..#########..",
    "..##wk#kw##..",
    "..#lllllll#..",
    ".##llklkll##.",
    ".##lkkkkkl##.",
    "####lllll####",
    "#############",
    "##.#######.##",
    "##.##lll##.##",
    "##.#lllll#.##",
    "ll.#######.ll",
    "ll.##...##.ll",
    NULL,
};
static const char *const queen_px[] = {
    "...g..g..g...",
    "...gggwggg...",
    "...#######...",
    "..#########..",
    "..##w###w##..",
    "#.#########.#",
    "##.##ww###.##",
    "...##ww####..",
    "...########..",
    "....########.",
    ".....#######.",
    "......######.",
    ".......#####.",
    "........###..",
    ".........#...",
    NULL,
};
static const char *const jack_px[] = {
    ".....###.....",
    "......#......",
    "....#####....",
    "...#######...",
    "..##wwwww##..",
    "..#wwkkkww#..",
    "..#wwkkkww#..",
    "..##wwwww##..",
    "..#########..",
    "..##w###w##..",
    "..###www###..",
    ".###########.",
    ".#l#l###l#l#.",
    ".#.##.#.##.#.",
    "#..#..#..#..#",
    NULL,
};

static void pixels(ink_canvas *c, const char *const *rows, float x, float y, float px,
                   ink_colour ink, ink_colour light)
{
    for (int r = 0; rows[r]; r++)
        for (int k = 0; rows[r][k]; k++) {
            char ch = rows[r][k];
            ink_colour colour = ch == '#' ? ink : ch == 'l' ? light : ch == 'w' ? INK_HEX(0xffffff)
                              : ch == 'g' ? INK_HEX(0xfdb827) : INK_HEX(0x1c1c24);
            if (ch != '.')
                ink_rect(c, x + k * px, y + r * px, px + 0.4f, px + 0.4f, colour);
        }
}

static void court(ink_canvas *c, u8 card, float x, float y)
{
    int r = RANK(card), s = SUIT(card);
    bool red = RED(card);
    ink_colour ink = red ? INK_RED : INK_BLACK;
    ink_round_rect(c, x, y, PANEL_W, PANEL_H, 4, ink);
    ink_round_rect(c, x + 1.5f, y + 1.5f, PANEL_W - 3, PANEL_H - 3, 3,
                   red ? INK_HEX(0xfff0e6) : INK_HEX(0xeef0f6));
    pixels(c, r == 12 ? king_px : r == 11 ? queen_px : jack_px, x + 5.2f, y + 11.5f, 3.2f,
           ink, red ? INK_HEX(0xf2a0a3) : INK_HEX(0x8a8a98));
    machine(c, s, x + 3, y + 3, 10, ink);                         /* the suit */
}

static void card_face(ink_canvas *c, u8 card, float x, float y)
{
    int r = RANK(card), s = SUIT(card);
    ink_colour ink = RED(card) ? INK_RED : INK_BLACK;
    ink_round_rect(c, x, y, CW, CH, 6, INK_HEX(0x9a9aa6));
    ink_round_rect(c, x + 1, y + 1, CW - 2, CH - 2, 5, INK_HEX(0xffffff));

    /* The corners: the rank at the top left and the bottom right. */
    if (font) {
        ink_text(c, font, 15, x + 5, y + 16, rank_name[r], ink);
        float w = ink_text_width(font, 15, rank_name[r]);
        ink_text(c, font, 15, x + CW - 5 - w, y + CH - 6, rank_name[r], ink);
    }

    if (r == 0) {                                   /* the ace: one big machine */
        machine(c, s, x + CW / 2 - 23, y + CH / 2 - 23, 46, ink);
    } else if (r >= 10) {                           /* J, Q, K: the characters */
        court(c, card, x + 10, y + 19);
    } else {                                        /* 2 to 10: pips in the usual places */
        int n = r + 1;
        for (int i = 0; i < n; i++)
            machine(c, s, x + 14 + pips[n][i][0] * 15.5f, y + 17 + pips[n][i][1] * 4.3f, 13, ink);
    }
}

static void card(ink_canvas *c, u8 cd, float x, float y)
{
    (cd & FACE_UP) ? card_face(c, cd, x, y) : card_back(c, x, y);
}

/* An empty place: an outline in the felt, with a ring on the deck's (click
 * to turn the waste back) and an A on a foundation's. */
static void slot(ink_canvas *c, int p)
{
    float x = pile_x(p), y = p < TABLE ? TOP_Y : TABLE_Y;
    ink_round_rect(c, x, y, CW, CH, 6, FELT_LINE);
    ink_round_rect(c, x + 2, y + 2, CW - 4, CH - 4, 4, FELT);
    if (p == STOCK && g.count[WASTE]) {
        ink_circle(c, x + CW / 2, y + CH / 2, 16, FELT_LINE);
        ink_circle(c, x + CW / 2, y + CH / 2, 12, FELT);
    } else if (p >= FOUND && p < TABLE && font) {
        float w = ink_text_width(font, 30, "A");
        ink_text(c, font, 30, x + (CW - w) / 2, y + CH / 2 + 11, "A", FELT_LINE);
    }
}

/* ---- The window ---- */

#define BELL_BOX 0

static struct gs_window win;
static u32 *board;                  /* the table without a dragged run, ready to copy */
static bool board_stale = true, show_wanted = true;
static float scale = 1;

static struct {                     /* a press, and what it may turn into */
    bool down, dragging;
    int pile, from;                 /* the run picked up: from card `from` of `pile` */
    float px, py;                   /* where the press was */
    float dx, dy;                   /* from the pointer to the run's first card */
    float x, y;                     /* the pointer now */
} press;

static struct {                     /* the end: cards going up, then the feast */
    int stage;                      /* 0 none, 1 going up, 2 the feast, 3 done */
    int frame;
} finish;

/* The feast: the 52 cards spill on to the table, and the gorilla, the wisp
 * and the alien jump out of the foundations and eat them, one by one. */
static struct {
    float x, y;                     /* top left */
    u8 card;
    bool eaten;
    u8 bites;                       /* chunks taken out of it so far */
    float bx[3], by[3];             /* where, from its top left */
} spilt[CARDS];

#define CRUMBS 96                   /* bits flying off the cards */
static struct crumb {
    float x, y, vx, vy;
    int life;                       /* frames left; 0 when free */
    ink_colour colour;
} crumbs[CRUMBS];

#define CRITTERS 3
static struct critter {
    const char *const *look[2];     /* mouth shut, mouth open */
    ink_colour colour, light;
    float x, y, vy;                 /* top left; vy while jumping */
    int target;                     /* the card it's after, or -1 */
    int munch;                      /* frames left chewing */
    bool landed;
} critters[CRITTERS];

#define CRITTER_PX 4                /* points a pixel: 52 by 60 */
#define CRITTER_W  (13 * CRITTER_PX)
#define CRITTER_H  (15 * CRITTER_PX)

static u64 started_ms, stopped_ms;  /* the clock: from the first move */
static u64 last_click_ms;
static int last_click_pile = -1;
static int draw_setting = 1;
enum { M_NEW, M_UNDO, M_SEP1, M_DRAW1, M_DRAW3, M_SEP2, M_QUIT };

static bool being_eaten(int card);

static bool dragged(int p, int k) { return press.dragging && p == press.pile && k >= press.from; }

static void render_board(void)
{
    ink_canvas c;
    ink_canvas_init(&c, board, (int)win.width, (int)win.height, (int)win.width, (int)scale);
    ink_fill(&c, FELT);
    if (finish.stage >= 2) {                        /* the feast: what's left of the deck */
        for (int i = 0; i < CARDS; i++)
            if (!spilt[i].eaten && !being_eaten(i))
                card_face(&c, spilt[i].card, spilt[i].x, spilt[i].y);
        board_stale = false;
        return;
    }
    for (int p = 0; p < PILES; p++) {
        slot(&c, p);
        int n = g.count[p], first = 0;
        if (p < TABLE)                              /* up top only the top ones show */
            first = n - (p == WASTE ? 3 : 2);
        for (int k = first < 0 ? 0 : first; k < n && !dragged(p, k); k++) {
            float x, y;
            card_place(p, k, &x, &y);
            card(&c, g.cards[p][k], x, y);
        }
    }
    board_stale = false;
}

static void set_info(void)
{
    char line[96];
    u64 ms = started_ms ? (stopped_ms ? stopped_ms : gs_uptime()) - started_ms : 0;
    u32 secs = (u32)(ms / 1000);
    char next[24] = "";
    if (g.draw != draw_setting)
        snprintf(next, sizeof(next), " (%d from the next game)", draw_setting);
    snprintf(line, sizeof(line), "Draw %d%s\tMoves %u \xc2\xb7 %u:%02u", g.draw, next,
             g.moves, secs / 60, secs % 60);
    static char sent[96];
    if (strcmp(line, sent)) {
        gs_window_text(&win, WS_INFO_BAR, line);
        snprintf(sent, sizeof(sent), "%s", line);
    }
}

static void draw_critters(ink_canvas *c);
static void draw_chewed(ink_canvas *c);
static void banner(ink_canvas *c);

static void present(void)
{
    if (board_stale)
        render_board();
    int b = gs_window_back(&win);
    if (b < 0) {
        show_wanted = true;                         /* wait for a WS_FREE */
        return;
    }
    memcpy(win.pictures[b], board, (usize)win.width * win.height * 4);
    if (press.dragging) {
        ink_canvas c;
        ink_canvas_init(&c, win.pictures[b], (int)win.width, (int)win.height, (int)win.width, (int)scale);
        float step = press.pile >= TABLE ? up_step(press.pile) : UP;
        for (int k = press.from; k < g.count[press.pile]; k++)
            card(&c, g.cards[press.pile][k], press.x - press.dx, press.y - press.dy + (float)(k - press.from) * step);
    }
    if (finish.stage >= 2) {                        /* the feast's eaters, and the banner */
        ink_canvas c;
        ink_canvas_init(&c, win.pictures[b], (int)win.width, (int)win.height, (int)win.width, (int)scale);
        draw_chewed(&c);
        draw_critters(&c);
        if (finish.stage == 3)
            banner(&c);
    }
    gs_window_show(&win, b, 0, 0, (i32)win.width, (i32)win.height);
    show_wanted = false;
}

static void changed(void)
{
    board_stale = show_wanted = true;
    if (g.moves && !started_ms)
        started_ms = gs_uptime();
}

static void update_menus(void)
{
    gs_menus *b = gs_menus_new();
    if (!b)
        return;
    gs_menus_add_menu(b, "Game");
    gs_menus_add_item(b, "New Game", 'N', 0);
    gs_menus_add_item(b, "Undo", 'Z', undo_count && !finish.stage ? 0 : WS_ITEM_DISABLED);
    gs_menus_add_item(b, "", 0, WS_ITEM_SEPARATOR);
    gs_menus_add_item(b, "Draw One", 0, draw_setting == 1 ? WS_ITEM_TICKED : 0);
    gs_menus_add_item(b, "Draw Three", 0, draw_setting == 3 ? WS_ITEM_TICKED : 0);
    gs_menus_add_item(b, "", 0, WS_ITEM_SEPARATOR);
    gs_menus_add_item(b, "Quit", 'Q', 0);
    gs_window_menus(&win, b);                       /* it keeps b */
}

static void music_stop(void);

static void new_game(void)
{
    music_stop();
    deal(draw_setting);
    started_ms = stopped_ms = 0;
    finish.stage = 0;
    press.down = press.dragging = false;
    changed();
}

/* Which pile and card is under (x, y)? The card is -1 on an empty place. */
static bool hit(float x, float y, int *pile, int *card_k)
{
    for (int p = 0; p < PILES; p++) {
        for (int k = g.count[p] - 1; k >= 0; k--) {
            if (p < TABLE && k < g.count[p] - 1)
                break;                              /* only the top card counts up there */
            float cx, cy;
            card_place(p, k, &cx, &cy);
            if (x >= cx && x < cx + CW && y >= cy && y < cy + CH) {
                *pile = p;
                *card_k = k;
                return true;
            }
        }
        float sx = pile_x(p), sy = p < TABLE ? TOP_Y : TABLE_Y;
        if (!g.count[p] && x >= sx && x < sx + CW && y >= sy && y < sy + CH) {
            *pile = p;
            *card_k = -1;
            return true;
        }
    }
    return false;
}

/* Where to put the dragged run: the legal pile its first card overlaps most. */
static int drop_target(void)
{
    float ax = press.x - press.dx, ay = press.y - press.dy, best_area = 0;
    int best = -1, n = g.count[press.pile] - press.from;
    u8 first = g.cards[press.pile][press.from];
    for (int p = FOUND; p < PILES; p++) {
        if (p == press.pile || !fits(first, p, n))
            continue;
        float x, y;
        if (g.count[p])
            card_place(p, g.count[p] - 1, &x, &y);
        else
            x = pile_x(p), y = p < TABLE ? TOP_Y : TABLE_Y;
        float w = CW - (ax > x ? ax - x : x - ax), h = CH - (ay > y ? ay - y : y - ay);
        if (w > 0 && h > 0 && w * h > best_area) {
            best_area = w * h;
            best = p;
        }
    }
    return best;
}

static void start_feast(void);

static void after_move(void)
{
    changed();
    if (won()) {
        stopped_ms = gs_uptime();
        start_feast();
    } else if (all_open() && next_up() >= 0) {
        finish.stage = 1;                           /* the rest go up by themselves */
    }
}

static void click(int pile, int k, bool right)
{
    if (finish.stage == 3) {                        /* the banner: a click deals again */
        new_game();
        return;
    }
    if (finish.stage)
        return;
    if (right) {                                    /* everything that can go up */
        bool any = false;
        for (int p = next_up(); p >= 0 && send_up(p); p = next_up())
            any = true;
        if (any) after_move();
        return;
    }
    if (pile < 0)
        return;
    if (pile == STOCK) {
        if (turn_deck()) after_move();
        return;
    }
    u64 now = gs_uptime();
    bool twice = pile == last_click_pile && now - last_click_ms < 500;
    last_click_pile = pile;
    last_click_ms = now;
    if (twice && k == g.count[pile] - 1 && pile != STOCK && (pile < FOUND || pile >= TABLE) && send_up(pile)) {
        last_click_pile = -1;
        after_move();
    }
}

static void button_down(float x, float y, int button)
{
    int p, k;
    press.down = press.dragging = false;
    if (button != 1 || (!hit(x, y, &p, &k) && finish.stage == 3)) {
        click(-1, -1, button != 1);                 /* right-click: everything up */
        return;
    }
    if (!hit(x, y, &p, &k))
        return;
    press.down = true;
    press.pile = p;
    press.from = k;
    press.px = press.x = x;
    press.py = press.y = y;
    if (k >= 0 && p != STOCK && (g.cards[p][k] & FACE_UP)) {
        float cx, cy;
        card_place(p, k, &cx, &cy);
        press.dx = x - cx;
        press.dy = y - cy;
    } else {
        press.from = -1;                            /* nothing here can be dragged */
    }
}

static void pointer_moved(float x, float y)
{
    if (!press.down)
        return;
    press.x = x;
    press.y = y;
    if (!press.dragging && press.from >= 0 && !finish.stage &&
        (x - press.px) * (x - press.px) + (y - press.py) * (y - press.py) >= 16) {
        press.dragging = true;
        board_stale = true;                         /* the run leaves the table */
    }
    if (press.dragging)
        show_wanted = true;
}

static void button_up(void)
{
    if (!press.down)
        return;
    press.down = false;
    if (!press.dragging) {
        click(press.pile, press.from >= 0 ? press.from : g.count[press.pile] - 1, false);
        return;
    }
    int to = drop_target();
    press.dragging = false;
    if (to >= 0 && move(press.pile, g.count[press.pile] - press.from, to))
        after_move();
    else
        changed();                                  /* back where it came from */
}

/* ---- The feast's music ----
 * Our own tune, played on our own Ensoniq chip through Music Shop
 * (musicshop.h): a square-wave lead, a triangle bass and a noise hi-hat,
 * in sixteenths of TICK_MS. It loops while the feast goes on; the bow
 * gets a short fanfare. Notes are MIDI numbers (60 is middle C), 0 a rest. */

#define TICK_MS 110
struct note { u8 pitch, len; };

static const struct note lead[] = {
    {72,2},{76,2},{79,2},{76,2},{84,4},{79,4},
    {77,2},{81,2},{84,2},{81,2},{89,4},{84,4},
    {79,2},{83,2},{86,2},{83,2},{91,2},{89,2},{86,2},{83,2},
    {84,4},{79,2},{76,2},{72,8},
    {81,2},{79,2},{77,2},{76,2},{77,4},{74,4},
    {79,2},{77,2},{76,2},{74,2},{76,4},{72,4},
    {74,2},{76,2},{77,2},{79,2},{81,2},{83,2},{84,2},{86,2},
    {84,6},{0,2},{84,2},{84,2},{84,4},
};
static const struct note bass[] = {          /* a bar each: root and octave, in eighths */
    {48,2},{60,2},{48,2},{60,2},{48,2},{60,2},{48,2},{60,2},
    {53,2},{65,2},{53,2},{65,2},{53,2},{65,2},{53,2},{65,2},
    {55,2},{67,2},{55,2},{67,2},{55,2},{67,2},{55,2},{67,2},
    {48,2},{60,2},{48,2},{60,2},{48,2},{60,2},{48,2},{60,2},
    {53,2},{65,2},{53,2},{65,2},{53,2},{65,2},{53,2},{65,2},
    {48,2},{60,2},{48,2},{60,2},{48,2},{60,2},{48,2},{60,2},
    {55,2},{67,2},{55,2},{67,2},{55,2},{67,2},{55,2},{67,2},
    {48,2},{60,2},{48,2},{60,2},{48,4},{0,4},
};
static const struct note hats[] = { {1,1},{0,1} };          /* a tick on every eighth */
static const struct note fanfare[] = { {72,2},{76,2},{79,2},{84,3},{0,1},{79,1},{84,8} };

#define VOICES 4
enum { V_LEAD, V_BASS, V_HAT, V_CHOMP };
static const struct {
    u8 page, size, volume;                    /* table start and size (256 << size), loudness */
} voices[VOICES] = { { 0x10, 0, 0x50 }, { 0x11, 0, 0x90 }, { 0x20, 4, 0x28 }, { 0x20, 4, 0x80 } };

static struct {
    bool on, loop, made;
    u64 started;
    const struct note *song[VOICES];
    int length[VOICES];
    int at[VOICES];                            /* the next note */
    u64 next[VOICES], off[VOICES];             /* ms from `started`: next note, this one's end */
    u64 chomp_off;                             /* uptime the crunch stops, or 0 */
} music;

static u8 regs[64][2];
static int reg_count;

static void reg(int r, int v)
{
    if (reg_count < 64) {
        regs[reg_count][0] = (u8)r;
        regs[reg_count][1] = (u8)v;
        reg_count++;
    }
}

static void regs_send(void)
{
    if (reg_count)
        gs_sound_chip((const u8 (*)[2])regs, reg_count, false);
    reg_count = 0;
}

/* The waves, in the chip's memory: a narrow square, a triangle, noise. */
static void make_waves(void)
{
    static u8 w[4096];
    for (int i = 0; i < 256; i++)
        w[i] = i < 64 ? 224 : 32;
    gs_sound_chip_memory(0x1000, w, 256);
    for (int i = 0; i < 256; i++)
        w[i] = (u8)(i < 128 ? 1 + i * 2 : 255 - (i - 128) * 2);
    gs_sound_chip_memory(0x1100, w, 256);
    u32 r = 0x2545F491;
    for (int i = 0; i < 4096; i++) {
        r ^= r << 13;
        r ^= r >> 17;
        r ^= r << 5;
        w[i] = (u8)(1 + r % 255);              /* never 0: that stops the voice */
    }
    gs_sound_chip_memory(0x2000, w, 4096);
    reg(0xE1, (VOICES - 1) * 2);               /* only our voices: a faster, finer chip */
    for (int o = 0; o < VOICES; o++)
        reg(0xA0 + o, 1);
    regs_send();
    gs_sound_chip_volume(15);
    music.made = true;
}

static void voice_note(int o, int pitch)
{
    if (!pitch) {
        reg(0xA0 + o, 1);
        return;
    }
    double hz = 440.0;
    for (int k = 69; k < pitch; k++) hz *= 1.0594630943592953;
    for (int k = 69; k > pitch; k--) hz /= 1.0594630943592953;
    if (o == V_HAT)
        hz = 6000;
    if (o == V_CHOMP)
        hz = 700 + (double)(random32() % 400);   /* a crunch, never quite the same */
    double rate = DOC_CLOCK / (double)(VOICES + 2);
    double f = hz * 131072 / rate / (o == V_HAT ? 16 : 1);
    int res = 0;
    while (res < 7 && f * 2 < 65535.5) {
        f *= 2;
        res++;
    }
    u32 fr = f > 65535 ? 65535 : f < 1 ? 1 : (u32)(f + 0.5);
    reg(0x80 + o, voices[o].page);
    reg(0xC0 + o, voices[o].size << 3 | res);
    reg(0x40 + o, voices[o].volume);
    reg(0x00 + o, (int)(fr & 0xff));
    reg(0x20 + o, (int)(fr >> 8));
    reg(0xA0 + o, 0);
}

static void music_start(bool loop)
{
    if (!music.made)
        make_waves();
    music.on = true;
    music.loop = loop;
    music.started = gs_uptime();
    music.song[V_LEAD] = loop ? lead : fanfare;
    music.length[V_LEAD] = loop ? (int)(sizeof(lead) / sizeof(lead[0])) : (int)(sizeof(fanfare) / sizeof(fanfare[0]));
    music.song[V_BASS] = loop ? bass : NULL;
    music.length[V_BASS] = loop ? (int)(sizeof(bass) / sizeof(bass[0])) : 0;
    music.song[V_HAT] = loop ? hats : NULL;
    music.length[V_HAT] = loop ? 2 : 0;
    for (int o = 0; o < VOICES; o++) {
        music.at[o] = 0;
        music.next[o] = music.off[o] = 0;
        reg(0xA0 + o, 1);
    }
}

static void music_stop(void)
{
    if (!music.on)
        return;
    music.on = false;
    for (int o = 0; o < VOICES; o++)
        reg(0xA0 + o, 1);
    regs_send();
}

/* A crunch, on its own voice, over the music. */
static void chomp_sound(void)
{
    if (!music.made)
        return;
    voice_note(V_CHOMP, 1);
    music.chomp_off = gs_uptime() + 70;
    regs_send();
}

/* Called often (every 16 ms in the feast): starts and ends notes on time. */
static void music_tick(void)
{
    if (music.chomp_off && gs_uptime() >= music.chomp_off) {
        music.chomp_off = 0;
        reg(0xA0 + V_CHOMP, 1);
        regs_send();
    }
    if (!music.on)
        return;
    u64 now = gs_uptime() - music.started;
    bool going = false;
    for (int o = 0; o < VOICES; o++) {
        if (!music.song[o])
            continue;
        if (music.off[o] && now >= music.off[o]) {
            reg(0xA0 + o, 1);                  /* a little gap before the next note */
            music.off[o] = 0;
        }
        while (now >= music.next[o]) {
            if (music.at[o] == music.length[o]) {
                if (!music.loop)
                    break;
                music.at[o] = 0;
            }
            const struct note *n = &music.song[o][music.at[o]++];
            u64 len = (u64)n->len * TICK_MS;
            voice_note(o, n->pitch);
            music.off[o] = n->pitch ? music.next[o] + (o == V_HAT ? 25 : len - len / 6) : 0;
            music.next[o] += len;
        }
        if (music.loop || music.at[o] < music.length[o] || music.off[o])
            going = true;
    }
    regs_send();
    if (!going)
        music.on = false;
}

/* The banner at the end, under the three eaters. */
static void banner(ink_canvas *c)
{
    float w = (float)win.width / scale, h = (float)win.height / scale;
    u32 secs = (u32)((stopped_ms - started_ms) / 1000);
    char line[80];
    snprintf(line, sizeof(line), "You won in %u:%02u with %u moves!", secs / 60, secs % 60, g.moves);
    float top = h / 2 + 10;
    ink_round_rect(c, w / 2 - 170, top, 340, 88, 10, INK_HEX(0x1c1c24));
    for (int i = 0; i < 6; i++)
        ink_rect(c, w / 2 - 150, top + 12 + i * 2, 300, 2, ink_rainbow[i]);
    if (font) {
        float tw = ink_text_width(font, 18, line);
        ink_text(c, font, 18, w / 2 - tw / 2, top + 52, line, INK_HEX(0xffffff));
        const char *again = "Click for a new game";
        tw = ink_text_width(font, 13, again);
        ink_text(c, font, 13, w / 2 - tw / 2, top + 74, again, INK_HEX(0xc8c8d4));
    }
}

/* The feast's three eaters: the court cards' characters, in GS/OS colours,
 * each with a second picture, its mouth open. */
static const char *const gorilla_munch[] = {
    "...g..g..g...", "...gggwggg...", "...#######...", "..#########..", "..##wk#kw##..",
    "..#lllllll#..", ".##llklkll##.", ".##kkkkkkk##.", "####lkkkl####", "#############",
    "##.#######.##", "##.##lll##.##", "##.#lllll#.##", "ll.#######.ll", "ll.##...##.ll", NULL,
};
static const char *const wisp_munch[] = {
    "...g..g..g...", "...gggwggg...", "...#######...", "..#########..", "..##w###w##..",
    "#.#########.#", "##.#kkkk##.##", "...#kkkk###..", "...########..", "....########.",
    ".....#######.", "......######.", ".......#####.", "........###..", ".........#...", NULL,
};
static const char *const alien_munch[] = {
    ".....###.....", "......#......", "....#####....", "...#######...", "..##wwwww##..",
    "..#wwkkkww#..", "..#wwkkkww#..", "..##wwwww##..", "..#########..", "..#kkkkkkk#..",
    "..##kkkkk##..", ".###########.", ".#l#l###l#l#.", ".#.##.#.##.#.", "#..#..#..#..#", NULL,
};

static void draw_critters(ink_canvas *c)
{
    for (int i = 0; i < CRITTERS; i++) {
        struct critter *k = &critters[i];
        bool open = k->munch > 0 && (k->munch / 4) % 2 == 0;
        /* Each moves its own way: the gorilla stomps, the wisp sways, the alien hops. */
        float t = (float)finish.frame, bob = 0;
        if (k->landed && finish.stage == 2 && !k->munch)
            bob = i == 0 ? (float)((finish.frame / 6) % 2) * 2
                : i == 1 ? sinf(t * 0.15f) * 4
                : -fabsf(sinf(t * 0.35f)) * 8;
        pixels(c, k->look[open], k->x, k->y + bob, CRITTER_PX, k->colour, k->light);
    }
}

static void start_feast(void)
{
    float w = (float)win.width / scale, h = (float)win.height / scale;
    int n = 0;
    for (int f = FOUND; f < TABLE; f++)            /* spill the foundations across the table */
        for (int k = 0; k < g.count[f]; k++) {
            spilt[n].card = g.cards[f][k];
            spilt[n].x = (float)(random32() % (u32)(w - CW - 16)) + 8;
            spilt[n].y = (float)(random32() % (u32)(h - CH - 16)) + 8;
            spilt[n].eaten = false;
            spilt[n].bites = 0;
            n++;
        }
    for (; n < CARDS; n++)
        spilt[n].eaten = true;
    static const struct { const char *const *shut, *const *open; u32 colour, light; int from; } who[CRITTERS] = {
        { king_px,  gorilla_munch, 0xf5821f, 0xf9b77e, FOUND },
        { queen_px, wisp_munch,    0x963d97, 0xc99acb, FOUND + 1 },
        { jack_px,  alien_munch,   0x61bb46, 0xa6dc93, FOUND + 3 },
    };
    for (int i = 0; i < CRITTERS; i++) {           /* out of the foundations, with a jump */
        struct critter *k = &critters[i];
        k->look[0] = who[i].shut;
        k->look[1] = who[i].open;
        k->colour = INK_HEX(who[i].colour);
        k->light = INK_HEX(who[i].light);
        k->x = pile_x(who[i].from) + (CW - CRITTER_W) / 2;
        k->y = TOP_Y + CH - CRITTER_H;
        k->vy = -9 - (float)i;
        k->target = -1;
        k->munch = 0;
        k->landed = false;
    }
    memset(crumbs, 0, sizeof(crumbs));
    finish.stage = 2;
    finish.frame = 0;
    board_stale = true;
    music_start(true);
}

static bool being_eaten(int card)
{
    for (int i = 0; i < CRITTERS; i++)
        if (critters[i].munch > 0 && critters[i].target == card)
            return true;
    return false;
}

static void chomp_sound(void);

/* A bite out of the card critter k is chewing: a chunk from the edge
 * nearest its mouth, crumbs flying, and a crunch. */
static void bite(struct critter *k)
{
    int t = k->target;
    if (t < 0 || spilt[t].bites >= 3)
        return;
    int n = spilt[t].bites++;
    static const float across[3] = { 22, 50, 36 }, down[3] = { 0, 2, 16 };   /* left, right, then deep in the middle */
    spilt[t].bx[n] = across[n] + (float)((int)(random32() % 7) - 3);
    spilt[t].by[n] = down[n];
    float cx = spilt[t].x + spilt[t].bx[n], cy = spilt[t].y + spilt[t].by[n];
    ink_colour shades[4] = { INK_HEX(0xffffff), INK_HEX(0xffffff), INK_HEX(0xd0262d), INK_HEX(0x1c1c24) };
    for (int i = 0, made = 0; i < CRUMBS && made < 14; i++) {
        struct crumb *b = &crumbs[i];
        if (b->life)
            continue;
        b->x = cx;
        b->y = cy;
        b->vx = (float)((int)(random32() % 13) - 6) * 0.6f;
        b->vy = -(float)(random32() % 6) - 2;
        b->life = 18 + (int)(random32() % 12);
        b->colour = shades[random32() % 4];
        made++;
    }
    chomp_sound();
}

/* The card being chewed: shaking, with its bites taken out, so what's
 * under it shows through. Drawn on its own and copied over dot by dot. */
static void draw_chewed(ink_canvas *c)
{
    static u32 *card_dots;
    int s = (int)scale, w = CW * s, h = CH * s;
    if (!card_dots && !(card_dots = malloc((usize)w * h * 4)))
        return;
    for (int i = 0; i < CARDS; i++) {
        if (spilt[i].eaten || !being_eaten(i))
            continue;
        memset(card_dots, 0, (usize)w * h * 4);
        ink_canvas cc;
        ink_canvas_init(&cc, card_dots, w, h, w, s);
        card_face(&cc, spilt[i].card, 0, 0);
        float shake = (finish.frame % 2 ? 1.5f : -1.5f);
        int ox = (int)((spilt[i].x + shake) * (float)s), oy = (int)(spilt[i].y * (float)s);
        for (int y = 0; y < h; y++) {
            int sy = oy + y;
            if (sy < 0 || sy >= c->height)
                continue;
            for (int x = 0; x < w; x++) {
                int sx = ox + x;
                u32 p = card_dots[y * w + x];
                if (sx < 0 || sx >= c->width || (p >> 24) < 0x80)
                    continue;
                bool bitten = false;
                for (int b = 0; b < spilt[i].bites && !bitten; b++) {
                    float dx = (float)x / (float)s - spilt[i].bx[b], dy = (float)y / (float)s - spilt[i].by[b];
                    float r = 15 + (float)((b * 7 + i) % 4);
                    /* a bite: a round chunk with a toothy edge */
                    float teeth = 1.6f * sinf(atan2f(dy, dx) * 9);
                    bitten = dx * dx + dy * dy < (r + teeth) * (r + teeth);
                }
                if (!bitten)
                    c->pixels[(u64)sy * c->stride + sx] = p;
            }
        }
    }
    for (int i = 0; i < CRUMBS; i++)
        if (crumbs[i].life)
            ink_rect(c, crumbs[i].x, crumbs[i].y, 4, 4, crumbs[i].colour);
}

/* The nearest card no one else is after. */
static int nearest(const struct critter *k)
{
    int best = -1;
    float best_d = 0;
    for (int i = 0; i < CARDS; i++) {
        if (spilt[i].eaten)
            continue;
        bool taken = false;
        for (int j = 0; j < CRITTERS; j++)
            if (&critters[j] != k && critters[j].target == i)
                taken = true;
        if (taken)
            continue;
        float dx = spilt[i].x - k->x, dy = spilt[i].y - k->y, d = dx * dx + dy * dy;
        if (best < 0 || d < best_d) {
            best = i;
            best_d = d;
        }
    }
    return best;
}

/* One step of the end: a card goes up by itself, or the feast moves on a
 * frame. Returns nothing; asks for a new picture. */
static void finish_step(void)
{
    if (finish.stage == 1) {
        int p = next_up();
        if (p >= 0 && send_up(p))
            after_move();
        else
            finish.stage = 0;
        return;
    }
    if (finish.stage != 2)
        return;
    finish.frame++;
    float w = (float)win.width / scale, h = (float)win.height / scale;
    bool any = false;
    for (int i = 0; i < CRITTERS; i++) {
        struct critter *k = &critters[i];
        if (!k->landed) {                           /* the jump out */
            k->vy += 0.8f;
            k->y += k->vy;
            k->x += (float)(i - 1) * 2.5f;
            if (k->vy > 0 && k->y >= TABLE_Y) {
                k->y = TABLE_Y;
                k->landed = true;
            }
            any = true;
            continue;
        }
        if (k->munch > 0) {                         /* chewing: three bites, then it's gone */
            k->munch--;
            if (k->target >= 0 && (k->munch == 20 || k->munch == 14 || k->munch == 8))
                bite(k);
            if (k->munch == 4 && k->target >= 0) {
                spilt[k->target].eaten = true;
                k->target = -1;
                board_stale = true;
            }
            any = true;
            continue;
        }
        if (k->target < 0 || spilt[k->target].eaten)
            k->target = nearest(k);
        if (k->target < 0)
            continue;
        any = true;
        /* It stands over the card's top edge, mouth on it, so the bites show. */
        float tx = spilt[k->target].x + (CW - CRITTER_W) / 2, ty = spilt[k->target].y - CRITTER_H * 0.55f;
        float dx = tx - k->x, dy = ty - k->y, d = sqrtf(dx * dx + dy * dy);
        float speed = 5 + (float)finish.frame / 120;   /* a little faster as they fill up */
        if (d <= speed) {
            k->x = tx;
            k->y = ty;
            k->munch = 24;                          /* chomp, chomp, chomp */
            board_stale = true;                     /* the card leaves the table to shake */
        } else {
            k->x += dx / d * speed;
            k->y += dy / d * speed;
        }
    }
    for (int i = 0; i < CRUMBS; i++) {             /* the crumbs fly and fall */
        struct crumb *b = &crumbs[i];
        if (!b->life)
            continue;
        b->life--;
        b->vy += 0.5f;
        b->x += b->vx;
        b->y += b->vy;
        if (b->y > h)
            b->life = 0;
        any = true;
    }
    if (!any) {                                     /* all eaten: line up for a bow */
        for (int i = 0; i < CRITTERS; i++) {
            critters[i].x = w / 2 - 1.5f * CRITTER_W - 20 + (float)i * (CRITTER_W + 20);
            critters[i].y = h / 2 - CRITTER_H - 6;
        }
        finish.stage = 3;
        music_start(false);                    /* the fanfare for the bow */
    }
    show_wanted = true;
}

static void save_setting(void)
{
    gs_settings *s = gs_settings_open("Solitaire");
    if (!s)
        return;
    gs_settings_set_number(s, "draw", draw_setting);
    gs_settings_save(s);
    gs_settings_close(s);
}

/* A menu choice or its shortcut. Returns false to quit. */
static bool command(int item)
{
    switch (item) {
    case M_NEW:  new_game(); break;
    case M_UNDO:
        if (!finish.stage && undo()) changed();
        break;
    case M_DRAW1:
    case M_DRAW3:
        draw_setting = item == M_DRAW1 ? 1 : 3;
        save_setting();
        if (g.moves == 0) new_game();               /* nothing played yet: deal again now */
        break;
    case M_QUIT: return false;
    }
    return true;
}

/* One event for the window. Returns false to quit. */
static bool event(const struct ws_event *e)
{
    if (gs_window_note(&win, e)) {
        return true;                                /* a picture is free: drawn below */
    }
    switch (e->kind) {
    case WS_CLOSE:
    case WS_REFUSED:
        return false;
    case WS_MENU:
        if ((u32)e->y == gs_window_menu_number(&win) && e->code == 0)
            return command(e->x);
        return true;
    case WS_BUTTON_DOWN:
        button_down((float)e->x / scale, (float)e->y / scale, e->code);
        return true;
    case WS_MOVED:
        pointer_moved((float)e->x / scale, (float)e->y / scale);
        return true;
    case WS_BUTTON_UP:
        button_up();
        return true;
    case WS_KEY: {
        bool cmd = (e->mods & GS_MOD_SYSTEM) || ((e->mods & GS_MOD_CTRL) && (e->mods & GS_MOD_ALT));
        if (cmd && e->code >= 0x04 && e->code <= 0x1d) {
            char k = (char)('A' + e->code - 0x04);
            if (k == 'N') return command(M_NEW);
            if (k == 'Z') return command(M_UNDO);
            if (k == 'Q' || k == 'W') return false;
            return true;
        }
        if (e->count && (e->chars[0] == ' ' || e->chars[0] == '\r'))
            click(STOCK, -1, false);
        return true;
    }
    }
    return true;
}

#ifndef SOLITAIRE_TEST
int main(void)
{
    struct gs_user_info me;
    gs_get_user(&me);
    char box_name[GS_BOX_NAME];
    snprintf(box_name, sizeof(box_name), "%s/solitaire", me.name);
    int box = gs_box_open(box_name, GS_POST_SAME_USER);
    if (box < 0) {
        printf("solitaire: can't open its letterbox: %s\n", gs_error_text(box));
        return 1;
    }
    gs_box_bell(box, BELL_BOX);

    struct gs_volume_info vol;
    char path[300], why[120];
    gs_volume(&vol);
    snprintf(path, sizeof(path), "/%s/System/Fonts/Ada.64", vol.name);
    font = ink_open_font(path, why, sizeof(why));
    shape = ink_new_path();
    cut = ink_new_path();

    gs_settings *s = gs_settings_open("Solitaire");
    if (s) {
        draw_setting = gs_settings_number(s, "draw", 1) == 3 ? 3 : 1;
        gs_settings_close(s);
    }

    int err = gs_window_new(&win, box_name, 0, "Solitaire", WIN_W, WIN_H, WS_PLACE_ANY, 0, 0);
    if (err || !shape || !cut) {
        printf("solitaire: can't open its window: %s\n", gs_error_text(err));
        return 1;
    }
    scale = (float)win.scale;
    board = malloc((usize)win.width * win.height * 4);
    if (!board) {
        printf("solitaire: not enough memory\n");
        return 1;
    }
    new_game();
    update_menus();

    for (;;) {
        if (finish.stage == 1 || finish.stage == 2)
            finish_step();
        music_tick();
        update_menus();                             /* only what changed is sent */
        set_info();
        if (show_wanted)
            present();

        u64 wait = GS_FOREVER;
        if (finish.stage == 1) wait = 90;
        else if (finish.stage == 2 || music.on) wait = 16;
        else if (started_ms && !stopped_ms) wait = 1000 - (gs_uptime() - started_ms) % 1000;
        gs_bell_wait(GS_BELL(BELL_BOX), wait);

        struct gs_message m;
        while (gs_box_collect(box, &m, 0) >= 0) {
            u32 window;
            struct ws_event ev[WS_WINDOW_EVENTS_MAX];
            int n = gs_window_events(&m, &window, ev);
            for (int k = 0; k < n; k++)
                if (window == 0 && !event(&ev[k])) {
                    gs_window_close(&win);
                    return 0;
                }
        }
    }
}
#endif
