/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf.
 *
 * Beagle's frontend for NetSurf: what its parts share. NetSurf lays out
 * and draws the page; these parts give it GS/OS's ways to draw (Ink),
 * measure words (Ink's fonts), keep pictures, run timers and show it all
 * in a Toolbox window. One CSS pixel is one Ink point. */
#ifndef BEAGLE_H
#define BEAGLE_H

#include "ink.h"           /* first: GS/OS's types, before the C library's */
#include <stdbool.h>
#include <stddef.h>
#include "utils/errors.h"

struct gui_misc_table;
struct gui_window_table;
struct gui_fetch_table;
struct gui_bitmap_table;
struct gui_layout_table;
struct plotter_table;
struct plot_font_style;

extern struct gui_misc_table   beagle_misc_table;
extern struct gui_window_table beagle_window_table;
extern struct gui_fetch_table  beagle_fetch_table;
extern struct gui_bitmap_table beagle_bitmap_table;
extern struct gui_layout_table beagle_layout_table;
extern const struct plotter_table beagle_plotters;

/* The package's Resources folder (Apps/Beagle/Resources), found at start. */
extern char beagle_resources[512];

/* A picture NetSurf has decoded (bitmap.c): its dots are Ink's colours,
 * 0xAARRGGBB, not premultiplied. */
struct bitmap {
    int  width, height;
    bool opaque;
    u32 *dots;
};

/* Fonts (font.c). */
bool  beagle_open_fonts(void);
ink_font *beagle_ui_font(void);       /* the toolbar's font */
ink_font *beagle_font(const struct plot_font_style *style, float *size, bool *bold);

/* Drawing (plot.c): set the canvas the plotters draw on, and its origin
 * (where page point 0, 0 lands, in canvas points) for one redraw. */
void beagle_plot_begin(ink_canvas *c);
void beagle_plot_end(void);

/* Timers (schedule.c): run the ones that are due, and say how many ms
 * until the next (-1: none). */
int  beagle_run_schedule(void);
nserror beagle_schedule(int ms, void (*callback)(void *p), void *p);

/* The window (window.c). */
bool beagle_window_event(void *event);   /* a tb_event *: true if it was Beagle's */
void beagle_open_url(const char *url);
bool beagle_quitting(void);

#endif
