/* The login screen's own pieces, shared by its two parts: loginwindow.c
 * (the people and the password) and loginwindow/setup.c (the setup
 * assistant on a brand new disk). Private to System/loginwindow. */
#ifndef LOGINWINDOW_LOOK_H
#define LOGINWINDOW_LOOK_H

#include "gs.h"
#include "ink.h"
#include "windowserver.h"

/* Colours (designs.html) */
#define BACKGROUND   INK_HEX(0x1c1c24)
#define BAR          INK_HEX(0x2a2a34)
#define PANEL        INK_HEX(0x2c2c38)
#define EDGE         INK_HEX(0x4a4a5c)
#define TEXT         INK_HEX(0xe6e6ee)
#define DIM_TEXT     INK_HEX(0xc8c8d4)
#define GREY_TEXT    INK_HEX(0x8a8a96)
#define WHITE        INK_HEX(0xffffff)
#define HIGHLIGHT    INK_HEX(0x009ddc)
#define WARNING      INK_HEX(0xff7a6b)

/* Ada.64 is sharp at 13 points and its multiples (one dot grid). */
#define SMALL        13.0f
#define LARGE        26.0f
#define LETTER       39.0f

#define BAR_H        24.0f                   /* the menu bar */
#define CURSOR       "\xEF\xA0\x94"          /* Ada.64's U+F814, the IIe checkerboard */
#define BLINK_MS     250
#define FRAME_MS     16

extern ink_canvas canvas;
extern ink_font *font;
extern float cx, cy, screen_w, screen_h;     /* in points */

float whole(float v);
float ease(float t);                         /* slow, fast, slow: 0 to 1 */
ink_colour faded(ink_colour c, float amount);   /* amount 0 to 1 solid */
float middle(float y, float size);           /* the baseline that centres text on y */
float text_centred(const char *text, float size, float x, float y, ink_colour colour);
void  system_path(char *path, usize size, const char *in_system);

/* What needs drawing again (loginwindow.c's main loop). */
#define DRAW_ALL   1
#define DRAW_FIELD 2
#define DRAW_BAR   4
extern int dirty;

/* loginwindow.c: read the people again and show them (setup hands over). */
void show_people(void);
/* loginwindow.c: tell login something (LOGIN_ON_SCREEN and so on). */
void tell_login(u32 kind);

/* ---- The setup assistant (setup.c) ----
 * loginwindow.c runs it while nobody has an account. It draws everything
 * below the menu bar; the bar and its badge menu stay loginwindow.c's. */
void setup_begin(void);
bool setup_running(void);                    /* false once it has handed over to the login */
void setup_draw(u64 now);
void setup_tick(u64 now);                    /* moves its animations on (sets dirty) */
bool setup_moving(void);                     /* animating: wake every frame */
u64  setup_next_blink(void);                 /* when its cursor blinks next, 0 for none */
void setup_key(const struct ws_event *e);
void setup_click(float x, float y);
void setup_login_letter(const struct gs_message *m, u32 kind);

#endif
