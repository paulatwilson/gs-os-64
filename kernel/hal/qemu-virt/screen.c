/* QEMU virt board: the screen, through virtio-gpu in 2D.
 *
 * virtio-gpu is QEMU's virtual graphics card. It talks over the same
 * virtio system as the disk: we put a command in memory, point the card
 * at it, and it writes back an answer. We use only its 2D side:
 *
 *   1. Make a "resource": the card's name for a picture of a given size
 *      and colour format.
 *   2. Attach our memory to it, so the picture's dots live in RAM we
 *      draw into (the framebuffer).
 *   3. Set the scanout (the card's word for a screen) to show it.
 *   4. After drawing, "transfer" the changed area (the card copies it
 *      from our memory) and "flush" it (the card puts it on screen).
 *
 * Like the disk driver, it polls for answers rather than using
 * interrupts. A command takes a few microseconds in QEMU.
 *
 * The protocol is in the virtio specification (version 1.2), section
 * 5.7, "GPU Device". */

#include "hal.h"
#include "board.h"
#include "virtio_mmio.h"
#include "arch.h"
#include "kernel.h"
#include "virtio_gpu.h"

/* Commands and answers */
#define CMD_GET_DISPLAY_INFO      0x0100
#define CMD_RESOURCE_CREATE_2D    0x0101
#define CMD_SET_SCANOUT           0x0103
#define CMD_RESOURCE_FLUSH        0x0104
#define CMD_TRANSFER_TO_HOST_2D   0x0105
#define CMD_RESOURCE_ATTACH_BACKING 0x0106
#define CMD_UPDATE_CURSOR         0x0300
#define CMD_MOVE_CURSOR           0x0301
#define RESP_OK_NODATA            0x1100
#define RESP_OK_DISPLAY_INFO      0x1101

/* B8G8R8X8: blue, green, red, then a spare byte, in memory order; so a
 * u32 dot reads 0xXXRRGGBB, the way we write colours. */
#define FORMAT_B8G8R8X8           2
/* The same with real see-through in the spare byte: the pointer's. */
#define FORMAT_B8G8R8A8           1

#define MAX_SCANOUTS 16
#define RESOURCE_ID  1                 /* layer 0's picture */
#define POINTER_ID   2                 /* the pointer's picture */

/* Feature bit 0, in the lower word: the card takes 3D commands. */
#define FEATURE_VIRGL (1u << 0)

struct hdr {
    u32 type;
    u32 flags;
    u64 fence_id;
    u32 ctx_id;
    u8  ring_idx;
    u8  padding[3];
};

struct rect { u32 x, y, width, height; };

struct display_info {
    struct hdr hdr;
    struct { struct rect r; u32 enabled; u32 flags; } modes[MAX_SCANOUTS];
};

struct create_2d {
    struct hdr hdr;
    u32 resource_id, format, width, height;
};

struct attach_backing {
    struct hdr hdr;
    u32 resource_id, nr_entries;
    struct { u64 addr; u32 length; u32 padding; } entry;   /* one piece: our memory is in one run */
};

struct set_scanout {
    struct hdr hdr;
    struct rect r;
    u32 scanout_id, resource_id;
};

struct transfer_2d {
    struct hdr hdr;
    struct rect r;
    u64 offset;
    u32 resource_id, padding;
};

struct flush {
    struct hdr hdr;
    struct rect r;
    u32 resource_id, padding;
};

/* The control queue (queue 0): two descriptors per command, the command
 * (the card reads it) then the answer (the card writes it). */
#define QSIZE 8

struct vq_desc  { u64 addr; u32 len; u16 flags; u16 next; };
struct vq_avail { u16 flags; u16 idx; u16 ring[QSIZE]; u16 used_event; };
struct vq_used_elem { u32 id; u32 len; };
struct vq_used  { u16 flags; u16 idx; struct vq_used_elem ring[QSIZE]; u16 avail_event; };

static struct vq_desc desc[QSIZE] __attribute__((aligned(16)));
static struct vq_avail avail __attribute__((aligned(16)));
static struct vq_used used __attribute__((aligned(16)));

static union {
    struct hdr hdr;
    struct create_2d create;
    struct attach_backing attach;
    struct set_scanout scanout;
    struct transfer_2d transfer;
    struct flush flush;
} cmd __attribute__((aligned(16)));

static union {
    struct hdr hdr;
    struct display_info info;
} answer __attribute__((aligned(16)));

/* The pointer queue (queue 1): one descriptor per command, no answer.
 * MOVE only changes where it is; UPDATE also sets its picture, or hides
 * it (picture 0). */
struct update_cursor {
    struct hdr hdr;
    u32 scanout_id, x, y, padding;
    u32 resource_id, hot_x, hot_y, padding2;
};

static struct vq_desc pdesc[QSIZE] __attribute__((aligned(16)));
static struct vq_avail pavail __attribute__((aligned(16)));
static struct vq_used pused __attribute__((aligned(16)));
static struct update_cursor pcmd __attribute__((aligned(16)));
static u16 plast_used;
static bool pointer_queue;             /* queue 1 is set up */
static bool pointer_made;              /* POINTER_ID exists, with its memory attached */
static u32 pointer_x, pointer_y, pointer_hot_x, pointer_hot_y;
static bool pointer_shown;
/* The pointer's picture, which the card copies from. */
static u32 pointer_pixels[HAL_POINTER_SIZE * HAL_POINTER_SIZE] __attribute__((aligned(4096)));

static u64 base;
static bool has_3d;                    /* the card agreed to 3D (virgl) */
static u16 last_used;
static bool ready;
static u32 screen_width, screen_height;
static u32 showing = RESOURCE_ID;      /* the picture screen 0 shows: ours, or a GPU picture */

#define REG(off) (*(volatile u32 *)(base + (off)))

/* Send `cmd` (len bytes) and wait for the answer. Returns the answer's
 * type (RESP_...), or 0 if the card never answered sensibly. */
/* Send a command in one or two pieces (b may be NULL), and wait for the
 * answer. gpu.c uses this too: the 3D commands share the queue. */
u32 virtio_gpu_send(const void *a, u32 alen, const void *b, u32 blen, u32 answer_len)
{
    u64 flags = irq_save();

    answer.hdr.type = 0;
    desc[0] = (struct vq_desc){ (u64)a, alen, VIRTQ_DESC_NEXT, 1 };
    if (b) {
        desc[1] = (struct vq_desc){ (u64)b, blen, VIRTQ_DESC_NEXT, 2 };
        desc[2] = (struct vq_desc){ (u64)&answer, answer_len, VIRTQ_DESC_WRITE, 0 };
    } else {
        desc[1] = (struct vq_desc){ (u64)&answer, answer_len, VIRTQ_DESC_WRITE, 0 };
    }

    avail.ring[avail.idx % QSIZE] = 0;
    dsb();
    avail.idx++;
    dsb();
    REG(VIRTIO_QUEUE_NOTIFY) = 0;

    while (*(volatile u16 *)&used.idx == last_used)
        ;
    last_used++;
    REG(VIRTIO_INTERRUPT_ACK) = REG(VIRTIO_INTERRUPT_STATUS);
    dsb();

    u32 type = *(volatile u32 *)&answer.hdr.type;
    irq_restore(flags);
    return type;
}

static u32 send(u32 len, u32 answer_len)
{
    return virtio_gpu_send(&cmd, len, NULL, 0, answer_len);
}

bool virtio_gpu_has_3d(void)
{
    return ready && has_3d;
}

static void start_command(u32 type, u32 len)
{
    memset(&cmd, 0, len);
    cmd.hdr.type = type;
}

/* Find the card and bring it up. Asks it what size its screen would like. */
bool hal_screen_find(u32 *width, u32 *height)
{
    *width = *height = 0;
    if (ready) {
        *width = screen_width;
        *height = screen_height;
        return true;
    }

    base = 0;
    for (u64 i = 0; i < VIRTIO_MMIO_COUNT; i++) {
        u64 b = VIRTIO_MMIO_BASE + i * VIRTIO_MMIO_STRIDE;
        volatile u32 *r = (volatile u32 *)b;
        if (r[VIRTIO_MAGIC_VALUE / 4] == VIRTIO_MAGIC &&
            r[VIRTIO_DEVICE_ID / 4] == VIRTIO_DEVICE_GPU) {
            base = b;
            break;
        }
    }
    if (!base || REG(VIRTIO_VERSION) != 2)
        return false;    /* no graphics card (make run-text), or old-style virtio */

    /* The standard start-up handshake, the same as the disk's. Plain 2D
     * needs no extra features; we also take 3D ("virgl") if it's offered. */
    REG(VIRTIO_STATUS) = 0;
    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK;
    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER;

    REG(VIRTIO_DEVICE_FEATURES_SEL) = 1;
    if (!(REG(VIRTIO_DEVICE_FEATURES) & VIRTIO_FEATURE_VERSION_1))
        return false;
    REG(VIRTIO_DEVICE_FEATURES_SEL) = 0;
    u32 low = REG(VIRTIO_DEVICE_FEATURES) & FEATURE_VIRGL;
    REG(VIRTIO_DRIVER_FEATURES_SEL) = 0;
    REG(VIRTIO_DRIVER_FEATURES) = low;
    REG(VIRTIO_DRIVER_FEATURES_SEL) = 1;
    REG(VIRTIO_DRIVER_FEATURES) = VIRTIO_FEATURE_VERSION_1;

    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER | VIRTIO_STATUS_FEATURES_OK;
    if (!(REG(VIRTIO_STATUS) & VIRTIO_STATUS_FEATURES_OK))
        return false;
    has_3d = low != 0;

    /* Queue 0: commands. */
    REG(VIRTIO_QUEUE_SEL) = 0;
    if (REG(VIRTIO_QUEUE_NUM_MAX) < QSIZE)
        return false;
    REG(VIRTIO_QUEUE_NUM) = QSIZE;
    REG(VIRTIO_QUEUE_DESC_LOW)   = (u32)(u64)desc;
    REG(VIRTIO_QUEUE_DESC_HIGH)  = (u32)((u64)desc >> 32);
    REG(VIRTIO_QUEUE_AVAIL_LOW)  = (u32)(u64)&avail;
    REG(VIRTIO_QUEUE_AVAIL_HIGH) = (u32)((u64)&avail >> 32);
    REG(VIRTIO_QUEUE_USED_LOW)   = (u32)(u64)&used;
    REG(VIRTIO_QUEUE_USED_HIGH)  = (u32)((u64)&used >> 32);
    REG(VIRTIO_QUEUE_READY) = 1;
    last_used = 0;

    /* Queue 1: the hardware pointer. */
    REG(VIRTIO_QUEUE_SEL) = 1;
    if (REG(VIRTIO_QUEUE_NUM_MAX) >= QSIZE) {
        REG(VIRTIO_QUEUE_NUM) = QSIZE;
        REG(VIRTIO_QUEUE_DESC_LOW)   = (u32)(u64)pdesc;
        REG(VIRTIO_QUEUE_DESC_HIGH)  = (u32)((u64)pdesc >> 32);
        REG(VIRTIO_QUEUE_AVAIL_LOW)  = (u32)(u64)&pavail;
        REG(VIRTIO_QUEUE_AVAIL_HIGH) = (u32)((u64)&pavail >> 32);
        REG(VIRTIO_QUEUE_USED_LOW)   = (u32)(u64)&pused;
        REG(VIRTIO_QUEUE_USED_HIGH)  = (u32)((u64)&pused >> 32);
        REG(VIRTIO_QUEUE_READY) = 1;
        plast_used = 0;
        pointer_queue = true;
    }

    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
                         VIRTIO_STATUS_FEATURES_OK | VIRTIO_STATUS_DRIVER_OK;

    /* What size would the first screen like? */
    start_command(CMD_GET_DISPLAY_INFO, sizeof(struct hdr));
    if (send(sizeof(struct hdr), sizeof(struct display_info)) == RESP_OK_DISPLAY_INFO &&
        answer.info.modes[0].enabled) {
        *width = answer.info.modes[0].r.width;
        *height = answer.info.modes[0].r.height;
    }
    ready = true;
    return true;
}

int hal_screen_start(u32 width, u32 height, void *pixels)
{
    if (!ready || !width || !height)
        return -1;

    /* 1. The picture. */
    start_command(CMD_RESOURCE_CREATE_2D, sizeof(struct create_2d));
    cmd.create.resource_id = RESOURCE_ID;
    cmd.create.format = FORMAT_B8G8R8X8;
    cmd.create.width = width;
    cmd.create.height = height;
    if (send(sizeof(struct create_2d), sizeof(struct hdr)) != RESP_OK_NODATA)
        return -1;

    /* 2. Its dots live in our memory. */
    start_command(CMD_RESOURCE_ATTACH_BACKING, sizeof(struct attach_backing));
    cmd.attach.resource_id = RESOURCE_ID;
    cmd.attach.nr_entries = 1;
    cmd.attach.entry.addr = (u64)pixels;          /* the kernel's map is 1:1 */
    cmd.attach.entry.length = width * height * 4;
    if (send(sizeof(struct attach_backing), sizeof(struct hdr)) != RESP_OK_NODATA)
        return -1;

    /* 3. Screen 0 shows it. */
    start_command(CMD_SET_SCANOUT, sizeof(struct set_scanout));
    cmd.scanout.r = (struct rect){ 0, 0, width, height };
    cmd.scanout.scanout_id = 0;
    cmd.scanout.resource_id = RESOURCE_ID;
    if (send(sizeof(struct set_scanout), sizeof(struct hdr)) != RESP_OK_NODATA)
        return -1;

    screen_width = width;
    screen_height = height;
    return 0;
}

/* Point screen 0 at a picture, if it isn't already. */
static int scanout(u32 id)
{
    if (showing == id)
        return 0;
    start_command(CMD_SET_SCANOUT, sizeof(struct set_scanout));
    cmd.scanout.r = (struct rect){ 0, 0, screen_width, screen_height };
    cmd.scanout.scanout_id = 0;
    cmd.scanout.resource_id = id;
    if (send(sizeof(struct set_scanout), sizeof(struct hdr)) != RESP_OK_NODATA)
        return -1;
    showing = id;
    return 0;
}

static int flush(u32 id, struct rect r)
{
    start_command(CMD_RESOURCE_FLUSH, sizeof(struct flush));
    cmd.flush.r = r;
    cmd.flush.resource_id = id;
    return send(sizeof(struct flush), sizeof(struct hdr)) == RESP_OK_NODATA ? 0 : -1;
}

/* A GPU picture the screen's size goes on screen (GS_GPU_SHOW; the
 * kernel has checked the area). */
int virtio_gpu_show(u32 id, u32 x, u32 y, u32 w, u32 h)
{
    if (!ready || !screen_width || id == RESOURCE_ID || id == POINTER_ID)
        return -1;
    if (scanout(id))
        return -1;
    return flush(id, (struct rect){ x, y, w, h });
}

/* A GPU picture is going: if it's on screen, put ours back, all of it. */
void virtio_gpu_unshow(u32 id)
{
    if (showing == id && id != RESOURCE_ID)
        hal_screen_show(0, 0, screen_width, screen_height);
}

int hal_screen_show(u32 x, u32 y, u32 width, u32 height)
{
    if (!ready || !screen_width)
        return -1;
    /* A GPU picture was on screen: ours goes back, and all of it is
     * sent, as the card's copy may be old. */
    if (showing != RESOURCE_ID) {
        if (scanout(RESOURCE_ID))
            return -1;
        x = y = 0;
        width = screen_width;
        height = screen_height;
    }
    /* Keep the area on the screen. */
    if (x >= screen_width || y >= screen_height)
        return 0;
    if (width > screen_width - x)
        width = screen_width - x;
    if (height > screen_height - y)
        height = screen_height - y;
    if (!width || !height)
        return 0;
    struct rect r = { x, y, width, height };

    /* 4. Copy the area from our memory into the card's picture... */
    start_command(CMD_TRANSFER_TO_HOST_2D, sizeof(struct transfer_2d));
    cmd.transfer.r = r;
    cmd.transfer.offset = ((u64)y * screen_width + x) * 4;   /* where the area starts in our memory */
    cmd.transfer.resource_id = RESOURCE_ID;
    if (send(sizeof(struct transfer_2d), sizeof(struct hdr)) != RESP_OK_NODATA)
        return -1;

    /* ...then put it on screen. */
    return flush(RESOURCE_ID, r);
}

/* ---- The hardware pointer ---- */

/* Send pcmd on the pointer queue and wait until the card has taken it. */
static int send_pointer(u32 type)
{
    u64 flags = irq_save();
    pcmd.hdr = (struct hdr){ .type = type };
    pcmd.scanout_id = 0;
    pdesc[0] = (struct vq_desc){ (u64)&pcmd, sizeof(pcmd), 0, 0 };
    pavail.ring[pavail.idx % QSIZE] = 0;
    dsb();
    pavail.idx++;
    dsb();
    REG(VIRTIO_QUEUE_NOTIFY) = 1;
    while (*(volatile u16 *)&pused.idx == plast_used)
        ;
    plast_used++;
    REG(VIRTIO_INTERRUPT_ACK) = REG(VIRTIO_INTERRUPT_STATUS);
    dsb();
    irq_restore(flags);
    return 0;
}

int hal_pointer_image(const u32 *pixels, u32 hot_x, u32 hot_y)
{
    if (!ready || !screen_width || !pointer_queue)
        return -1;
    if (hot_x >= HAL_POINTER_SIZE || hot_y >= HAL_POINTER_SIZE)
        return -1;
    memcpy(pointer_pixels, pixels, sizeof(pointer_pixels));

    if (!pointer_made) {
        start_command(CMD_RESOURCE_CREATE_2D, sizeof(struct create_2d));
        cmd.create.resource_id = POINTER_ID;
        cmd.create.format = FORMAT_B8G8R8A8;
        cmd.create.width = HAL_POINTER_SIZE;
        cmd.create.height = HAL_POINTER_SIZE;
        if (send(sizeof(struct create_2d), sizeof(struct hdr)) != RESP_OK_NODATA)
            return -1;
        start_command(CMD_RESOURCE_ATTACH_BACKING, sizeof(struct attach_backing));
        cmd.attach.resource_id = POINTER_ID;
        cmd.attach.nr_entries = 1;
        cmd.attach.entry.addr = (u64)pointer_pixels;
        cmd.attach.entry.length = sizeof(pointer_pixels);
        if (send(sizeof(struct attach_backing), sizeof(struct hdr)) != RESP_OK_NODATA)
            return -1;
        pointer_made = true;
    }

    /* The card copies the picture from our memory... */
    start_command(CMD_TRANSFER_TO_HOST_2D, sizeof(struct transfer_2d));
    cmd.transfer.r = (struct rect){ 0, 0, HAL_POINTER_SIZE, HAL_POINTER_SIZE };
    cmd.transfer.resource_id = POINTER_ID;
    if (send(sizeof(struct transfer_2d), sizeof(struct hdr)) != RESP_OK_NODATA)
        return -1;

    /* ...and shows it as the pointer. */
    pointer_hot_x = hot_x;
    pointer_hot_y = hot_y;
    memset(&pcmd, 0, sizeof(pcmd));
    pcmd.x = pointer_x;
    pcmd.y = pointer_y;
    pcmd.resource_id = POINTER_ID;
    pcmd.hot_x = hot_x;
    pcmd.hot_y = hot_y;
    pointer_shown = true;
    return send_pointer(CMD_UPDATE_CURSOR);
}

int hal_pointer_move(u32 x, u32 y)
{
    if (!pointer_queue)
        return -1;
    pointer_x = x;
    pointer_y = y;
    if (!pointer_shown)
        return 0;
    memset(&pcmd, 0, sizeof(pcmd));
    pcmd.x = x;
    pcmd.y = y;
    pcmd.resource_id = POINTER_ID;
    pcmd.hot_x = pointer_hot_x;
    pcmd.hot_y = pointer_hot_y;
    return send_pointer(CMD_MOVE_CURSOR);
}

void hal_pointer_hide(void)
{
    if (!pointer_queue || !pointer_shown)
        return;
    memset(&pcmd, 0, sizeof(pcmd));
    pcmd.resource_id = 0;              /* no picture: hidden */
    send_pointer(CMD_UPDATE_CURSOR);
    pointer_shown = false;
}
