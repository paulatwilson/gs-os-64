/* GS/OS 64 disk driver (step 6): virtio block device.
 * virtio is the standard way virtual machines offer hardware. QEMU's
 * virt board has 32 virtio slots; we look for the first disk.
 *
 * Shared by the kernel and the boot loader. It polls for completion
 * rather than using interrupts, which keeps it simple and works the
 * same with or without the MMU on. */

#include "virtio_blk.h"
#include "board.h"
#include "arch.h"

/* Register offsets (virtio-mmio, version 2) */
#define VIRTIO_MAGIC_VALUE        0x000
#define VIRTIO_VERSION            0x004
#define VIRTIO_DEVICE_ID          0x008
#define VIRTIO_DEVICE_FEATURES    0x010
#define VIRTIO_DEVICE_FEATURES_SEL 0x014
#define VIRTIO_DRIVER_FEATURES    0x020
#define VIRTIO_DRIVER_FEATURES_SEL 0x024
#define VIRTIO_QUEUE_SEL          0x030
#define VIRTIO_QUEUE_NUM_MAX      0x034
#define VIRTIO_QUEUE_NUM          0x038
#define VIRTIO_QUEUE_READY        0x044
#define VIRTIO_QUEUE_NOTIFY       0x050
#define VIRTIO_INTERRUPT_STATUS   0x060
#define VIRTIO_INTERRUPT_ACK      0x064
#define VIRTIO_STATUS             0x070
#define VIRTIO_QUEUE_DESC_LOW     0x080
#define VIRTIO_QUEUE_DESC_HIGH    0x084
#define VIRTIO_QUEUE_AVAIL_LOW    0x090
#define VIRTIO_QUEUE_AVAIL_HIGH   0x094
#define VIRTIO_QUEUE_USED_LOW     0x0a0
#define VIRTIO_QUEUE_USED_HIGH    0x0a4
#define VIRTIO_CONFIG             0x100

#define MAGIC          0x74726976      /* "virt" */
#define DEVICE_BLOCK   2

#define STATUS_ACK         1
#define STATUS_DRIVER      2
#define STATUS_DRIVER_OK   4
#define STATUS_FEATURES_OK 8

#define FEATURE_VERSION_1  (1u << 0)   /* bit 32, in the upper word */

#define DESC_NEXT   1
#define DESC_WRITE  2                  /* the device writes this buffer */

#define REQ_READ    0
#define REQ_WRITE   1

#define QSIZE 8

struct vq_desc  { u64 addr; u32 len; u16 flags; u16 next; };
struct vq_avail { u16 flags; u16 idx; u16 ring[QSIZE]; u16 used_event; };
struct vq_used_elem { u32 id; u32 len; };
struct vq_used  { u16 flags; u16 idx; struct vq_used_elem ring[QSIZE]; u16 avail_event; };

struct blk_req  { u32 type; u32 reserved; u64 sector; };

static struct vq_desc desc[QSIZE] __attribute__((aligned(16)));
static struct vq_avail avail __attribute__((aligned(16)));
static struct vq_used used __attribute__((aligned(16)));
static struct blk_req req __attribute__((aligned(16)));
static u8 req_status __attribute__((aligned(16)));

static u64 base;
static u16 last_used;
static struct block_device disk;

#define REG(off) (*(volatile u32 *)(base + (off)))

static int request(u32 type, u64 sector, u32 count, void *buf)
{
    if (sector + count > disk.sectors)
        return -1;

    /* One request at a time. (Interrupt-driven, queued I/O comes later.) */
    u64 flags = irq_save();

    req.type = type;
    req.reserved = 0;
    req.sector = sector;
    req_status = 0xff;

    desc[0] = (struct vq_desc){ (u64)&req, sizeof(req), DESC_NEXT, 1 };
    desc[1] = (struct vq_desc){ (u64)buf, count * SECTOR_SIZE,
                                (u16)(DESC_NEXT | (type == REQ_READ ? DESC_WRITE : 0)), 2 };
    desc[2] = (struct vq_desc){ (u64)&req_status, 1, DESC_WRITE, 0 };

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

    int ok = (*(volatile u8 *)&req_status == 0) ? 0 : -1;
    irq_restore(flags);
    return ok;
}

static int blk_read(struct block_device *dev, u64 sector, u32 count, void *buf)
{
    (void)dev;
    return request(REQ_READ, sector, count, buf);
}

static int blk_write(struct block_device *dev, u64 sector, u32 count, const void *buf)
{
    (void)dev;
    return request(REQ_WRITE, sector, count, (void *)buf);
}

struct block_device *virtio_blk_init(void)
{
    base = 0;
    for (u64 i = 0; i < VIRTIO_MMIO_COUNT; i++) {
        u64 b = VIRTIO_MMIO_BASE + i * VIRTIO_MMIO_STRIDE;
        volatile u32 *r = (volatile u32 *)b;
        if (r[VIRTIO_MAGIC_VALUE / 4] == MAGIC &&
            r[VIRTIO_DEVICE_ID / 4] == DEVICE_BLOCK) {
            base = b;
            break;
        }
    }
    if (!base || REG(VIRTIO_VERSION) != 2)
        return NULL;     /* no disk, or old-style (legacy) virtio */

    /* The standard start-up handshake. */
    REG(VIRTIO_STATUS) = 0;
    REG(VIRTIO_STATUS) = STATUS_ACK;
    REG(VIRTIO_STATUS) = STATUS_ACK | STATUS_DRIVER;

    REG(VIRTIO_DEVICE_FEATURES_SEL) = 1;
    if (!(REG(VIRTIO_DEVICE_FEATURES) & FEATURE_VERSION_1))
        return NULL;
    REG(VIRTIO_DRIVER_FEATURES_SEL) = 0;
    REG(VIRTIO_DRIVER_FEATURES) = 0;
    REG(VIRTIO_DRIVER_FEATURES_SEL) = 1;
    REG(VIRTIO_DRIVER_FEATURES) = FEATURE_VERSION_1;

    REG(VIRTIO_STATUS) = STATUS_ACK | STATUS_DRIVER | STATUS_FEATURES_OK;
    if (!(REG(VIRTIO_STATUS) & STATUS_FEATURES_OK))
        return NULL;

    /* Queue 0: where requests go. */
    REG(VIRTIO_QUEUE_SEL) = 0;
    if (REG(VIRTIO_QUEUE_NUM_MAX) < QSIZE)
        return NULL;
    REG(VIRTIO_QUEUE_NUM) = QSIZE;
    REG(VIRTIO_QUEUE_DESC_LOW)   = (u32)(u64)desc;
    REG(VIRTIO_QUEUE_DESC_HIGH)  = (u32)((u64)desc >> 32);
    REG(VIRTIO_QUEUE_AVAIL_LOW)  = (u32)(u64)&avail;
    REG(VIRTIO_QUEUE_AVAIL_HIGH) = (u32)((u64)&avail >> 32);
    REG(VIRTIO_QUEUE_USED_LOW)   = (u32)(u64)&used;
    REG(VIRTIO_QUEUE_USED_HIGH)  = (u32)((u64)&used >> 32);
    REG(VIRTIO_QUEUE_READY) = 1;

    REG(VIRTIO_STATUS) = STATUS_ACK | STATUS_DRIVER | STATUS_FEATURES_OK | STATUS_DRIVER_OK;

    /* Disk size lives in the config area, as a 64-bit sector count. */
    u64 lo = REG(VIRTIO_CONFIG + 0);
    u64 hi = REG(VIRTIO_CONFIG + 4);

    last_used = 0;
    disk.name = "virtio disk";
    disk.sectors = lo | (hi << 32);
    disk.read = blk_read;
    disk.write = blk_write;
    disk.priv = NULL;
    return &disk;
}
