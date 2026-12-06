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

/* ---- The court cards: three original characters of the screen age ----
 *
 * King: Vector, a monarch drawn in glowing wireframe lines.
 * Queen: Daisy, a robot built from a daisy-wheel printer.
 * Jack: Glitch, who lives in a CRT telly and winks as the picture jumps.
 *
 * Each sits in a dark panel 52 by 62 points, framed in the suit's red or
 * black, with the suit's machine on a white tile at the top left. Each
 * suit gives the character its own GS/OS colour. */

#define PANEL_W 52
#define PANEL_H 62

static ink_path *line, *outline;

/* A line along `line`, `width` points wide. */
static void stroke(ink_canvas *c, float width, ink_colour colour)
{
    ink_clear_path(outline);
    ink_stroke(outline, line, width, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(c, outline, colour);
}

/* The same line twice: a soft wide glow, then the bright line. */
static void glow(ink_canvas *c, ink_colour colour)
{
    stroke(c, 3.2f, (colour & 0x00ffffff) | 0x55000000);
    stroke(c, 1.1f, colour);
}

static const u32 accent[4] = { 0x61bb46, 0x009ddc, 0xfdb827, 0xf5821f };  /* per suit */

static void king(ink_canvas *c, float x, float y, ink_colour hue)
{
    #define L(u, v) ink_line_to(line, x + (u), y + (v))
    #define M(u, v) (ink_clear_path(line), ink_move_to(line, x + (u), y + (v)))
    M(15, 21); L(16, 10); L(20.5f, 16); L(26, 7); L(31.5f, 16); L(36, 10); L(37, 21);
    ink_close(line); glow(c, hue);                                 /* the crown */
    M(26, 7); L(26, 3); glow(c, hue);
    M(15, 23); L(37, 23); L(39, 31); L(35, 43); L(26, 48); L(17, 43); L(13, 31);
    ink_close(line); glow(c, hue);                                 /* the face */
    M(18, 30); L(21, 28); L(24, 30); L(21, 32); ink_close(line); glow(c, hue);   /* eyes */
    M(28, 30); L(31, 28); L(34, 30); L(31, 32); ink_close(line); glow(c, hue);
    M(26, 31); L(24.5f, 37); L(27.5f, 37); glow(c, hue);          /* nose */
    M(21, 40); L(31, 40); glow(c, hue);                            /* mouth */
    M(17, 43); L(21, 52); L(26, 57); L(31, 52); L(35, 43); glow(c, hue);   /* the beard */
    M(21, 52); L(26, 48); L(31, 52); glow(c, hue);
    M(3, 62); L(8, 53); L(18, 50); glow(c, hue);                   /* shoulders */
    M(49, 62); L(44, 53); L(34, 50); glow(c, hue);
    #undef L
    #undef M
}

static void queen(ink_canvas *c, float x, float y, ink_colour hue)
{
    ink_colour paper = INK_HEX(0xf3f2ec), grey = INK_HEX(0x9aa0a8), dark = INK_HEX(0x2e2e3a);
    /* Her hair: curls of tractor-feed paper either side, holes down each edge. */
    for (int side = 0; side < 2; side++) {
        float hx = side ? x + 38 : x + 7;
        ink_round_rect(c, hx, y + 17, 7, 26, 3.5f, paper);
        for (int k = 0; k < 6; k++)
            ink_circle(c, hx + (side ? 5.3f : 1.7f), y + 20 + k * 4, 0.7f, grey);
        ink_rect(c, hx + 1, y + 28, 5, 0.8f, grey);           /* the fold */
    }
    /* Her crown: the daisy wheel, petals round a hub. */
    for (int k = 0; k < 12; k++) {
        float a = (float)k * (float)M_PI / 6;
        ink_circle(c, x + 26 + cosf(a) * 8, y + 10 + sinf(a) * 8, 2.1f, hue);
    }
    ink_circle(c, x + 26, y + 10, 5.5f, paper);
    ink_circle(c, x + 26, y + 10, 2.2f, hue);
    /* Her head: an LCD face in a grey case. */
    ink_round_rect(c, x + 13, y + 18, 26, 22, 4, grey);
    ink_round_rect(c, x + 15.5f, y + 20.5f, 21, 15, 2, hue);
    ink_rect(c, x + 19, y + 24, 3, 4, dark);                  /* pixel eyes */
    ink_rect(c, x + 30, y + 24, 3, 4, dark);
    ink_rect(c, x + 20, y + 31, 12, 1.6f, dark);              /* a pixel smile */
    ink_rect(c, x + 18.5f, y + 29.4f, 1.6f, 1.6f, dark);
    ink_rect(c, x + 32, y + 29.4f, 1.6f, 1.6f, dark);
    ink_circle(c, x + 18, y + 38, 0.9f, INK_HEX(0xe03a3e));   /* a power light */
    /* Her body: the printer, paper coming out of it. */
    ink_rect(c, x + 22, y + 40, 8, 4, grey);
    ink_round_rect(c, x + 6, y + 44, 40, 18, 3, grey);
    ink_rect(c, x + 10, y + 48, 32, 2, dark);                 /* the slot */
    ink_rect(c, x + 14, y + 41, 24, 8, paper);                /* the page */
    for (int k = 0; k < 3; k++)
        ink_rect(c, x + 17, y + 42.5f + k * 2, 14 - k * 4, 0.8f, grey);
    for (int i = 0; i < 6; i++)                                /* a rainbow badge */
        ink_rect(c, x + 12 + i * 4.8f, y + 55, 4.8f, 3, ink_rainbow[i]);
}

static void jack(ink_canvas *c, float x, float y, ink_colour hue)
{
    ink_colour white = INK_HEX(0xffffff), dark = INK_HEX(0x1c1c24);
    #define L(u, v) ink_line_to(line, x + (u), y + (v))
    #define M(u, v) (ink_clear_path(line), ink_move_to(line, x + (u), y + (v)))
    M(24, 15); L(17, 5); stroke(c, 1.2f, INK_HEX(0x9aa0a8));      /* the aerial */
    M(28, 15); L(37, 4); stroke(c, 1.2f, INK_HEX(0x9aa0a8));
    ink_circle(c, x + 17, y + 5, 1.8f, hue);
    ink_circle(c, x + 37, y + 4, 1.8f, hue);
    M(13, 47); L(10, 57); stroke(c, 2, hue);                        /* legs */
    M(39, 47); L(42, 57); stroke(c, 2, hue);
    ink_round_rect(c, x + 4, y + 15, 44, 34, 5, hue);               /* the cabinet */
    ink_circle(c, x + 42, y + 25, 2.4f, dark);                      /* knobs */
    ink_circle(c, x + 42, y + 33, 2.4f, dark);
    for (int k = 0; k < 3; k++)
        ink_rect(c, x + 39.5f, y + 39 + k * 2.2f, 5, 1, dark);      /* the speaker */
    /* The screen: test-card bars, with one band jumped sideways. */
    float sx = x + 8, sy = y + 19, sw = 28, sh = 26;
    ink_round_rect(c, sx - 1, sy - 1, sw + 2, sh + 2, 4, dark);
    for (int i = 0; i < 6; i++)
        ink_rect(c, sx + i * sw / 6, sy, sw / 6 + 0.05f, sh, ink_rainbow[i]);
    ink_rect(c, sx, sy + 15, sw, 3, dark);
    for (int i = 0; i < 6; i++) {
        float bx = sx + 3 + i * sw / 6, bw = sw / 6 + 0.05f;
        if (bx + bw > sx + sw) bw = sx + sw - bx;
        if (bw > 0) ink_rect(c, bx, sy + 15, bw, 3, ink_rainbow[i]);
    }
    for (float v = 1; v < sh; v += 2)                              /* scanlines */
        ink_rect(c, sx, sy + v, sw, 0.6f, (dark & 0x00ffffff) | 0x40000000);
    /* His face: one eye open, one winking, a wide grin. */
    ink_circle(c, x + 16, y + 27, 3.2f, white);
    ink_circle(c, x + 16.6f, y + 27.4f, 1.5f, dark);
    M(25, 27.5f); L(28, 25.5f); L(31, 27.5f); stroke(c, 1.6f, white);
    M(14, 34); ink_quad_to(line, x + 22, y + 42, x + 31, y + 33); stroke(c, 1.8f, white);
    #undef L
    #undef M
}

static void court(ink_canvas *c, u8 card, float x, float y)
{
    int r = RANK(card), s = SUIT(card);
    ink_colour ink = RED(card) ? INK_RED : INK_BLACK, hue = INK_HEX(accent[s]);
    if (!line) line = ink_new_path();
    if (!outline) outline = ink_new_path();
    ink_round_rect(c, x, y, PANEL_W, PANEL_H, 4, ink);
    ink_round_rect(c, x + 2, y + 2, PANEL_W - 4, PANEL_H - 4, 2.5f, INK_HEX(0x1c1c24));
    if (line && outline) {
        if (r == 12) king(c, x, y, hue);
        else if (r == 11) queen(c, x, y, hue);
        else jack(c, x, y, hue);
    }
    ink_round_rect(c, x + 3, y + 3, 13, 13, 2.5f, INK_HEX(0xffffff));   /* the suit */
    machine(c, s, x + 4, y + 4, 11, ink);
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

static struct {                     /* the end: cards going up, then bouncing */
    int stage;                      /* 0 none, 1 going up, 2 bouncing, 3 done */
    int pile, left;
    float x, y, vx, vy;
} finish;

static u64 started_ms, stopped_ms;  /* the clock: from the first move */
static u64 last_click_ms;
static int last_click_pile = -1;
static int draw_setting = 1;
enum { M_NEW, M_UNDO, M_SEP1, M_DRAW1, M_DRAW3, M_SEP2, M_QUIT };

static bool dragged(int p, int k) { return press.dragging && p == press.pile && k >= press.from; }

static void render_board(void)
{
    ink_canvas c;
    ink_canvas_init(&c, board, (int)win.width, (int)win.height, (int)win.width, (int)scale);
    ink_fill(&c, FELT);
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

static void new_game(void)
{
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

static void after_move(void)
{
    changed();
    if (won()) {
        stopped_ms = gs_uptime();
        finish.stage = 2;
        finish.pile = FOUND;
        finish.left = 0;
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

/* The banner at the end, over the bouncing cards. */
static void banner(ink_canvas *c)
{
    float w = (float)win.width / scale, h = (float)win.height / scale;
    u32 secs = (u32)((stopped_ms - started_ms) / 1000);
    char line[80];
    snprintf(line, sizeof(line), "You won in %u:%02u with %u moves!", secs / 60, secs % 60, g.moves);
    ink_round_rect(c, w / 2 - 170, h / 2 - 44, 340, 88, 10, INK_HEX(0x1c1c24));
    for (int i = 0; i < 6; i++)
        ink_rect(c, w / 2 - 150, h / 2 - 32 + i * 2, 300, 2, ink_rainbow[i]);
    if (font) {
        float tw = ink_text_width(font, 18, line);
        ink_text(c, font, 18, w / 2 - tw / 2, h / 2 + 8, line, INK_HEX(0xffffff));
        const char *again = "Click for a new game";
        tw = ink_text_width(font, 13, again);
        ink_text(c, font, 13, w / 2 - tw / 2, h / 2 + 30, again, INK_HEX(0xc8c8d4));
    }
}

/* One step of the end: a card goes up, or the bouncing moves on a frame.
 * The bouncing draws straight on to the table without clearing it, so
 * each card leaves a trail, as Windows' Solitaire did. */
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
    if (board_stale)
        render_board();
    ink_canvas c;
    ink_canvas_init(&c, board, (int)win.width, (int)win.height, (int)win.width, (int)scale);
    float w = (float)win.width / scale, h = (float)win.height / scale;
    if (!finish.left) {                             /* launch the next: kings first */
        for (int tries = 0; !g.count[finish.pile] && tries < 4; tries++)
            finish.pile = finish.pile + 1 < TABLE ? finish.pile + 1 : FOUND;
        if (!g.count[finish.pile]) {
            finish.stage = 3;
            banner(&c);
            show_wanted = true;
            return;
        }
        card_place(finish.pile, g.count[finish.pile] - 1, &finish.x, &finish.y);
        finish.vx = (float)(random32() % 9 + 3);
        if (random32() & 1)
            finish.vx = -finish.vx;
        finish.vy = -(float)(random32() % 8);
        finish.left = 1;
        int p = --g.count[finish.pile] ? finish.pile : -1;   /* the next card shows under it */
        if (p < 0)
            slot(&c, finish.pile);
        else
            card(&c, g.cards[p][g.count[p] - 1], pile_x(p), TOP_Y);
    }
    finish.vy += 0.9f;
    finish.x += finish.vx;
    finish.y += finish.vy;
    if (finish.y + CH > h) {
        finish.y = h - CH;
        finish.vy = -finish.vy * 0.75f;
    }
    card_face(&c, g.cards[finish.pile][g.count[finish.pile]], finish.x, finish.y);
    if (finish.x + CW < 0 || finish.x > w) {
        finish.left = 0;
        finish.pile = finish.pile + 1 < TABLE ? finish.pile + 1 : FOUND;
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
        update_menus();                             /* only what changed is sent */
        set_info();
        if (show_wanted)
            present();

        u64 wait = GS_FOREVER;
        if (finish.stage == 1) wait = 90;
        else if (finish.stage == 2) wait = 16;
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
