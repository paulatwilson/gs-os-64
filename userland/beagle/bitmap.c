/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf.
 *
 * Pictures on pages: NetSurf decodes GIFs, BMPs and the rest into these,
 * in the same dot layout as Ink (main tells NetSurf so with
 * bitmap_set_format), so drawing one is a plain copy or blend (plot.c). */
#include "beagle.h"
#include <stdlib.h>

#include "netsurf/bitmap.h"

static void *create(int width, int height, enum gui_bitmap_flags flags)
{
    if (width <= 0 || height <= 0 || width > 16384 || height > 16384)
        return NULL;
    struct bitmap *b = malloc(sizeof *b);
    if (!b)
        return NULL;
    b->width = width;
    b->height = height;
    b->opaque = (flags & BITMAP_OPAQUE) != 0;
    b->dots = (flags & BITMAP_CLEAR) ? calloc((size_t)width * height, 4) : malloc((size_t)width * height * 4);
    if (!b->dots) {
        free(b);
        return NULL;
    }
    return b;
}

static void destroy(void *p)
{
    struct bitmap *b = p;
    if (b) {
        free(b->dots);
        free(b);
    }
}

static void set_opaque(void *p, bool opaque)    { ((struct bitmap *)p)->opaque = opaque; }
static bool get_opaque(void *p)                 { return ((struct bitmap *)p)->opaque; }
static unsigned char *get_buffer(void *p)       { return (unsigned char *)((struct bitmap *)p)->dots; }
static size_t get_rowstride(void *p)            { return (size_t)((struct bitmap *)p)->width * 4; }
static int  get_width(void *p)                  { return ((struct bitmap *)p)->width; }
static int  get_height(void *p)                 { return ((struct bitmap *)p)->height; }
static void modified(void *p)                   { (void)p; }

/* Thumbnails of pages (for history views): not yet. */
static nserror render(struct bitmap *b, struct hlcache_handle *content)
{
    (void)b;
    (void)content;
    return NSERROR_NOT_IMPLEMENTED;
}

struct gui_bitmap_table beagle_bitmap_table = {
    .create = create,
    .destroy = destroy,
    .set_opaque = set_opaque,
    .get_opaque = get_opaque,
    .get_buffer = get_buffer,
    .get_rowstride = get_rowstride,
    .get_width = get_width,
    .get_height = get_height,
    .modified = modified,
    .render = render,
};
