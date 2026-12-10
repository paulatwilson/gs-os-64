/* GS/OS 64 screen: the kernel's side.
 *
 * The kernel draws nothing (drawing lives in programs, with Ink). It
 * only keeps the screen's memory and decides who may use it:
 *
 *   - At start-up it asks the hardware layer for a screen (screen_find,
 *     early). Once the disk is mounted (screen_start) it sets aside the
 *     framebuffer: a block of memory where each dot on the screen is 4
 *     bytes of colour, about 8 MB at 1080p, 33 MB at 4K. It starts black.
 *   - Its size is the computer's "screen size" setting (1080p, 2K or 4K,
 *     in System/Settings/System Settings.ini; Paul, 8 Dec 2026), or the
 *     display's own suggestion with none. QEMU's window follows it.
 *   - Dots per point: what the machine was started with (on a Mac,
 *     the Makefile says 2, as its screen is Retina), so every size is
 *     drawn sharp at the same physical size; with nothing said, 2 from
 *     2560 by 1440 up, as before.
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
#include "files.h"
#include "swap.h"
#include "gsfs.h"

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
static bool found;                     /* screen_find found a display */
static u32 found_w, found_h;           /* the size it suggested */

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
    swap_clear_minimised();
    owner = 0;
    if (watcher) {
        task_ring(watcher, watcher_bell);
        watcher = 0;
    }
}

/* The display, early (the GPU needs it found); started in screen_start. */
void screen_find(void)
{
    found = hal_screen_find(&found_w, &found_h);
    if (!found)
        kprintf("  " C_GREY "--" C_RESET "  Screen: none (text only)\n");
}

/* "screen size = 2K" in the computer's settings, as dots; false if there's
 * no such line (or no disk). Read straight from the file, as the kernel
 * reads System/File Types. */
#define SETTINGS_PATH "System/Settings/System Settings.ini"
#define SETTINGS_MAX  4096

static bool lower_is(const char *s, usize n, const char *word)
{
    if (strlen(word) != n)
        return false;
    for (usize i = 0; i < n; i++) {
        char c = s[i] >= 'A' && s[i] <= 'Z' ? (char)(s[i] + 32) : s[i];
        if (c != word[i])
            return false;
    }
    return true;
}

static bool chosen_size(u32 *w, u32 *h)
{
    static const struct { const char *name; u32 w, h; } sizes[] = {
        { "1080p", 1920, 1080 }, { "2k", 2560, 1440 }, { "4k", 3840, 2160 },
    };
    static char text[SETTINGS_MAX];
    if (!files_mounted())
        return false;
    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    i64 got = 0;
    if (gsfs_lookup(fs, SETTINGS_PATH, &n) == GSFS_OK && !(n.e.flags & GSFS_F_FOLDER))
        got = gsfs_read(fs, &n, GSFS_DATA, 0, text, SETTINGS_MAX);
    files_unlock();
    for (i64 i = 0; i < got;) {
        i64 end = i;
        while (end < got && text[end] != '\n')
            end++;
        i64 eq = i;
        while (eq < end && text[eq] != '=')
            eq++;
        i64 k0 = i, k1 = eq, v0 = eq + 1, v1 = end;
        while (k0 < k1 && (text[k0] == ' ' || text[k0] == '\t')) k0++;
        while (k1 > k0 && (text[k1 - 1] == ' ' || text[k1 - 1] == '\t')) k1--;
        while (v0 < v1 && (text[v0] == ' ' || text[v0] == '\t')) v0++;
        while (v1 > v0 && (text[v1 - 1] == ' ' || text[v1 - 1] == '\t' || text[v1 - 1] == '\r')) v1--;
        if (eq < end && lower_is(text + k0, (usize)(k1 - k0), "screen size"))
            for (usize s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++)
                if (lower_is(text + v0, (usize)(v1 - v0), sizes[s].name)) {
                    *w = sizes[s].w;
                    *h = sizes[s].h;
                    return true;
                }
        i = end + 1;
    }
    return false;
}

/* Dots per point the machine was started with (hal_config_text), 0 if
 * none or not 1 or 2. */
static u32 started_dots(void)
{
    char word[8];
    if (!hal_config_text("dots-per-point", word, sizeof(word)))
        return 0;
    return word[0] >= '1' && word[0] <= '2' && !word[1] ? (u32)(word[0] - '0') : 0;
}

void screen_start(void)
{
    if (!found)
        return;
    u32 w = found_w, h = found_h;
    bool chosen = chosen_size(&w, &h);
    if (w < MIN_WIDTH || h < MIN_HEIGHT || w > MAX_WIDTH || h > MAX_HEIGHT) {
        w = DEFAULT_WIDTH;
        h = DEFAULT_HEIGHT;
    }
    WIDTH = w & ~1u;                       /* even, so points are whole at 2 dots each */
    HEIGHT = h & ~1u;
    u32 dots = started_dots();
    SCALE = dots ? dots : (WIDTH >= BIG_WIDTH && HEIGHT >= BIG_HEIGHT) ? 2 : 1;

    pages = ((u64)WIDTH * HEIGHT * 4 + PAGE_SIZE - 1) / PAGE_SIZE;
    pixels = page_alloc(pages);            /* one run of pages, zeroed: black */
    if (!pixels) {
        kprintf("  " C_RED "!!" C_RESET "  Screen: no room for its memory\n");
        return;
    }
    if (hal_screen_start(WIDTH, HEIGHT, pixels)) {
        kprintf("  " C_RED "!!" C_RESET "  Screen: the display refused %u by %u\n", WIDTH, HEIGHT);
        if (hal_gpu_dma_safe())
            page_free(pixels, pages);
        pixels = NULL;
        return;
    }
    kprintf("  " C_GREEN "ok" C_RESET "  Screen: %u by %u%s, 32-bit colour (%lu MB), %u dot%s a point\n",
            WIDTH, HEIGHT, chosen ? " (the screen size setting)" : "",
            (pages * PAGE_SIZE + 512 * 1024) / (1024 * 1024), SCALE, SCALE == 1 ? "" : "s");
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
    if (!pointer_u)
        return hal_pointer_hide() ? GS_ERR_IO : GS_OK;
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
        r = GS_OK;
        if (owner == me) {
            if (!input_owner() && hal_pointer_hide())
                r = GS_ERR_IO;           /* it was the screen owner's pointer */
            memory_free(p, lent_at);
            free_now();
        }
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
    case GS_SCREEN_TUCKED:
    case GS_SCREEN_UNTUCKED: {
        r = GS_ERR_DENIED;
        if (owner == me && arg && arg <= 0x7fffffff && arg != (u64)me) {
            u64 irq = irq_save();
            struct task *t = task_find((int)arg);
            r = GS_ERR_NO_TASK;
            if (t && t->proc && t->space == t->proc->space) {
                swap_minimised(t->space, op == GS_SCREEN_TUCKED);
                r = GS_OK;
            }
            irq_restore(irq);
        }
        break;
    }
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
