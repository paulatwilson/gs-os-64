/* QEMU virt board: keyboards, mice and tablets, through virtio-input.
 *
 * virtio-input is QEMU's virtual input device. A keyboard, a mouse and a
 * tablet are each one of these, in its own virtio slot. Each sends small
 * events, the same ones Linux uses (its "evdev" events):
 *
 *   type   EV_KEY (a key or button: code, 1 down / 0 up / 2 repeat),
 *          EV_REL (moved by: REL_X, REL_Y, REL_WHEEL),
 *          EV_ABS (is at: ABS_X, ABS_Y, in the device's own range),
 *          EV_SYN (SYN_REPORT: "that's one whole report").
 *
 * We hand the device 64 empty 8-byte buffers on its event queue. It
 * fills one per event and interrupts. The interrupt handler (kernel/core/
 * input.c) calls hal_input_read, which turns them into GS/OS's own events
 * (hal.h) and hands the buffers back.
 *
 * Turning them into GS/OS events:
 *   - Keys become USB key numbers (HID usages) through one table, so
 *     everything above sees the same numbers the Pi's USB keyboard sends.
 *   - Repeats are dropped: value 2, and a "down" for a key already down.
 *     The window server makes its own repeats, the same on every machine.
 *   - Moves and positions are gathered until SYN_REPORT, then sent as one
 *     event, before any button changes in that report, so a click lands
 *     where the pointer is.
 *   - A tablet's position is scaled from its own range to 0 to 65535.
 *
 * The protocol is in the virtio specification (version 1.2), section
 * 5.8, "Input Device". */

#include "hal.h"
#include "board.h"
#include "virtio_mmio.h"
#include "arch.h"
#include "kernel.h"

/* evdev event types and codes */
#define EV_SYN 0
#define EV_KEY 1
#define EV_REL 2
#define EV_ABS 3
#define SYN_REPORT 0
#define REL_X 0
#define REL_Y 1
#define REL_HWHEEL 6
#define REL_WHEEL 8
#define ABS_X 0
#define ABS_Y 1
#define BTN_LEFT   0x110
#define BTN_RIGHT  0x111
#define BTN_MIDDLE 0x112
#define BTN_LAST   0x117
#define KEY_A      30

/* The device's settings ("config"): pick what to ask about with select
 * and subsel, then read size bytes of the answer. */
#define CFG_SELECT 0x100
#define CFG_SUBSEL 0x101
#define CFG_SIZE   0x102
#define CFG_DATA   0x108
#define CFG_ID_NAME  0x01
#define CFG_EV_BITS  0x11
#define CFG_ABS_INFO 0x12

#define MAX_DEVICES 4
#define QSIZE 64

struct vq_desc  { u64 addr; u32 len; u16 flags; u16 next; };
struct vq_avail { u16 flags; u16 idx; u16 ring[QSIZE]; u16 used_event; };
struct vq_used_elem { u32 id; u32 len; };
struct vq_used  { u16 flags; u16 idx; struct vq_used_elem ring[QSIZE]; u16 avail_event; };

struct evdev_event { u16 type; u16 code; u32 value; };

struct device {
    u64 base;
    u32 irq;
    u32 kinds;                         /* HAL_INPUT_HAS_... */
    i32 abs_min[2], abs_max[2];        /* a tablet's range, across and down */
    u16 last_used;

    struct vq_desc desc[QSIZE] __attribute__((aligned(16)));
    struct vq_avail avail __attribute__((aligned(16)));
    struct vq_used used __attribute__((aligned(16)));
    struct evdev_event events[QSIZE] __attribute__((aligned(16)));

    /* The report being gathered, until SYN_REPORT. */
    i32 dx, dy, wheel_x, wheel_y;
    i32 at_x, at_y;                    /* the last position (a tablet sends only what changed) */
    bool moved, placed;
    struct hal_input_event later[16];  /* key and button changes, sent after the move */
    int later_count;
};

static struct device devices[MAX_DEVICES];
static int device_count;

/* Which keys are down, by USB number, so repeats can be dropped. */
static u8 keys_down[256 / 8];

#define REG(d, off) (*(volatile u32 *)((d)->base + (off)))
#define REG8(d, off) (*(volatile u8 *)((d)->base + (off)))

/* Linux key numbers to USB key numbers (HID usage page 7). Keys not in
 * the table (0) are dropped. KEY_BACKSLASH stands for both USB's 0x31
 * (the US \ key) and 0x32 (the # key on ISO keyboards); we give 0x31,
 * and the PC British layout treats both the same. */
static const u8 usb_key[256] = {
    [1] = 0x29,                                   /* Esc */
    [2] = 0x1e, [3] = 0x1f, [4] = 0x20, [5] = 0x21, [6] = 0x22,
    [7] = 0x23, [8] = 0x24, [9] = 0x25, [10] = 0x26, [11] = 0x27,   /* 1 to 9, 0 */
    [12] = 0x2d, [13] = 0x2e,                     /* - = */
    [14] = 0x2a, [15] = 0x2b,                     /* Backspace, Tab */
    [16] = 0x14, [17] = 0x1a, [18] = 0x08, [19] = 0x15, [20] = 0x17,   /* q w e r t */
    [21] = 0x1c, [22] = 0x18, [23] = 0x0c, [24] = 0x12, [25] = 0x13,   /* y u i o p */
    [26] = 0x2f, [27] = 0x30,                     /* [ ] */
    [28] = 0x28,                                  /* Return */
    [29] = 0xe0,                                  /* left Ctrl */
    [30] = 0x04, [31] = 0x16, [32] = 0x07, [33] = 0x09, [34] = 0x0a,   /* a s d f g */
    [35] = 0x0b, [36] = 0x0d, [37] = 0x0e, [38] = 0x0f,               /* h j k l */
    [39] = 0x33, [40] = 0x34, [41] = 0x35,        /* ; ' ` */
    [42] = 0xe1,                                  /* left Shift */
    [43] = 0x31,                                  /* \ (or ISO #) */
    [44] = 0x1d, [45] = 0x1b, [46] = 0x06, [47] = 0x19, [48] = 0x05,   /* z x c v b */
    [49] = 0x11, [50] = 0x10,                     /* n m */
    [51] = 0x36, [52] = 0x37, [53] = 0x38,        /* , . / */
    [54] = 0xe5,                                  /* right Shift */
    [55] = 0x55,                                  /* keypad * */
    [56] = 0xe2,                                  /* left Alt (Option) */
    [57] = 0x2c,                                  /* Space */
    [58] = 0x39,                                  /* Caps Lock */
    [59] = 0x3a, [60] = 0x3b, [61] = 0x3c, [62] = 0x3d, [63] = 0x3e,
    [64] = 0x3f, [65] = 0x40, [66] = 0x41, [67] = 0x42, [68] = 0x43,   /* F1 to F10 */
    [69] = 0x53, [70] = 0x47,                     /* Num Lock, Scroll Lock */
    [71] = 0x5f, [72] = 0x60, [73] = 0x61, [74] = 0x56,               /* keypad 7 8 9 - */
    [75] = 0x5c, [76] = 0x5d, [77] = 0x5e, [78] = 0x57,               /* keypad 4 5 6 + */
    [79] = 0x59, [80] = 0x5a, [81] = 0x5b, [82] = 0x62, [83] = 0x63, /* keypad 1 2 3 0 . */
    [86] = 0x64,                                  /* the ISO key by left Shift (or a Mac's §) */
    [87] = 0x44, [88] = 0x45,                     /* F11, F12 */
    [96] = 0x58,                                  /* keypad Enter */
    [97] = 0xe4,                                  /* right Ctrl */
    [98] = 0x54,                                  /* keypad / */
    [99] = 0x46,                                  /* Print Screen */
    [100] = 0xe6,                                 /* right Alt (AltGr) */
    [102] = 0x4a, [103] = 0x52, [104] = 0x4b,     /* Home, Up, Page Up */
    [105] = 0x50, [106] = 0x4f,                   /* Left, Right */
    [107] = 0x4d, [108] = 0x51, [109] = 0x4e,     /* End, Down, Page Down */
    [110] = 0x49, [111] = 0x4c,                   /* Insert, Delete */
    [113] = 0x7f, [114] = 0x81, [115] = 0x80,     /* Mute, Volume Down, Volume Up */
    [116] = 0x66,                                 /* Power */
    [117] = 0x67,                                 /* keypad = */
    [119] = 0x48,                                 /* Pause */
    [121] = 0x85,                                 /* keypad , */
    [125] = 0xe3, [126] = 0xe7,                   /* left and right system key (Command, Windows) */
    [127] = 0x65,                                 /* Menu */
    [183] = 0x68, [184] = 0x69, [185] = 0x6a, [186] = 0x6b, [187] = 0x6c, [188] = 0x6d,
    [189] = 0x6e, [190] = 0x6f, [191] = 0x70, [192] = 0x71, [193] = 0x72, [194] = 0x73,  /* F13 to F24 */
};

/* Read the device's answer to (select, subsel) into buf. Returns its size. */
static u32 config(struct device *d, u8 select, u8 subsel, u8 *buf, u32 room)
{
    REG8(d, CFG_SELECT) = select;
    REG8(d, CFG_SUBSEL) = subsel;
    dsb();
    u32 size = REG8(d, CFG_SIZE);
    if (size > room)
        size = room;
    for (u32 i = 0; i < size; i++)
        buf[i] = REG8(d, CFG_DATA + i);
    return size;
}

static bool has_bit(const u8 *bits, u32 size, u32 n)
{
    return n / 8 < size && (bits[n / 8] & (1u << (n % 8)));
}

/* Hand buffer i back to the device. */
static void give_back(struct device *d, u16 i)
{
    d->avail.ring[d->avail.idx % QSIZE] = i;
    dsb();
    d->avail.idx++;
}

static bool start_device(struct device *d)
{
    if (REG(d, VIRTIO_VERSION) != 2)
        return false;
    REG(d, VIRTIO_STATUS) = 0;
    REG(d, VIRTIO_STATUS) = VIRTIO_STATUS_ACK;
    REG(d, VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER;
    REG(d, VIRTIO_DEVICE_FEATURES_SEL) = 1;
    if (!(REG(d, VIRTIO_DEVICE_FEATURES) & VIRTIO_FEATURE_VERSION_1))
        return false;
    REG(d, VIRTIO_DRIVER_FEATURES_SEL) = 0;
    REG(d, VIRTIO_DRIVER_FEATURES) = 0;
    REG(d, VIRTIO_DRIVER_FEATURES_SEL) = 1;
    REG(d, VIRTIO_DRIVER_FEATURES) = VIRTIO_FEATURE_VERSION_1;
    REG(d, VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER | VIRTIO_STATUS_FEATURES_OK;
    if (!(REG(d, VIRTIO_STATUS) & VIRTIO_STATUS_FEATURES_OK))
        return false;

    /* What is it? A keyboard has the A key; a mouse moves by; a tablet is at. */
    u8 bits[128];
    u32 n = config(d, CFG_EV_BITS, EV_KEY, bits, sizeof(bits));
    if (has_bit(bits, n, KEY_A))
        d->kinds |= HAL_INPUT_HAS_KEYBOARD;
    n = config(d, CFG_EV_BITS, EV_REL, bits, sizeof(bits));
    if (has_bit(bits, n, REL_X) && has_bit(bits, n, REL_Y))
        d->kinds |= HAL_INPUT_HAS_MOUSE;
    n = config(d, CFG_EV_BITS, EV_ABS, bits, sizeof(bits));
    if (has_bit(bits, n, ABS_X) && has_bit(bits, n, ABS_Y)) {
        for (int axis = 0; axis < 2; axis++) {
            u8 info[20];
            if (config(d, CFG_ABS_INFO, (u8)(ABS_X + axis), info, sizeof(info)) < 8)
                continue;
            d->abs_min[axis] = (i32)(info[0] | info[1] << 8 | info[2] << 16 | (u32)info[3] << 24);
            d->abs_max[axis] = (i32)(info[4] | info[5] << 8 | info[6] << 16 | (u32)info[7] << 24);
        }
        if (d->abs_max[0] > d->abs_min[0] && d->abs_max[1] > d->abs_min[1])
            d->kinds |= HAL_INPUT_HAS_TABLET;
    }
    if (!d->kinds)
        return false;                  /* something we don't understand: leave it alone */

    /* Queue 0: events, all buffers given to the device at once. (Queue 1,
     * for setting the keyboard's lights, isn't used.) */
    REG(d, VIRTIO_QUEUE_SEL) = 0;
    if (REG(d, VIRTIO_QUEUE_NUM_MAX) < QSIZE)
        return false;
    REG(d, VIRTIO_QUEUE_NUM) = QSIZE;
    for (u16 i = 0; i < QSIZE; i++) {
        d->desc[i] = (struct vq_desc){ (u64)&d->events[i], sizeof(struct evdev_event),
                                       VIRTQ_DESC_WRITE, 0 };
        give_back(d, i);
    }
    REG(d, VIRTIO_QUEUE_DESC_LOW)   = (u32)(u64)d->desc;
    REG(d, VIRTIO_QUEUE_DESC_HIGH)  = (u32)((u64)d->desc >> 32);
    REG(d, VIRTIO_QUEUE_AVAIL_LOW)  = (u32)(u64)&d->avail;
    REG(d, VIRTIO_QUEUE_AVAIL_HIGH) = (u32)((u64)&d->avail >> 32);
    REG(d, VIRTIO_QUEUE_USED_LOW)   = (u32)(u64)&d->used;
    REG(d, VIRTIO_QUEUE_USED_HIGH)  = (u32)((u64)&d->used >> 32);
    REG(d, VIRTIO_QUEUE_READY) = 1;
    d->last_used = 0;

    REG(d, VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
                            VIRTIO_STATUS_FEATURES_OK | VIRTIO_STATUS_DRIVER_OK;
    REG(d, VIRTIO_QUEUE_NOTIFY) = 0;
    return true;
}

u32 hal_input_start(void)
{
    u32 kinds = 0;
    device_count = 0;
    for (u64 slot = 0; slot < VIRTIO_MMIO_COUNT && device_count < MAX_DEVICES; slot++) {
        u64 b = VIRTIO_MMIO_BASE + slot * VIRTIO_MMIO_STRIDE;
        volatile u32 *r = (volatile u32 *)b;
        if (r[VIRTIO_MAGIC_VALUE / 4] != VIRTIO_MAGIC || r[VIRTIO_DEVICE_ID / 4] != VIRTIO_DEVICE_INPUT)
            continue;
        struct device *d = &devices[device_count];
        memset(d, 0, sizeof(*d));
        d->base = b;
        d->irq = VIRTIO_MMIO_IRQ + (u32)slot;
        if (!start_device(d)) {
            REG(d, VIRTIO_STATUS) = 0;           /* reset: we won't use it */
            continue;
        }
        kinds |= d->kinds;
        device_count++;
        hal_irq_enable(d->irq);
    }
    return kinds;
}

bool hal_input_owns_irq(u32 irq)
{
    for (int i = 0; i < device_count; i++)
        if (devices[i].irq == irq)
            return true;
    return false;
}

static void put(struct hal_input_event *out, int *n, u16 kind, u16 code, i32 x, i32 y)
{
    out[(*n)++] = (struct hal_input_event){ kind, code, x, y };
}

/* A tablet's position, from its range to 0..65535, to the nearest step:
 * rounding down here and again in the window server would put the
 * pointer a dot short. */
static i32 scale(const struct device *d, int axis, i32 v)
{
    i32 lo = d->abs_min[axis], hi = d->abs_max[axis];
    if (v <= lo)
        return 0;
    if (v >= hi)
        return 65535;
    return (i32)(((i64)(v - lo) * 65535 + (hi - lo) / 2) / (hi - lo));   /* to the nearest */
}

/* The report is complete: the move first, then the keys and buttons. */
static void finish_report(struct device *d, struct hal_input_event *out, int *n)
{
    if (d->moved && (d->dx || d->dy))
        put(out, n, HAL_INPUT_MOVE, 0, d->dx, d->dy);
    if (d->placed)
        put(out, n, HAL_INPUT_AT, 0, scale(d, 0, d->at_x), scale(d, 1, d->at_y));
    if (d->wheel_x || d->wheel_y)
        put(out, n, HAL_INPUT_WHEEL, 0, d->wheel_x, d->wheel_y);
    for (int i = 0; i < d->later_count; i++)
        out[(*n)++] = d->later[i];
    d->dx = d->dy = d->wheel_x = d->wheel_y = 0;
    d->moved = d->placed = false;
    d->later_count = 0;
}

/* One evdev event. */
static void take(struct device *d, const struct evdev_event *e, struct hal_input_event *out, int *n)
{
    switch (e->type) {
    case EV_SYN:
        if (e->code == SYN_REPORT)
            finish_report(d, out, n);
        break;
    case EV_REL:
        if (e->code == REL_X) { d->dx += (i32)e->value; d->moved = true; }
        else if (e->code == REL_Y) { d->dy += (i32)e->value; d->moved = true; }
        else if (e->code == REL_WHEEL) d->wheel_y -= (i32)e->value;     /* evdev: up is +1; ours: down is + */
        else if (e->code == REL_HWHEEL) d->wheel_x += (i32)e->value;
        break;
    case EV_ABS:
        if (e->code == ABS_X) { d->at_x = (i32)e->value; d->placed = true; }
        else if (e->code == ABS_Y) { d->at_y = (i32)e->value; d->placed = true; }
        break;
    case EV_KEY: {
        if (e->value == 2)
            break;                                   /* the device's own repeat */
        bool down = e->value != 0;
        struct hal_input_event k;
        if (e->code >= BTN_LEFT && e->code <= BTN_LAST) {
            static const u16 button[] = { 1, 2, 3 };  /* left, right, middle */
            u16 b = e->code - BTN_LEFT;
            k = (struct hal_input_event){ down ? HAL_INPUT_BUTTON_DOWN : HAL_INPUT_BUTTON_UP,
                                          b < 3 ? button[b] : (u16)(b + 1), 0, 0 };
        } else {
            u8 usb = e->code < 256 ? usb_key[e->code] : 0;
            if (!usb)
                break;
            bool was = keys_down[usb / 8] & (1u << (usb % 8));
            if (down == was)
                break;                               /* a repeat, or an up we never saw go down */
            if (down)
                keys_down[usb / 8] |= (u8)(1u << (usb % 8));
            else
                keys_down[usb / 8] &= (u8)~(1u << (usb % 8));
            k = (struct hal_input_event){ down ? HAL_INPUT_KEY_DOWN : HAL_INPUT_KEY_UP, usb, 0, 0 };
        }
        if (d->later_count == (int)(sizeof(d->later) / sizeof(d->later[0])))
            finish_report(d, out, n);                /* a very long report: send what we have */
        d->later[d->later_count++] = k;
        break;
    }
    }
}

int hal_input_read(struct hal_input_event *out, int max)
{
    int n = 0;
    for (int i = 0; i < device_count; i++) {
        struct device *d = &devices[i];
        /* Clear the interrupt first: an event arriving while we read
         * raises it again, so nothing is missed. */
        REG(d, VIRTIO_INTERRUPT_ACK) = REG(d, VIRTIO_INTERRUPT_STATUS);
        dsb();
        bool gave = false;
        /* Each event can finish a report: room for a whole one first. */
        while (*(volatile u16 *)&d->used.idx != d->last_used && max - n >= HAL_INPUT_ROOM) {
            struct vq_used_elem u = d->used.ring[d->last_used % QSIZE];
            d->last_used++;
            if (u.id < QSIZE) {
                struct evdev_event e = d->events[u.id];
                take(d, &e, out, &n);
                give_back(d, (u16)u.id);
                gave = true;
            }
        }
        if (gave) {
            dsb();
            REG(d, VIRTIO_QUEUE_NOTIFY) = 0;
        }
    }
    return n;
}
