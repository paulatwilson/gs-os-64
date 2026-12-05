/* GS/OS 64 hardware layer.
 * Everything that differs between machines sits behind these calls.
 * Each board (qemu-virt now, pi400 later) has its own folder that
 * provides them. Nothing else in the kernel touches hardware directly. */
#ifndef HAL_H
#define HAL_H

#include "types.h"

/* Board description */
const char *hal_board_name(void);
u64  hal_ram_base(void);
u64  hal_ram_size(void);

/* Console (serial for now) */
void hal_console_init(void);
void hal_console_putc(char c);
int  hal_console_getc(void);          /* -1 if no key waiting */

/* Clock: seconds since 1 Jan 1970 */
u64  hal_rtc_seconds(void);

/* Interrupt controller */
void hal_irq_init(void);
void hal_irq_enable(u32 irq);
u32  hal_irq_ack(void);
void hal_irq_eoi(u32 irq);
u32  hal_timer_irq(void);

/* Screen: the display side of a graphics card (Phase 4).
 *
 * A graphics card has two parts: a 3D engine (triangles, shading) and a
 * display pipeline, which puts finished pictures on the screen. We use
 * only the display pipeline. These calls are built around what display
 * pipelines do, so each board can use its own hardware (virtio-gpu on
 * QEMU, the Pi's display pipeline later) with nothing above changing:
 *
 *   layers   pictures stacked on top of each other. Layer 0 is the
 *            whole screen; it's the only one so far.
 *   pointer  the mouse pointer, drawn by the display itself (later).
 *   show     after drawing, say which area changed, and only that
 *            area is sent to the screen.
 *
 * Pictures are 32-bit dots: each is a u32 0xAARRGGBB (blue is the first
 * byte in memory). On screen the AA byte is ignored. Rows follow each
 * other with no gap: width * 4 bytes a row. */

/* Is there a screen? Fills in the size the display would like (on QEMU,
 * the window's size), or 0 by 0 if it has no preference. */
bool hal_screen_find(u32 *width, u32 *height);

/* Show `pixels` (width by height dots, kept by the caller for as long
 * as the screen is on) as layer 0, and set the screen to that size.
 * Returns 0, or -1 if the display refused. Nothing changes on screen
 * until hal_screen_show. */
int  hal_screen_start(u32 width, u32 height, void *pixels);

/* Send this area of layer 0 to the screen. Returns 0, or -1. */
int  hal_screen_show(u32 x, u32 y, u32 width, u32 height);

/* ---- Sound ----
 * A sound card plays 16-bit samples (signed, little-endian: the WAV
 * standard), mono or stereo, at a rate it supports. The kernel hands it
 * pieces of sound, each the same size (one "period"), and keeps it fed:
 * the card hands each piece back once it has played it, so counting the
 * pieces back tells how far the sound has got. On QEMU this is
 * virtio-sound; the Pi gets its own. */
bool hal_sound_find(void);                          /* is there a card? */
bool hal_sound_can(u32 rate, u32 channels);        /* can it play this? */
int  hal_sound_start(u32 rate, u32 channels, u32 piece);   /* 0, or -1 */
int  hal_sound_queue(const void *samples, u32 bytes);      /* 0, or -1 if full */
u32  hal_sound_done(void);                          /* pieces played since last asked */
u32  hal_sound_waiting(void);                       /* pieces the card still holds */
void hal_sound_stop(void);                          /* stop now; it hands back the rest */

#endif
