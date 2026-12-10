/* GS/OS 64 disk driver (step 6): virtio block device.
 * virtio is the standard way virtual machines offer hardware. QEMU's
 * virt board has 32 virtio slots; we look for the first disk. The
 * register names are in virtio_mmio.h (shared with the screen driver).
 *
 * The loader and early kernel boot poll. Once scheduling is available,
 * callers sleep until the disk interrupt reports completion. */

#include "virtio_blk.h"
#include "board.h"
#include "virtio_mmio.h"
#include "arch.h"

#define DESC_NEXT  VIRTQ_DESC_NEXT
#define DESC_WRITE VIRTQ_DESC_WRITE

#define REQ_READ    0
#define REQ_WRITE   1

#define QSIZE 8
#define REQ_DESCS 3
#define REQ_SLOTS (QSIZE / REQ_DESCS)

struct vq_desc  { u64 addr; u32 len; u16 flags; u16 next; };
struct vq_avail { u16 flags; u16 idx; u16 ring[QSIZE]; u16 used_event; };
struct vq_used_elem { u32 id; u32 len; };
struct vq_used  { u16 flags; u16 idx; struct vq_used_elem ring[QSIZE]; u16 avail_event; };

struct blk_req  { u32 type; u32 reserved; u64 sector; };

static struct vq_desc desc[QSIZE] __attribute__((aligned(16)));
static struct vq_avail avail __attribute__((aligned(16)));
static struct vq_used used __attribute__((aligned(16)));
static struct blk_slot {
    struct blk_req req;
    volatile u8 status;          /* written by the device */
    bool busy, done;             /* protected by masking IRQs */
} slots[REQ_SLOTS];

static void (*wait_event)(const void *);
static void (*wake_event)(const void *);

static u64 base;
static u16 last_used;
static struct block_device disk;

#define REG(off) (*(volatile u32 *)(base + (off)))

static bool in_range(u64 sector, u32 count)
{
    return count && count <= (u32)-1 / SECTOR_SIZE &&
           sector <= disk.sectors && count <= disk.sectors - sector;
}

static void submit(unsigned i, u32 type, u64 sector, u32 count, const void *buf)
{
    struct blk_slot *slot = &slots[i];
    u16 head = i * REQ_DESCS;
    slot->busy = true;
    slot->done = false;
    slot->req = (struct blk_req){ type, 0, sector };
    slot->status = 0xff;

    desc[head] = (struct vq_desc){ (u64)&slot->req, sizeof(slot->req), DESC_NEXT, head + 1 };
    desc[head + 1] = (struct vq_desc){ (u64)buf, count * SECTOR_SIZE,
                                    DESC_NEXT | (type == REQ_READ ? DESC_WRITE : 0), head + 2 };
    desc[head + 2] = (struct vq_desc){ (u64)&slot->status, 1, DESC_WRITE, 0 };

    avail.ring[avail.idx % QSIZE] = head;
    dsb();
    avail.idx++;
    dsb();
    REG(VIRTIO_QUEUE_NOTIFY) = 0;
}

/* Acknowledge before draining, so a completion arriving during the
 * drain may raise a fresh interrupt. */
static void complete(void)
{
    REG(VIRTIO_INTERRUPT_ACK) = REG(VIRTIO_INTERRUPT_STATUS);
    dsb();
    while (last_used != *(volatile u16 *)&used.idx) {
        dsb();
        u32 head = used.ring[last_used % QSIZE].id;
        last_used++;
        if (head % REQ_DESCS || head >= REQ_SLOTS * REQ_DESCS)
            continue;
        struct blk_slot *slot = &slots[head / REQ_DESCS];
        slot->done = true;
        if (wake_event)
            wake_event(slot);
    }
}

static unsigned free_slot(void)
{
    unsigned i = 0;
    while (i < REQ_SLOTS && slots[i].busy)
        i++;
    return i;
}

static int request(u32 type, u64 sector, u32 count, const void *buf)
{
    if (!in_range(sector, count))
        return -1;

    u64 flags = irq_save();
    unsigned i = free_slot();
    while (i == REQ_SLOTS) {
        wait_event(slots);
        i = free_slot();
    }
    struct blk_slot *slot = &slots[i];
    submit(i, type, sector, count, buf);
    if (wait_event) {
        while (!slot->done)
            wait_event(slot);
    } else {
        while (*(volatile u16 *)&used.idx == last_used)
            ;
        complete();
    }
    int result = slot->status == 0 ? 0 : -1;
    slot->busy = false;
    if (wake_event)
        wake_event(slots);
    irq_restore(flags);
    return result;
}

static u32 disk_irq(void)
{
    return VIRTIO_MMIO_IRQ + (u32)((base - VIRTIO_MMIO_BASE) / VIRTIO_MMIO_STRIDE);
}

int virtio_blk_enable_irqs(void (*wait)(const void *), void (*wake)(const void *))
{
    if (!base || !disk.sectors)
        return -1;
    wait_event = wait;
    wake_event = wake;
    return (int)disk_irq();
}

bool virtio_blk_interrupt(u32 irq)
{
    if (!wake_event || irq != disk_irq())
        return false;
    complete();
    return true;
}

static bool panic_drain(void)
{
    u64 start = read_sysreg(cntvct_el0);
    u64 limit = read_sysreg(cntfrq_el0) * 2;
    while (*(volatile u16 *)&used.idx != avail.idx) {
        if (read_sysreg(cntvct_el0) - start >= limit)
            return false;
    }
    dsb();
    last_used = avail.idx;
    REG(VIRTIO_INTERRUPT_ACK) = REG(VIRTIO_INTERRUPT_STATUS);
    dsb();
    return true;
}

int virtio_blk_panic_write(u64 sector, u32 count, const void *buf)
{
    if (!in_range(sector, count) || !panic_drain())
        return -1;

    /* All submitted DMA has finished. The old owners will never resume. */
    submit(0, REQ_WRITE, sector, count, buf);
    if (!panic_drain())
        return -1;
    return slots[0].status == 0 ? 0 : -1;
}

static int blk_read(struct block_device *dev, u64 sector, u32 count, void *buf)
{
    (void)dev;
    return request(REQ_READ, sector, count, buf);
}

static int blk_write(struct block_device *dev, u64 sector, u32 count, const void *buf)
{
    (void)dev;
    return request(REQ_WRITE, sector, count, buf);
}

struct block_device *virtio_blk_init(void)
{
    base = 0;
    for (u64 i = 0; i < VIRTIO_MMIO_COUNT; i++) {
        u64 b = VIRTIO_MMIO_BASE + i * VIRTIO_MMIO_STRIDE;
        volatile u32 *r = (volatile u32 *)b;
        if (r[VIRTIO_MAGIC_VALUE / 4] == VIRTIO_MAGIC &&
            r[VIRTIO_DEVICE_ID / 4] == VIRTIO_DEVICE_BLOCK) {
            base = b;
            break;
        }
    }
    if (!base || REG(VIRTIO_VERSION) != 2)
        return NULL;     /* no disk, or old-style (legacy) virtio */

    /* The standard start-up handshake. */
    REG(VIRTIO_STATUS) = 0;
    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK;
    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER;

    REG(VIRTIO_DEVICE_FEATURES_SEL) = 1;
    if (!(REG(VIRTIO_DEVICE_FEATURES) & VIRTIO_FEATURE_VERSION_1))
        return NULL;
    REG(VIRTIO_DRIVER_FEATURES_SEL) = 0;
    REG(VIRTIO_DRIVER_FEATURES) = 0;
    REG(VIRTIO_DRIVER_FEATURES_SEL) = 1;
    REG(VIRTIO_DRIVER_FEATURES) = VIRTIO_FEATURE_VERSION_1;

    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER | VIRTIO_STATUS_FEATURES_OK;
    if (!(REG(VIRTIO_STATUS) & VIRTIO_STATUS_FEATURES_OK))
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

    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER | VIRTIO_STATUS_FEATURES_OK | VIRTIO_STATUS_DRIVER_OK;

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
