/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf.
 *
 * Words on the page: NetSurf's layout asks how wide text is, and where to
 * break it; Beagle answers with GS/OS's own fonts, through Ink. Monospace
 * text uses Ada.64 Mono, everything else Ada.64. Bold is drawn twice, a
 * little apart (plot.c), until GS/OS has a bold face.
 *
 * Widths are added up a character at a time, from each character's width
 * at size 1 (Ink's fonts scale evenly), kept in a table: fast enough for
 * long paragraphs, and the same sum every time. */
#include "beagle.h"
#include "gs.h"
#include <string.h>
#include <stdio.h>

#include "utils/utf8.h"
#include "netsurf/plot_style.h"
#include "netsurf/layout.h"

/* NetSurf gives sizes in points at the screen's dots per inch; Beagle
 * sets 96, so a point is 96/72 page pixels. */
#define PIXELS_PER_POINT (96.0f / 72.0f)

static ink_font *sans, *mono;

/* Each font's widths at size 1 for the first characters, worked out the
 * first time they're needed (0 means not yet). */
#define KNOWN 0x3000
static float sans_widths[KNOWN], mono_widths[KNOWN];

bool beagle_open_fonts(void)
{
    struct gs_volume_info vol;
    char path[300], why[120];
    if (gs_volume(&vol) != GS_OK)
        return false;
    snprintf(path, sizeof path, "/%s/System/Fonts/Ada.64", vol.name);
    sans = ink_open_font(path, why, sizeof why);
    snprintf(path, sizeof path, "/%s/System/Fonts/Ada.64 Mono", vol.name);
    mono = ink_open_font(path, why, sizeof why);
    if (!mono)
        mono = sans;
    return sans != NULL;
}

ink_font *beagle_ui_font(void)
{
    return sans;
}

ink_font *beagle_font(const plot_font_style_t *style, float *size, bool *bold)
{
    *size = plot_style_fixed_to_float(style->size) * PIXELS_PER_POINT;
    if (bold)
        *bold = style->weight >= 600;
    return style->family == PLOT_FONT_FAMILY_MONOSPACE ? mono : sans;
}

/* One character's width at size 1. */
static float char_width(ink_font *f, u32 c)
{
    float *table = f == mono && mono != sans ? mono_widths : sans_widths;
    if (c < KNOWN && table[c] > 0)
        return table[c];
    char s[5];
    size_t n = utf8_from_ucs4(c, s);
    s[n] = 0;
    float w = ink_text_width(f, 1.0f, s);
    if (w <= 0)
        w = 0.0001f;               /* known, and as good as nothing */
    if (c < KNOWN)
        table[c] = w;
    return w;
}

/* The bytes of `string` before the character whose middle passes x, and
 * their width: where a click at x lands. */
static nserror position(const plot_font_style_t *style, const char *string, size_t length, int x,
                        size_t *offset, int *actual_x)
{
    float size, at = 0;
    ink_font *f = beagle_font(style, &size, NULL);
    size_t i = 0;
    while (i < length) {
        size_t next = utf8_next(string, length, i);
        float w = char_width(f, utf8_to_ucs4(string + i, next - i)) * size;
        if (at + w / 2 > x)
            break;
        at += w;
        i = next;
    }
    *offset = i;
    *actual_x = (int)(at + 0.5f);
    return NSERROR_OK;
}

/* Where to break a line to fit x: at the last space that starts before
 * x, or failing that the first space after it, or nowhere (the whole
 * string). Gives the bytes before the space and their width. */
static nserror split(const plot_font_style_t *style, const char *string, size_t length, int x,
                     size_t *offset, int *actual_x)
{
    float size, at = 0, space_x = 0;
    ink_font *f = beagle_font(style, &size, NULL);
    size_t i = 0, space = 0;
    bool have_space = false;
    while (i < length) {
        size_t next = utf8_next(string, length, i);
        u32 c = utf8_to_ucs4(string + i, next - i);
        if (c == ' ') {
            if (at > x && have_space)
                break;                     /* the last one before x */
            space = i;
            space_x = at;
            have_space = true;
            if (at > x)
                break;                     /* none before x: the first after */
        }
        at += char_width(f, c) * size;
        i = next;
    }
    if (have_space && i < length) {
        *offset = space;
        *actual_x = (int)(space_x + 0.5f);
    } else {
        *offset = length;
        *actual_x = (int)(at + 0.5f);
    }
    return NSERROR_OK;
}

static nserror width(const plot_font_style_t *style, const char *string, size_t length, int *out)
{
    float size, at = 0;
    ink_font *f = beagle_font(style, &size, NULL);
    for (size_t i = 0; i < length;) {
        size_t next = utf8_next(string, length, i);
        at += char_width(f, utf8_to_ucs4(string + i, next - i)) * size;
        i = next;
    }
    *out = (int)(at + 0.5f);
    return NSERROR_OK;
}

struct gui_layout_table beagle_layout_table = {
    .width = width,
    .position = position,
    .split = split,
};
