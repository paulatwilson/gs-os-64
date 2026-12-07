/* GS/OS 64 screen: the kernel's side.
 *
 * The kernel draws nothing (drawing lives in programs, with Ink). It
 * only keeps the screen's memory and decides who may use it:
 *
 *   - At start-up it asks the hardware layer for a screen. If there is
 *     one, it sets aside the framebuffer: a block of memory where each
 *     dot on the screen is 4 bytes of colour, at the display's own size:
 *     about 8 MB at 1080p, 33 MB at 4K. It starts black.
 *   - One system program at a time may open the screen (GS_SCREEN_OPEN):
 *     System/bootscreen now, the window server later. The framebuffer is
 *     lent to it, mapped into its own memory, so it draws straight in.
 *   - After drawing, the program says which area changed
 *     (GS_SCREEN_SHOW), and the hardware layer sends that area to the
 *     screen.
 *   - Closing the screen, or ending, gives it back. What's on screen
 *     stays there until the next program draws.
 *   - The pointer belongs to whoever holds the keyboard and pointer
 *     (GS_CALL_INPUT: the window server), so it keeps moving the pointer
 *     while it lends the screen to a program that draws (the login
 *     screen). With nobody holding input, the screen's owner has it.
 *
 * With no screen at all (make run-text), GS_SCREEN_OPEN says
 * GS_ERR_NOT_FOUND, and GS/OS works in text as it always has. */

#include "screen.h"
#include "hal.h"
#include "gs_api.h"
#include "process.h"
#include "sched.h"
#include "pmm.h"
#include "lock.h"
#include "kernel.h"
#include "input.h"

/* The size the display asks for (QEMU's xres and yres; a monitor's own
 * best size on the Pi), within these bounds, else 1080p. Big screens get
 * 2 dots per point, so a Retina Mac or a 4K monitor shows the desktop at
 * its usual size, only sharper (Paul's choice, 5 Dec 2026). */
#define DEFAULT_WIDTH   1920
#define DEFAULT_HEIGHT  1080
#define MIN_WIDTH       640
#define MIN_HEIGHT      480
#define MAX_WIDTH       3840            /* 4K: 33 MB of screen memory */
#define MAX_HEIGHT      2160
#define BIG_WIDTH       2560            /* from here, 2 dots per point */
#define BIG_HEIGHT      1440

static u32 WIDTH, HEIGHT, SCALE;

static u32 *pixels;            /* the framebuffer, NULL if there's no screen */
static u64 pages;
static int owner;              /* task id of the program using it, 0 if none */
static u64 lent_at;            /* where the framebuffer sits in the owner's map */
static struct lock screen_lock;
static int watcher;            /* rung when the screen is next free (GS_SCREEN_BELL), 0 if none */
static u32 watcher_bell;

/* The screen has been given back: ring whoever is waiting for it, once. */
static void free_now(void)
{
    owner = 0;
    if (watcher) {
        task_ring(watcher, watcher_bell);
        watcher = 0;
    }
}

void screen_start(void)
{
    u32 w = 0, h = 0;
    if (!hal_screen_find(&w, &h)) {
        kprintf("  " C_GREY "--" C_RESET "  Screen: none (text only)\n");
        return;
    }
    if (w < MIN_WIDTH || h < MIN_HEIGHT || w > MAX_WIDTH || h > MAX_HEIGHT) {
        w = DEFAULT_WIDTH;
        h = DEFAULT_HEIGHT;
    }
    WIDTH = w & ~1u;                       /* even, so points are whole at 2 dots each */
    HEIGHT = h & ~1u;
    SCALE = (WIDTH >= BIG_WIDTH && HEIGHT >= BIG_HEIGHT) ? 2 : 1;

    pages = ((u64)WIDTH * HEIGHT * 4 + PAGE_SIZE - 1) / PAGE_SIZE;
    pixels = page_alloc(pages);            /* one run of pages, zeroed: black */
    if (!pixels) {
        kprintf("  " C_RED "!!" C_RESET "  Screen: no room for its memory\n");
        return;
    }
    if (hal_screen_start(WIDTH, HEIGHT, pixels) || hal_screen_show(0, 0, WIDTH, HEIGHT)) {
        kprintf("  " C_RED "!!" C_RESET "  Screen: the display refused %u by %u\n", WIDTH, HEIGHT);
        page_free(pixels, pages);
        pixels = NULL;
        return;
    }
    kprintf("  " C_GREEN "ok" C_RESET "  Screen: %u by %u, 32-bit colour (%lu MB), %u dot%s a point\n",
            WIDTH, HEIGHT, (pages * PAGE_SIZE + 512 * 1024) / (1024 * 1024), SCALE, SCALE == 1 ? "" : "s");
}

static i64 open(struct process *p, int me, u64 info_u)
{
    if (!pixels)
        return GS_ERR_NOT_FOUND;
    if (owner && owner != me)
        return GS_ERR_BUSY;
    if (!owner) {
        i64 at = memory_lend(p, (u64)pixels, pages);
        if (at < 0)
            return at;
        owner = me;
        lent_at = (u64)at;
        if (watcher == me)
            watcher = 0;              /* it has the screen: its watch is over */
    }
    struct gs_screen_info info = { lent_at, WIDTH, HEIGHT, WIDTH * 4, SCALE };
    if (copy_to_user(p, info_u, &info, sizeof(info))) {
        memory_free(p, lent_at);
        owner = 0;
        return GS_ERR_BAD_ADDRESS;
    }
    return GS_OK;
}

static i64 show(int me, struct process *p, u64 rect_u)
{
    if (!pixels)
        return GS_ERR_NOT_FOUND;
    if (owner != me)
        return GS_ERR_DENIED;           /* open it first */
    struct gs_rect r;
    if (copy_from_user(p, &r, rect_u, sizeof(r)))
        return GS_ERR_BAD_ADDRESS;
    return hal_screen_show(r.x, r.y, r.width, r.height) ? GS_ERR_IO : GS_OK;
}

/* May this task set or move the pointer? */
static bool points(int me)
{
    int holder = input_owner();
    return holder ? holder == me : owner == me;
}

/* Set the pointer's picture (copied: the program can reuse its own), or
 * hide it with NULL. */
static i64 pointer(int me, struct process *p, u64 pointer_u)
{
    if (!pixels)
        return GS_ERR_NOT_FOUND;
    if (!points(me))
        return GS_ERR_DENIED;
    if (!pointer_u) {
        hal_pointer_hide();
        return GS_OK;
    }
    struct gs_pointer ptr;
    if (copy_from_user(p, &ptr, pointer_u, sizeof(ptr)))
        return GS_ERR_BAD_ADDRESS;
    if (ptr.hot_x >= GS_POINTER_SIZE || ptr.hot_y >= GS_POINTER_SIZE)
        return GS_ERR_BAD_CALL;
    static u32 picture[GS_POINTER_SIZE * GS_POINTER_SIZE];   /* under screen_lock */
    if (copy_from_user(p, picture, (u64)ptr.pixels, sizeof(picture)))
        return GS_ERR_BAD_ADDRESS;
    return hal_pointer_image(picture, ptr.hot_x, ptr.hot_y) ? GS_ERR_IO : GS_OK;
}

i64 screen_call(struct process *p, u64 op, u64 arg)
{
    /* Anyone may ask the screen's size and scale (to lay out windows). */
    if (op == GS_SCREEN_SIZE && p) {
        if (!pixels)
            return GS_ERR_NOT_FOUND;
        struct gs_screen_info info = { 0, WIDTH, HEIGHT, WIDTH * 4, SCALE };
        return copy_to_user(p, arg, &info, sizeof(info)) ? GS_ERR_BAD_ADDRESS : GS_OK;
    }
    /* Otherwise only the system's own programs: a user's program never
     * touches the screen directly (it draws into its windows instead). */
    if (!p || !is_system(p))
        return GS_ERR_DENIED;
    int me = task_current()->id;

    lock_take(&screen_lock);
    i64 r;
    switch (op) {
    case GS_SCREEN_OPEN:
        r = open(p, me, arg);
        break;
    case GS_SCREEN_SHOW:
        r = show(me, p, arg);
        break;
    case GS_SCREEN_CLOSE:
        if (owner == me) {
            if (!input_owner())
                hal_pointer_hide();       /* it was the screen owner's pointer */
            memory_free(p, lent_at);
            free_now();
        }
        r = GS_OK;
        break;
    case GS_SCREEN_BELL:
        if (arg > 31) {
            r = GS_ERR_BAD_CALL;
            break;
        }
        watcher = me;                 /* rung when it's next given back */
        watcher_bell = GS_BELL(arg);
        r = GS_OK;
        break;
    case GS_SCREEN_POINTER:
        r = pointer(me, p, arg);
        break;
    case GS_SCREEN_POINTER_AT:
        if (!pixels)
            r = GS_ERR_NOT_FOUND;
        else if (!points(me))
            r = GS_ERR_DENIED;
        else {
            u32 x = (u32)arg, y = (u32)(arg >> 32);
            if (x >= WIDTH)
                x = WIDTH - 1;
            if (y >= HEIGHT)
                y = HEIGHT - 1;
            r = hal_pointer_move(x, y) ? GS_ERR_IO : GS_OK;
        }
        break;
    default:
        r = GS_ERR_BAD_CALL;
    }
    lock_give(&screen_lock);
    return r;
}

/* Who has the screen open (0: nobody, or no screen), and its size: for
 * GS_GPU_SHOW, which only the owner may use. */
int screen_owner(u32 *width, u32 *height)
{
    *width = WIDTH;
    *height = HEIGHT;
    return pixels ? owner : 0;
}

/* The program has ended; its map (and the lent framebuffer in it) has
 * already been taken back by memory_take_back_lent. */
void screen_release_for(int task_id)
{
    lock_take(&screen_lock);
    if (owner == task_id) {
        if (!input_owner())
            hal_pointer_hide();
        free_now();
    }
    if (input_owner() == task_id)
        hal_pointer_hide();               /* its pointer goes with it */
    if (watcher == task_id)
        watcher = 0;
    lock_give(&screen_lock);
}
