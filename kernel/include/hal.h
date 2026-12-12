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

/* The device tree (fdt.h): the one the loader or firmware gave, or the
 * board's own place for it. False if there's none. */
bool hal_find_device_tree(u64 given);

/* Optional host byte transport, found in the device tree */
bool hal_exchange_init(void);
int hal_exchange_getc(void);
bool hal_exchange_putc(u8 byte);

/* A word the machine was started with, by name, or false if there's
 * none. QEMU: -fw_cfg name=opt/gsos/NAME,string=VALUE (the Makefile's
 * dots-per-point, say). */
bool hal_config_text(const char *name, char *out, u32 size);

/* Clock: seconds since 1 Jan 1970 */
u64  hal_rtc_seconds(void);

/* Interrupt controller */
void hal_irq_init(void);
const char *hal_irq_name(void);     /* which controller it found, for the start-up list */
void hal_irq_enable(u32 irq);
void hal_irq_disable_device(u32 irq);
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

/* ---- Hardware pointer (part of the screen) ----
 * The mouse pointer, drawn by the display itself on top of everything,
 * so moving it never touches the framebuffer. Its picture is 64 by 64
 * dots, 0xAARRGGBB with real see-through (AA), straight (not
 * premultiplied). The hot spot is the dot that points. */
#define HAL_POINTER_SIZE 64
int  hal_pointer_image(const u32 *pixels, u32 hot_x, u32 hot_y);   /* 0, or -1 */
int  hal_pointer_move(u32 x, u32 y);                                /* where the hot spot is */
int  hal_pointer_hide(void);

/* ---- GPU: the graphics card's 3D engine (docs/gpu-spec.md) ----
 * The kernel's side only: contexts, pictures and passing command lists
 * on. The lists are written by Foundry in userland, in the card's own
 * language; nothing here reads them. Each board has its own driver
 * (qemu-virt: virtio-gpu with virgl; the Pi: V3D, later). */
#define HAL_GPU_NONE   0
#define HAL_GPU_VIRGL  1
#define HAL_GPU_V3D    2

#define HAL_GPU_BGRX   1            /* the same numbers as GS_GPU_BGRX... */
#define HAL_GPU_BGRA   2
#define HAL_GPU_DEPTH  3            /* 3D: depths (GS_GPU_DEPTH) */
#define HAL_GPU_DATA   4            /* 3D: plain data, width in 4-byte words, height 1 */
#define HAL_GPU_DRAW_FROM 1         /* ...and GS_GPU_DRAW_FROM, GS_GPU_DRAW_INTO */
#define HAL_GPU_DRAW_INTO 2

struct hal_gpu_picture {
    u32 width, height, row_bytes, format, use;
    u64 first;                      /* bytes into the first page where the dots start */
    const u64 *pages;               /* the memory, one physical page address each */
    u64 page_count;
    void *work;                     /* room the driver may use while making it: */
    u64 work_bytes;                 /* 16 bytes a page (HAL_GPU_WORK) */
};
#define HAL_GPU_WORK(page_count) ((page_count) * 16)

/* Which kind of GPU there is (HAL_GPU_NONE if none: then nothing below
 * is called). Call after hal_screen_find. */
u32  hal_gpu_kind(void);
bool hal_gpu_failed(void);
bool hal_gpu_dma_safe(void); /* after a request returns: healthy, or reset confirmed */
/* Contexts: ctx is 1 and up, chosen by the kernel. */
int  hal_gpu_context(u32 ctx, bool make);
/* Make picture `id` (chosen by the kernel, never reused soon) for
 * context ctx, or drop it. */
int  hal_gpu_picture(u32 ctx, u32 id, const struct hal_gpu_picture *p);
int  hal_gpu_picture_drop(u32 ctx, u32 id);
/* Lending: let context ctx use picture `id`, made for another context
 * (attach), or stop it (detach). Dropping happens in the last context. */
int  hal_gpu_picture_lend(u32 ctx, u32 id, bool attach);
/* Copy an area between memory and the GPU's copy of a picture (for
 * HAL_GPU_DATA, x and w are in words). Never called for HAL_GPU_DEPTH. */
int  hal_gpu_upload(u32 ctx, u32 id, u32 x, u32 y, u32 w, u32 h);
int  hal_gpu_download(u32 ctx, u32 id, u32 x, u32 y, u32 w, u32 h);  /* waits */
/* Pass a command list on (the kernel's copy). finish: wait for the GPU. */
int  hal_gpu_submit(u32 ctx, const void *list, u32 bytes, bool finish);
/* Put picture `id` (the screen's size) on the screen, and show this area
 * of it. The next hal_screen_show puts the screen's own memory back, and
 * so does dropping the picture. */
int  hal_gpu_show(u32 ctx, u32 id, u32 x, u32 y, u32 w, u32 h);

/* ---- Input: keyboards, mice and tablets ----
 * Each board turns its own devices' events into these, so nothing above
 * changes on the Pi. Keys are USB key numbers (HID usage codes, page 7):
 * 0x04 is A, 0xE1 is left Shift. The driver passes on only real presses
 * and releases: repeats a device makes itself are dropped (the window
 * server makes its own). Pointers come in two kinds: a mouse says how
 * far it moved (HAL_INPUT_MOVE, in its own steps), a tablet where it is
 * (HAL_INPUT_AT, 0 to 65535 across and down the whole screen). A
 * pointer's move comes before any button change in the same report. */
#define HAL_INPUT_KEY_DOWN    1     /* code: USB key number */
#define HAL_INPUT_KEY_UP      2
#define HAL_INPUT_BUTTON_DOWN 3     /* code: 1 left, 2 right, 3 middle, 4 and up others */
#define HAL_INPUT_BUTTON_UP   4
#define HAL_INPUT_MOVE        5     /* x, y: moved by */
#define HAL_INPUT_AT          6     /* x, y: 0 to 65535 */
#define HAL_INPUT_WHEEL       7     /* x: across, y: down, in clicks */

#define HAL_INPUT_HAS_KEYBOARD 1
#define HAL_INPUT_HAS_MOUSE    2
#define HAL_INPUT_HAS_TABLET   4

struct hal_input_event {
    u16 kind;
    u16 code;
    i32 x, y;
};

/* Find the devices and start them, interrupts included (call after
 * hal_irq_init). Returns HAL_INPUT_HAS_... bits, 0 if there are none. */
u32  hal_input_start(void);
/* Is this interrupt one of the input devices'? */
bool hal_input_owns_irq(u32 irq);
/* Collect waiting events into `out` (room for `max`, at least
 * HAL_INPUT_ROOM). Returns how many; 0 when there are none. Call with
 * interrupts off. */
#define HAL_INPUT_ROOM 32
int  hal_input_read(struct hal_input_event *out, int max);

/* ---- Network card ----
 * Raw Ethernet frames in and out, nothing more: TCP/IP is netserver's
 * job, in userland. A frame runs from the destination address to the
 * end of the data (no checksum), up to HAL_NET_FRAME_MAX bytes. On QEMU
 * this is virtio-net; the Pi 400's own Ethernet gets its own driver. */
#define HAL_NET_FRAME_MAX 1514

/* Find the card and start it, interrupts included (call after
 * hal_irq_init). false if there's none. */
bool hal_net_start(void);
void hal_net_mac(u8 out[6]);           /* the card's Ethernet address */
bool hal_net_owns_irq(u32 irq);
void hal_net_ack(void);                /* clear its interrupt (before reading, so nothing is missed) */
/* Send one frame: 0, or -1 if the card's queue is full. Interrupts off. */
int  hal_net_send(const void *frame, u32 bytes);
/* The next frame that came, into `out`: its size, or 0 if none. Interrupts off. */
int  hal_net_receive(void *out, u32 room);

bool hal_entropy_seed(u8 seed[32]);

#endif
