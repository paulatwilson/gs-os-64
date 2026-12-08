/* Ink's GPU engine (GPU step 7; docs/gpu-spec.md, "Ink on the GPU").
 *
 * A canvas from foundry_ink_canvas draws with the GPU into the frame's
 * target, in the order Ink is called, mixed in with Foundry's own
 * drawing (pictures, kept pictures, 3D). Ink still works out how much
 * of each dot a shape covers, exactly as it does in memory; this engine
 * keeps those covers in sheets the GPU draws from, and draws them
 * tinted with the shape's colour. Rectangles need no cover: a shader
 * works their edges out (fd2_rect).
 *
 * Sheets. Each is a 1024 by 1024 picture of 4-byte dots (one share).
 * A cover sheet holds four covers in each dot, one a byte, so it is
 * four "planes" of one byte a dot, each packed by shelves (as kept.c).
 * A colour sheet holds dots already coloured (gradients), packed the
 * same way in one plane. A shape bigger than a sheet is kept in pieces.
 *
 * Kept by key. Ink gives each shape a key (a hash of its outline, from
 * its corner), so a shape drawn the same way again (a panel, a word
 * that didn't change) costs only a draw: nothing worked out, nothing
 * sent. When the sheets or the table are full, everything is let go
 * (after the GPU has finished with it) and kept again as it's drawn.
 *
 * Sending. New covers are written into the sheets' memory as they're
 * made, and sent to the GPU, the changed areas only, just before each
 * command list goes (fd2_on_submit), so the GPU has them before it
 * draws from them. */

#include "foundry_2d.h"
#include "foundry_private.h"
#include "ink.h"

#define SHEET       1024
#define SHEETS_MAX  6                     /* 4 MB each */
#define GAP         1                     /* dots between pieces */
#define PIECE       (SHEET - GAP)         /* the biggest piece */
#define SLOTS       8192                  /* the table of kept shapes (a power of 2) */
#define PIECES_MAX  16384
#define DIRTY_MAX   8

enum { COVER, COLOUR };

struct shelf { u32 y, h, x; };            /* the shelf being filled, and how far along */
static struct sheet {
    int share, pic, kind;
    u8 *bytes;
    struct shelf plane[4];
    struct gs_rect dirty[DIRTY_MAX];     /* changed since last sent */
    int ndirty;
} sheets[SHEETS_MAX];
static int nsheets;

struct piece {
    u8  sheet, plane;
    u16 sx, sy, w, h;                     /* where in the sheet */
    u16 dx, dy;                           /* where in the shape */
};
static struct piece pieces[PIECES_MAX];
static u32 npieces;

static struct slot {
    u64 key;                              /* 0: empty */
    u32 first;                            /* its pieces */
    u16 count, kind;
    i32 ox, oy;                           /* its corner, from the dot its key is seen from */
} slots[SLOTS];
static u32 nslots;

static bool hooked;

/* ---- Sending ---- */

static void dirty(struct sheet *s, u32 x, u32 y, u32 w, u32 h)
{
    struct gs_rect r = { x, y, w, h };
    for (int i = 0; i < s->ndirty; i++) {
        struct gs_rect *d = &s->dirty[i];
        /* Next to the last one on the same shelf: grow it. */
        if (d->y == y && d->height == h && d->x + d->width + GAP >= x && d->x <= x) {
            d->width = x + w - d->x;
            return;
        }
    }
    if (s->ndirty == DIRTY_MAX) {
        /* Full: join everything into one. */
        struct gs_rect *d = &s->dirty[0];
        u32 x0 = d->x, y0 = d->y, x1 = d->x + d->width, y1 = d->y + d->height;
        for (int i = 1; i < s->ndirty; i++) {
            struct gs_rect *e = &s->dirty[i];
            if (e->x < x0) x0 = e->x;
            if (e->y < y0) y0 = e->y;
            if (e->x + e->width > x1) x1 = e->x + e->width;
            if (e->y + e->height > y1) y1 = e->y + e->height;
        }
        s->dirty[0] = (struct gs_rect){ x0, y0, x1 - x0, y1 - y0 };
        s->ndirty = 1;
    }
    s->dirty[s->ndirty++] = r;
}

static void send_sheets(void)
{
    for (int i = 0; i < nsheets; i++) {
        struct sheet *s = &sheets[i];
        for (int k = 0; k < s->ndirty; k++)
            gs_gpu_upload(s->pic, &s->dirty[k]);
        s->ndirty = 0;
    }
}

/* ---- Room ---- */

static bool new_sheet(int kind)
{
    if (nsheets == SHEETS_MAX)
        return false;
    struct gs_share_info info;
    if (gs_share_make((usize)SHEET * SHEET * 4, &info) < 0)
        return false;
    int pic = foundry_new_picture(info.number, 0, SHEET, SHEET, SHEET * 4, GS_GPU_BGRA,
                                  GS_GPU_DRAW_FROM);
    if (pic <= 0) {
        gs_share_drop(info.number);
        return false;
    }
    sheets[nsheets++] = (struct sheet){ .share = info.number, .pic = pic, .kind = kind,
                                        .bytes = (u8 *)info.address };
    return true;
}

/* Room for w by h (the gap included) on a shelf. */
static bool fit(struct shelf *s, u32 w, u32 h, u32 *x, u32 *y)
{
    if (s->x + w <= SHEET && h <= s->h && s->y + h <= SHEET) {
        *x = s->x;
        *y = s->y;
        s->x += w;
        return true;
    }
    u32 below = s->y + s->h;              /* a new shelf */
    if (w <= SHEET && below + h <= SHEET) {
        s->y = below;
        s->h = h;
        *x = 0;
        *y = below;
        s->x = w;
        return true;
    }
    return false;
}

static bool place_piece(int kind, u32 w, u32 h, struct piece *p)
{
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < nsheets; i++) {
            if (sheets[i].kind != kind)
                continue;
            int planes = kind == COVER ? 4 : 1;
            for (int k = 0; k < planes; k++) {
                u32 x, y;
                if (fit(&sheets[i].plane[k], w + GAP, h + GAP, &x, &y)) {
                    p->sheet = (u8)i;
                    p->plane = (u8)k;
                    p->sx = (u16)x;
                    p->sy = (u16)y;
                    p->w = (u16)w;
                    p->h = (u16)h;
                    return true;
                }
            }
        }
        if (pass == 0 && !new_sheet(kind))
            return false;
    }
    return false;
}

/* Let everything go, once the GPU has finished drawing from it. */
static void forget_all(void)
{
    fd_flush(true);
    for (int i = 0; i < nsheets; i++) {
        for (int k = 0; k < 4; k++)
            sheets[i].plane[k] = (struct shelf){ 0 };
        sheets[i].ndirty = 0;
    }
    memset(slots, 0, sizeof(slots));
    nslots = 0;
    npieces = 0;
}

/* Room for a shape w by h, in pieces: their number, or -1. */
static int make_room(int kind, u32 w, u32 h)
{
    u32 across = (w + PIECE - 1) / PIECE, down = (h + PIECE - 1) / PIECE;
    u32 count = across * down;
    for (int attempt = 0; attempt < 2; attempt++) {
        if (npieces + count <= PIECES_MAX && nslots < SLOTS * 3 / 4) {
            u32 first = npieces;
            bool ok = true;
            for (u32 j = 0; j < down && ok; j++) {
                for (u32 i = 0; i < across && ok; i++) {
                    struct piece *p = &pieces[npieces];
                    u32 pw = w - i * PIECE < PIECE ? w - i * PIECE : PIECE;
                    u32 ph = h - j * PIECE < PIECE ? h - j * PIECE : PIECE;
                    if (!place_piece(kind, pw, ph, p))
                        ok = false;
                    else {
                        p->dx = (u16)(i * PIECE);
                        p->dy = (u16)(j * PIECE);
                        npieces++;
                    }
                }
            }
            if (ok)
                return (int)first;
            npieces = first;
        }
        if (attempt == 0)
            forget_all();
    }
    return -1;
}

/* ---- The table ---- */

static struct slot *find(u64 key)
{
    for (u32 i = (u32)key & (SLOTS - 1);; i = (i + 1) & (SLOTS - 1)) {
        if (slots[i].key == key)
            return &slots[i];
        if (!slots[i].key)
            return NULL;
    }
}

static void keep(u64 key, u32 first, u32 count, int kind, int ox, int oy)
{
    if (!key)
        return;
    u32 i = (u32)key & (SLOTS - 1);
    while (slots[i].key && slots[i].key != key)
        i = (i + 1) & (SLOTS - 1);
    if (!slots[i].key)
        nslots++;
    slots[i] = (struct slot){ key, first, (u16)count, (u16)kind, ox, oy };
}

/* ---- Drawing ---- */

static void draw_pieces(u32 first, u32 count, int x, int y, ink_colour colour)
{
    for (u32 i = first; i < first + count; i++) {
        struct piece *p = &pieces[i];
        struct gs_rect from = { p->sx, p->sy, p->w, p->h };
        if (sheets[p->sheet].kind == COVER)
            fd2_cover(sheets[p->sheet].pic, p->plane, &from, x + p->dx, y + p->dy, colour);
        else
            fd2_dots(sheets[p->sheet].pic, &from, x + p->dx, y + p->dy);
    }
}

static void e_rect(ink_canvas *c, float x0, float y0, float x1, float y1, ink_colour colour)
{
    (void)c;
    fd2_rect(x0, y0, x1, y1, colour);
}

static bool e_again(ink_canvas *c, u64 key, int ax, int ay, ink_colour colour)
{
    (void)c;
    struct slot *s = find(key);
    if (!s || s->kind != (colour ? COVER : COLOUR))
        return false;
    draw_pieces(s->first, s->count, ax + s->ox, ay + s->oy, colour);
    return true;
}

static void hook(void)
{
    if (!hooked) {
        fd2_on_submit(send_sheets);
        hooked = true;
    }
}

/* Make room, copy each piece in, keep it as `key` (seen from (ax, ay);
 * 0: not kept), and draw it. */
static void put(int kind, u64 key, int ax, int ay, int x, int y, int w, int h, const void *src,
                int row, ink_colour colour)
{
    hook();
    int first = make_room(kind, (u32)w, (u32)h);
    if (first < 0)
        return;
    u32 count = ((u32)w + PIECE - 1) / PIECE * (((u32)h + PIECE - 1) / PIECE);
    for (u32 i = (u32)first; i < (u32)first + count; i++) {
        struct piece *p = &pieces[i];
        struct sheet *s = &sheets[p->sheet];
        for (u32 r = 0; r < p->h; r++) {
            u32 sy = p->sy + r;
            if (kind == COVER) {
                const u8 *from = (const u8 *)src + (u64)(p->dy + r) * row + p->dx;
                u8 *to = s->bytes + ((u64)sy * SHEET + p->sx) * 4 + p->plane;
                for (u32 k = 0; k < p->w; k++)
                    to[k * 4] = from[k];
            } else {
                const u32 *from = (const u32 *)src + (u64)(p->dy + r) * row + p->dx;
                memcpy(s->bytes + ((u64)sy * SHEET + p->sx) * 4, from, p->w * 4u);
            }
        }
        dirty(s, p->sx, p->sy, p->w, p->h);
    }
    keep(key, (u32)first, count, kind, x - ax, y - ay);
    draw_pieces((u32)first, count, x, y, colour);
}

static void e_cover(ink_canvas *c, u64 key, int ax, int ay, int x, int y, int w, int h,
                    const u8 *cover, int row, ink_colour colour)
{
    (void)c;
    if (w > 0 && h > 0)
        put(COVER, key, ax, ay, x, y, w, h, cover, row, colour);
}

static void e_dots(ink_canvas *c, u64 key, int ax, int ay, int x, int y, int w, int h,
                   const u32 *dots, int row)
{
    (void)c;
    if (w > 0 && h > 0)
        put(COLOUR, key, ax, ay, x, y, w, h, dots, row, 0);
}

static const ink_engine engine = { e_rect, e_again, e_cover, e_dots };

/* ---- For programs (foundry.h) ---- */

bool foundry_ink_canvas(ink_canvas *c, u32 scale)
{
    u32 w, h;
    if (!fd2_target(&w, &h)) {
        ink_canvas_init(c, NULL, 0, 0, 0, (int)scale);
        c->engine = &engine;
        return false;
    }
    ink_canvas_init(c, NULL, (int)w, (int)h, 0, (int)scale);
    c->engine = &engine;
    return true;
}

void foundry_forget_ink(void)
{
    forget_all();
}
