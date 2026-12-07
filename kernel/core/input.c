/* GS/OS 64 keyboard and pointer: the kernel's side.
 *
 * Like the screen and sound, the kernel keeps only the mechanism:
 *
 *   - At start-up it asks the hardware layer for keyboards, mice and
 *     tablets, and starts their interrupts.
 *   - Each interrupt, it collects their events (already USB key numbers,
 *     moves and positions, from the hardware layer) into one queue.
 *   - One system program at a time opens the input (GS_INPUT_OPEN): the
 *     window server. It collects the events, sleeping until one comes.
 *     Everyone else gets their keys and clicks from it.
 *   - The queue holds GS_INPUT_QUEUE events. Once it's three-quarters
 *     full, a pointer move is merged into the one before it, if that was
 *     a move too, so the space left goes to keys and clicks. A move is
 *     never merged across a click, so a click always lands where the
 *     pointer was. If it fills right up, events are counted as lost.
 *
 * Letters, repeats, where the pointer is and what it's over are the
 * window server's business, not the kernel's.
 *
 * Safe mode (desktop-spec, "Safe mode", question 118): until the input
 * is opened, or init asks, the kernel watches the keys that come in
 * (and are dropped, as nobody is listening). The system key, or Ctrl
 * and Option together, down at the same time as Esc means safe mode.
 * The first asking (GS_INPUT_SAFE_MODE) decides; opening the input
 * decides too, so a key pressed later never counts. */

#include "input.h"
#include "hal.h"
#include "gs_api.h"
#include "process.h"
#include "sched.h"
#include "timer.h"
#include "arch.h"
#include "kernel.h"

#define SOFT_LIMIT (GS_INPUT_QUEUE * 3 / 4)

static u32 devices;                    /* GS_INPUT_HAS_..., 0 if none */
static int owner;                      /* task id of the program using it, 0 if none */
static bool owner_waiting;             /* it's asleep in a collect */
static u32 lost;
static u32 bell;                       /* the owner's bell for new events (GS_INPUT_BELL), 0 if none */

/* The queue. Changed by the interrupt handler and by collect, each with
 * interrupts off. */
static struct gs_input_event queue[GS_INPUT_QUEUE];
static u32 first, count;

/* Safe mode: which of its keys are down, whether they were ever down
 * together, and whether it's been decided. Changed with interrupts off. */
#define USB_ESCAPE      0x29
#define USB_LEFT_CTRL   0xe0
#define USB_LEFT_ALT    0xe2
#define USB_LEFT_SYSTEM 0xe3
#define USB_RIGHT_CTRL  0xe4
#define USB_RIGHT_ALT   0xe6
#define USB_RIGHT_SYSTEM 0xe7

enum { HELD_ESC = 1, HELD_CTRL_L = 2, HELD_CTRL_R = 4, HELD_ALT_L = 8, HELD_ALT_R = 16,
       HELD_SYSTEM_L = 32, HELD_SYSTEM_R = 64 };
static u32 held;
static bool safe_seen, safe_decided;

static u32 held_bit(u32 code)
{
    switch (code) {
    case USB_ESCAPE:       return HELD_ESC;
    case USB_LEFT_CTRL:    return HELD_CTRL_L;
    case USB_RIGHT_CTRL:   return HELD_CTRL_R;
    case USB_LEFT_ALT:     return HELD_ALT_L;
    case USB_RIGHT_ALT:    return HELD_ALT_R;
    case USB_LEFT_SYSTEM:  return HELD_SYSTEM_L;
    case USB_RIGHT_SYSTEM: return HELD_SYSTEM_R;
    default:               return 0;
    }
}

/* One event, while safe mode is still undecided. Interrupts are off. */
static void watch_for_safe_mode(const struct hal_input_event *h)
{
    if (h->kind != HAL_INPUT_KEY_DOWN && h->kind != HAL_INPUT_KEY_UP)
        return;
    u32 bit = held_bit(h->code);
    if (!bit)
        return;
    if (h->kind == HAL_INPUT_KEY_DOWN)
        held |= bit;
    else
        held &= ~bit;
    bool system = (held & (HELD_SYSTEM_L | HELD_SYSTEM_R)) ||
                  ((held & (HELD_CTRL_L | HELD_CTRL_R)) && (held & (HELD_ALT_L | HELD_ALT_R)));
    if (system && (held & HELD_ESC))
        safe_seen = true;
}

void input_start(void)
{
    devices = hal_input_start();
    if (!devices) {
        kprintf("  " C_GREY "--" C_RESET "  Keyboard and pointer: none\n");
        return;
    }
    kprintf("  " C_GREEN "ok" C_RESET "  Keyboard and pointer:%s%s%s\n",
            devices & GS_INPUT_HAS_KEYBOARD ? " keyboard" : "",
            devices & GS_INPUT_HAS_MOUSE ? " mouse" : "",
            devices & GS_INPUT_HAS_TABLET ? " tablet" : "");
}

static struct gs_input_event *last_event(void)
{
    return count ? &queue[(first + count - 1) % GS_INPUT_QUEUE] : NULL;
}

/* Add one event. Interrupts are off. */
static void push(const struct hal_input_event *h, u32 ms)
{
    bool pointer = h->kind == HAL_INPUT_MOVE || h->kind == HAL_INPUT_AT;
    if (pointer && count >= SOFT_LIMIT) {
        struct gs_input_event *e = last_event();
        if (e && e->kind == h->kind) {
            if (h->kind == HAL_INPUT_MOVE) {   /* moved by: add them up */
                e->x += h->x;
                e->y += h->y;
            } else {                           /* is at: only the newest matters */
                e->x = h->x;
                e->y = h->y;
            }
            e->ms = ms;
            return;
        }
    }
    if (count == GS_INPUT_QUEUE) {
        lost++;
        return;
    }
    /* The hardware layer's kinds are GS/OS's kinds. */
    queue[(first + count) % GS_INPUT_QUEUE] =
        (struct gs_input_event){ h->kind, h->code, h->x, h->y, (u32)ms };
    count++;
}

bool input_interrupt(u32 irq)
{
    if (!devices || !hal_input_owns_irq(irq))
        return false;
    struct hal_input_event got[2 * HAL_INPUT_ROOM];
    u32 ms = (u32)timer_ms();
    int n;
    bool any = false;
    /* Until the hardware layer has nothing more (it stops early when
     * `got` is nearly full). */
    while ((n = hal_input_read(got, (int)(sizeof(got) / sizeof(got[0])))) > 0) {
        if (!safe_decided)
            for (int i = 0; i < n; i++)
                watch_for_safe_mode(&got[i]);
        if (owner)                     /* nobody listening: drop them */
            for (int i = 0; i < n; i++)
                push(&got[i], ms);
        any = true;
    }
    if (any && owner && owner_waiting) {
        owner_waiting = false;
        task_wake(owner);
    }
    if (any && owner && bell)
        task_ring(owner, bell);
    return true;
}

static bool has_events(void *arg)
{
    (void)arg;
    if (count > 0)
        return true;
    owner_waiting = true;
    return false;
}

static i64 collect(struct process *p, int me, u64 events_u, u64 max, u64 wait_ms)
{
    if (owner != me)
        return GS_ERR_DENIED;          /* open it first */
    if (max > GS_INPUT_QUEUE)
        max = GS_INPUT_QUEUE;
    u64 start = timer_ms();
    u64 deadline = wait_ms > ~0ULL - start ? ~0ULL : start + wait_ms;   /* GS_FOREVER: no end */
    struct gs_input_event out[32];

    for (;;) {
        u64 flags = irq_save();
        owner_waiting = false;
        if (count > 0) {
            u64 n = 0;
            while (n < max && n < 32 && count > 0) {
                out[n++] = queue[first];
                first = (first + 1) % GS_INPUT_QUEUE;
                count--;
            }
            irq_restore(flags);
            if (copy_to_user(p, events_u, out, n * sizeof(out[0])))
                return GS_ERR_BAD_ADDRESS;
            return (i64)n;
        }
        irq_restore(flags);

        u64 now = timer_ms();
        if (now >= deadline || task_stopping())
            return 0;
        u64 nap = deadline - now;
        if (nap > 60000)
            nap = 60000;               /* long waits go a minute at a time */
        task_sleep_unless(nap, has_events, NULL);
    }
}

i64 input_call(struct process *p, u64 op, u64 a1, u64 a2, u64 a3)
{
    /* Only the system's own programs: everyone else gets keys and clicks
     * from the window server. */
    if (!p || !is_system(p))
        return GS_ERR_DENIED;
    int me = task_current()->id;

    switch (op) {
    case GS_INPUT_OPEN: {
        if (!devices)
            return GS_ERR_NOT_FOUND;
        u64 flags = irq_save();
        if (owner && owner != me) {
            irq_restore(flags);
            return GS_ERR_BUSY;
        }
        if (!owner) {                  /* start afresh: nothing from before */
            owner = me;
            safe_decided = true;       /* too late for safe mode now */
            first = count = 0;
        }
        struct gs_input_info info = { devices, lost };
        irq_restore(flags);
        if (copy_to_user(p, a1, &info, sizeof(info)))
            return GS_ERR_BAD_ADDRESS;
        return GS_OK;
    }
    case GS_INPUT_COLLECT:
        return collect(p, me, a1, a2, a3);
    case GS_INPUT_CLOSE:
        input_release_for(me);
        return GS_OK;
    case GS_INPUT_BELL:
        if (owner != me)
            return GS_ERR_DENIED;
        if ((i64)a1 < -1 || (i64)a1 > 31)
            return GS_ERR_BAD_CALL;
        bell = (i64)a1 < 0 ? 0 : GS_BELL(a1);
        return GS_OK;
    case GS_INPUT_SAFE_MODE: {
        u64 flags = irq_save();
        bool first_asking = !safe_decided;
        safe_decided = true;
        bool safe = safe_seen;
        irq_restore(flags);
        if (first_asking && safe)
            kprintf("  " C_YELLOW "!!" C_RESET "  Safe mode: the system key and Esc were held\n");
        return safe ? 1 : 0;
    }
    default:
        return GS_ERR_BAD_CALL;
    }
}

/* Who holds the keyboard and pointer (0 if nobody): the screen lets them
 * move the pointer even while another program draws (screen.c). */
int input_owner(void)
{
    return owner;
}

void input_release_for(int task_id)
{
    u64 flags = irq_save();
    if (owner == task_id) {
        owner = 0;
        owner_waiting = false;
        bell = 0;
        first = count = 0;
    }
    irq_restore(flags);
}
