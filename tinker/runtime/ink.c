/* Ink.tnkl's functions (docs/tinker-spec.md, milestone 3): drawing on a
 * window's canvas with Ink (ink.h), from its onPaint handler (toolbox.c
 * hands the canvas over). Places and sizes are in points, as Ink's are;
 * a colour is 0xAARRGGBB, as Ink's is (AA is how solid: FF solid, 00
 * not drawn).
 *
 * Fonts are named, as in System/Fonts ("Ada.64", "Ada.64 Mono"): each is
 * opened the first time it's named and kept, so there's nothing for a
 * program to free. */

#include "runtime.h"
#include "ink.h"
#include "gs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The canvas to draw on now: only while its window paints. */
static ink_canvas *drawing(const struct tk_handle *canvas)
{
    const struct tk_canvas *c = canvas->c;
    if (!c->ink)
        tk_rt_stop_here(TK_STOP_NOT_PAINTING);
    return c->ink;
}

static ink_colour colour_of(i64 rgb)
{
    if (rgb < 0 || rgb > 0xffffffff)
        tk_rt_stop_here(TK_STOP_NOT_A_COLOUR);
    return (ink_colour)rgb;
}

void tinker_fill(struct tk_handle *c, i64 colour)
{
    ink_fill(drawing(c), colour_of(colour));
}

void tinker_rect(struct tk_handle *c, double x, double y, double width, double height, i64 colour)
{
    ink_rect(drawing(c), (float)x, (float)y, (float)width, (float)height, colour_of(colour));
}

void tinker_roundRect(struct tk_handle *c, double x, double y, double width, double height, double radius,
                      i64 colour)
{
    ink_round_rect(drawing(c), (float)x, (float)y, (float)width, (float)height, (float)radius,
                   colour_of(colour));
}

void tinker_circle(struct tk_handle *c, double x, double y, double radius, i64 colour)
{
    ink_circle(drawing(c), (float)x, (float)y, (float)radius, colour_of(colour));
}

/* A straight line `width` wide, with round ends. */
void tinker_line(struct tk_handle *c, double x1, double y1, double x2, double y2, double width, i64 colour)
{
    ink_canvas *ink = drawing(c);
    ink_colour ink_c = colour_of(colour);
    ink_path *line = ink_new_path(), *shape = ink_new_path();
    if (!line || !shape) {
        ink_dispose_path(line);
        ink_dispose_path(shape);
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    }
    ink_move_to(line, (float)x1, (float)y1);
    ink_line_to(line, (float)x2, (float)y2);
    ink_stroke(shape, line, (float)width, INK_CAP_ROUND, INK_JOIN_ROUND, 4.0f);
    ink_fill_path(ink, shape, ink_c);
    ink_dispose_path(line);
    ink_dispose_path(shape);
}

/* ---- Fonts ---- */

/* Every font named so far, kept. */
static struct font {
    char *name;
    ink_font *font;
} *fonts;
static i64 font_count, font_room;

/* A font by its name in System/Fonts, opened once and kept. */
static ink_font *font_named(const struct tk_string *name)
{
    for (i64 i = 0; i < font_count; i++)
        if (strcmp(fonts[i].name, name->bytes) == 0)
            return fonts[i].font;
    struct gs_volume_info vol;
    if (strchr(name->bytes, '/') || gs_volume(&vol) != GS_OK)
        tk_rt_stop_here(TK_STOP_NO_FONT);
    char path[400], why[120];
    snprintf(path, sizeof(path), "/%s/System/Fonts/%s", vol.name, name->bytes);
    ink_font *f = ink_open_font(path, why, sizeof(why));
    if (!f)
        tk_rt_stop_here(strcmp(why, ink_out_of_memory) == 0 ? TK_STOP_OUT_OF_MEMORY : TK_STOP_NO_FONT);
    if (font_count == font_room) {
        i64 room = font_room ? font_room * 2 : 4;
        struct font *more = realloc(fonts, (usize)room * sizeof(*more));
        if (!more)
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        fonts = more;
        font_room = room;
    }
    char *kept = malloc((usize)name->len + 1);
    if (!kept)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    memcpy(kept, name->bytes, (usize)name->len + 1);
    fonts[font_count++] = (struct font){ kept, f };
    return f;
}

/* Words with their baseline at y, starting at x; gives back how wide
 * they are. */
double tinker_text(struct tk_handle *c, double x, double y, struct tk_string *words, struct tk_string *font,
                   double size, i64 colour)
{
    ink_canvas *ink = drawing(c);
    ink_colour ink_c = colour_of(colour);
    return ink_text(ink, font_named(font), (float)size, (float)x, (float)y, words->bytes, ink_c);
}

double tinker_textWidth(struct tk_string *words, struct tk_string *font, double size)
{
    return ink_text_width(font_named(font), (float)size, words->bytes);
}

/* ---- Pictures ---- */

static void give_up_picture(void *pic)
{
    ink_dispose_picture(pic);
}

/* An SVG file, read and checked (one using what GS/OS can't draw is
 * refused, with why), or none and the error. Freed once nothing holds
 * it. No memory left stops the program, as anywhere in Tinker. */
struct tk_two tinker_openPicture(struct tk_string *file)
{
    char why[160];
    ink_picture *pic = ink_open_picture(file->bytes, why, sizeof(why));
    struct tk_two r = { 0, 0 };
    if (pic)
        r.a = (i64)tk_rt_handle(pic, give_up_picture);
    else if (strcmp(why, ink_out_of_memory) == 0)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    else
        r.b = (i64)tk_rt_error_about(file->bytes, (usize)file->len, why);
    return r;
}

/* Drawn fitted into the box, centred, keeping its shape; opacity 1 is
 * solid, 0 not there at all. */
void tinker_drawPicture(struct tk_handle *c, struct tk_handle *picture, double x, double y, double width,
                        double height, double opacity)
{
    ink_draw_picture(drawing(c), picture->c, (float)x, (float)y, (float)width, (float)height, (float)opacity);
}

/* Its own size, in its own units (the SVG's viewBox). */
struct tk_two tinker_pictureSize(struct tk_handle *picture)
{
    float width, height;
    ink_picture_size(picture->c, &width, &height);
    double w = width, h = height;
    struct tk_two r;
    memcpy(&r.a, &w, sizeof(r.a));
    memcpy(&r.b, &h, sizeof(r.b));
    return r;
}
