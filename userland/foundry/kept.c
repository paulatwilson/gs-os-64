/* Foundry: kept pictures (see foundry.h, "Kept pictures").
 *
 * Small pictures drawn once by the CPU and drawn from often by the GPU
 * (sprites, tiles, buildings) are packed into sheets: big see-through
 * pictures, each one share and one GPU picture. So a game with hundreds
 * of sprites still uses only a few of its 64 shares and GPU pictures.
 *
 * Packing is by shelves: a sheet is filled left to right along a shelf
 * as tall as its first picture; a picture that doesn't fit starts a new
 * shelf under it. A sheet counts its pictures: once the last is let go
 * (foundry_drop_kept), all its room is used again. A game that needs new
 * sizes (a new zoom) can forget them all at once and keep them again. A
 * dot of clear room is left round each picture, so smooth stretching
 * never borrows a neighbour's dots. Room is cleared as it's handed out,
 * so a picture's dots start clear however the room was used before. */

#include "foundry.h"

#define SHEET      1024                  /* dots across and down */
#define SHEETS_MAX 16                    /* 4 MB each: 64 MB at the very most */
#define GAP        1

static struct sheet {
    int share, pic;
    u32 *dots;
    u32 width, height;
    u32 shelf_y, shelf_h, x;             /* the shelf being filled, and how far along */
    u32 pictures;                        /* kept in it and not let go */
} sheets[SHEETS_MAX];
static int nsheets;

static bool new_sheet(u32 width, u32 height)
{
    if (nsheets == SHEETS_MAX)
        return false;
    struct gs_share_info info;
    if (gs_share_make((usize)width * height * 4, &info) < 0)
        return false;
    int pic = foundry_new_picture(info.number, 0, width, height, width * 4, GS_GPU_BGRA,
                                  GS_GPU_DRAW_FROM);
    if (pic <= 0) {
        gs_share_drop(info.number);
        return false;
    }
    sheets[nsheets++] = (struct sheet){ info.number, pic, (u32 *)info.address, width, height, 0, 0, 0, 0 };
    return true;
}

/* Room in sheet s for w by h (gap included), or false. */
static bool fit(struct sheet *s, u32 w, u32 h, u32 *x, u32 *y)
{
    if (s->x + w <= s->width && h <= s->shelf_h) {
        *x = s->x;
        *y = s->shelf_y;
        s->x += w;
        return true;
    }
    u32 below = s->shelf_y + s->shelf_h;  /* a new shelf */
    if (w <= s->width && below + h <= s->height) {
        s->shelf_y = below;
        s->shelf_h = h;
        *x = 0;
        *y = below;
        s->x = w;
        return true;
    }
    return false;
}

u32 *foundry_keep(u32 width, u32 height, foundry_kept *k, u32 *row)
{
    if (!k || !width || !height || width > 0xffff || height > 0xffff)
        return NULL;
    u32 w = width + GAP * 2, h = height + GAP * 2, x, y;
    struct sheet *s = NULL;
    for (int i = 0; i < nsheets && !s; i++)
        if (fit(&sheets[i], w, h, &x, &y))
            s = &sheets[i];
    if (!s) {
        /* A new sheet; a picture too big for one gets a sheet of its own size. */
        bool big = w > SHEET || h > SHEET;
        if (!new_sheet(big ? w : SHEET, big ? h : SHEET))
            return NULL;
        s = &sheets[nsheets - 1];
        if (!fit(s, w, h, &x, &y))
            return NULL;
    }
    for (u32 j = 0; j < h; j++)          /* clear, with its ring */
        memset(s->dots + (usize)(y + j) * s->width + x, 0, (usize)w * 4);
    s->pictures++;
    k->sheet = s->pic;
    k->at = (struct gs_rect){ x + GAP, y + GAP, width, height };
    if (row)
        *row = s->width;
    return s->dots + (usize)k->at.y * s->width + k->at.x;
}

void foundry_drop_kept(const foundry_kept *k)
{
    if (!k || k->sheet <= 0)
        return;
    for (int i = 0; i < nsheets; i++) {
        struct sheet *s = &sheets[i];
        if (s->pic == k->sheet && s->pictures > 0) {
            if (--s->pictures == 0)
                s->shelf_y = s->shelf_h = s->x = 0;   /* all its room, for the next */
            return;
        }
    }
}

int foundry_kept_done(const foundry_kept *k)
{
    if (!k || k->sheet <= 0)
        return GS_ERR_BAD_CALL;
    /* With its ring of clear room: after foundry_forget_kept the GPU
     * still has the old pictures' dots there, which smooth stretching
     * and turning would pick up at the edges. */
    struct gs_rect r = { k->at.x - GAP, k->at.y - GAP, k->at.width + GAP * 2, k->at.height + GAP * 2 };
    return foundry_upload(k->sheet, &r);
}

void foundry_draw_kept(const foundry_kept *k, const struct gs_rect *to, float opacity)
{
    if (k && k->sheet > 0)
        foundry_picture(k->sheet, &k->at, to, opacity);
}

void foundry_draw_kept_turned(const foundry_kept *k, const struct gs_rect *to, float opacity,
                             float turn)
{
    if (k && k->sheet > 0)
        foundry_picture_turned(k->sheet, &k->at, to, opacity, turn);
}

void foundry_forget_kept(void)
{
    /* The sheets stay for the next pictures: no new shares. Their room
     * is cleared as foundry_keep hands it out. */
    for (int i = 0; i < nsheets; i++) {
        struct sheet *s = &sheets[i];
        s->shelf_y = s->shelf_h = s->x = s->pictures = 0;
    }
}
