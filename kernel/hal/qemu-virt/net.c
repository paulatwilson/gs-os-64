/* QEMU virt board: the network card, through virtio-net.
 *
 * virtio-net is QEMU's virtual Ethernet card. It has two queues:
 *
 *   queue 0, receive: we hand it RX_SIZE empty buffers; it fills one
 *            per frame that arrives and interrupts.
 *   queue 1, send:    we hand it a full buffer per frame to go out; it
 *            hands each back once sent.
 *
 * Each frame, both ways, starts with a 12-byte virtio header (offloads,
 * which we don't ask for, so it's all zeros going out and ignored
 * coming in). The rest is the plain Ethernet frame.
 *
 * Only the mechanism is here: frames in and out, nothing about IP. The
 * kernel's side (kernel/core/net.c) hands them to netserver, which runs
 * TCP/IP in userland.
 *
 * Buffers are static, so the boot loader (which links every board file)
 * needs nothing extra. The kernel's addresses are the real ones, so the
 * card is handed plain pointers.
 *
 * The protocol is in the virtio specification (version 1.2), section
 * 5.1, "Network Device". */

#include "hal.h"
#include "board.h"
#include "virtio_mmio.h"
#include "arch.h"
#include "kernel.h"

#define NET_F_MAC   (1u << 5)          /* the card has its own address, in its config */

#define RX_SIZE 64
#define TX_SIZE 32
#define HDR     12                     /* struct virtio_net_hdr, with num_buffers (version 1) */
#define BUF     1536                   /* room for the header and the largest frame */
#define CFG_MAC 0x100                  /* config: the card's address, 6 bytes */

struct vq_desc  { u64 addr; u32 len; u16 flags; u16 next; };
struct vq_used_elem { u32 id; u32 len; };

struct rx_queue {
    struct vq_desc desc[RX_SIZE] __attribute__((aligned(16)));
    struct { u16 flags; u16 idx; u16 ring[RX_SIZE]; u16 used_event; } avail __attribute__((aligned(16)));
    struct { u16 flags; u16 idx; struct vq_used_elem ring[RX_SIZE]; u16 avail_event; } used __attribute__((aligned(16)));
    u16 last_used;
    u8 buf[RX_SIZE][BUF] __attribute__((aligned(16)));
};

struct tx_queue {
    struct vq_desc desc[TX_SIZE] __attribute__((aligned(16)));
    struct { u16 flags; u16 idx; u16 ring[TX_SIZE]; u16 used_event; } avail __attribute__((aligned(16)));
    struct { u16 flags; u16 idx; struct vq_used_elem ring[TX_SIZE]; u16 avail_event; } used __attribute__((aligned(16)));
    u16 last_used;
    u16 free[TX_SIZE];                 /* buffers not with the card */
    u16 free_count;
    u8 buf[TX_SIZE][BUF] __attribute__((aligned(16)));
};

static u64 base;
static u32 irq;
static u8 mac[6];
static struct rx_queue rx;
static struct tx_queue tx;

#define REG(off)  (*(volatile u32 *)(base + (off)))
#define REG8(off) (*(volatile u8 *)(base + (off)))

static void set_queue(u32 q, u32 size, void *desc, void *avail, void *used)
{
    REG(VIRTIO_QUEUE_SEL) = q;
    REG(VIRTIO_QUEUE_NUM) = size;
    REG(VIRTIO_QUEUE_DESC_LOW)   = (u32)(u64)desc;
    REG(VIRTIO_QUEUE_DESC_HIGH)  = (u32)((u64)desc >> 32);
    REG(VIRTIO_QUEUE_AVAIL_LOW)  = (u32)(u64)avail;
    REG(VIRTIO_QUEUE_AVAIL_HIGH) = (u32)((u64)avail >> 32);
    REG(VIRTIO_QUEUE_USED_LOW)   = (u32)(u64)used;
    REG(VIRTIO_QUEUE_USED_HIGH)  = (u32)((u64)used >> 32);
    REG(VIRTIO_QUEUE_READY) = 1;
}

static void rx_give_back(u16 i)
{
    rx.avail.ring[rx.avail.idx % RX_SIZE] = i;
    dsb();
    rx.avail.idx++;
}

static bool start_device(void)
{
    if (REG(VIRTIO_VERSION) != 2)
        return false;
    REG(VIRTIO_STATUS) = 0;
    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK;
    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER;
    REG(VIRTIO_DEVICE_FEATURES_SEL) = 1;
    if (!(REG(VIRTIO_DEVICE_FEATURES) & VIRTIO_FEATURE_VERSION_1))
        return false;
    REG(VIRTIO_DEVICE_FEATURES_SEL) = 0;
    u32 wanted = REG(VIRTIO_DEVICE_FEATURES) & NET_F_MAC;
    REG(VIRTIO_DRIVER_FEATURES_SEL) = 0;
    REG(VIRTIO_DRIVER_FEATURES) = wanted;
    REG(VIRTIO_DRIVER_FEATURES_SEL) = 1;
    REG(VIRTIO_DRIVER_FEATURES) = VIRTIO_FEATURE_VERSION_1;
    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER | VIRTIO_STATUS_FEATURES_OK;
    if (!(REG(VIRTIO_STATUS) & VIRTIO_STATUS_FEATURES_OK))
        return false;

    if (wanted & NET_F_MAC) {
        for (int i = 0; i < 6; i++)
            mac[i] = REG8(CFG_MAC + i);
    } else {
        /* No address of its own: a fixed "locally administered" one. */
        static const u8 fixed[6] = { 0x02, 0x47, 0x53, 0x4f, 0x53, 0x01 };
        memcpy(mac, fixed, 6);
    }

    REG(VIRTIO_QUEUE_SEL) = 0;
    if (REG(VIRTIO_QUEUE_NUM_MAX) < RX_SIZE)
        return false;
    REG(VIRTIO_QUEUE_SEL) = 1;
    if (REG(VIRTIO_QUEUE_NUM_MAX) < TX_SIZE)
        return false;

    memset(&rx, 0, sizeof(rx));
    memset(&tx, 0, sizeof(tx));
    for (u16 i = 0; i < RX_SIZE; i++) {
        rx.desc[i] = (struct vq_desc){ (u64)rx.buf[i], BUF, VIRTQ_DESC_WRITE, 0 };
        rx_give_back(i);
    }
    for (u16 i = 0; i < TX_SIZE; i++)
        tx.free[tx.free_count++] = i;

    set_queue(0, RX_SIZE, rx.desc, &rx.avail, &rx.used);
    set_queue(1, TX_SIZE, tx.desc, &tx.avail, &tx.used);

    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
                         VIRTIO_STATUS_FEATURES_OK | VIRTIO_STATUS_DRIVER_OK;
    dsb();
    REG(VIRTIO_QUEUE_NOTIFY) = 0;
    return true;
}

bool hal_net_start(void)
{
    for (u64 slot = 0; slot < VIRTIO_MMIO_COUNT; slot++) {
        u64 b = VIRTIO_MMIO_BASE + slot * VIRTIO_MMIO_STRIDE;
        volatile u32 *r = (volatile u32 *)b;
        if (r[VIRTIO_MAGIC_VALUE / 4] != VIRTIO_MAGIC || r[VIRTIO_DEVICE_ID / 4] != VIRTIO_DEVICE_NET)
            continue;
        base = b;
        if (!start_device()) {
            REG(VIRTIO_STATUS) = 0;       /* reset: we won't use it */
            base = 0;
            continue;
        }
        irq = VIRTIO_MMIO_IRQ + (u32)slot;
        hal_irq_enable(irq);
        return true;
    }
    return false;
}

void hal_net_mac(u8 out[6])
{
    memcpy(out, mac, 6);
}

bool hal_net_owns_irq(u32 n)
{
    return base && n == irq;
}

void hal_net_ack(void)
{
    REG(VIRTIO_INTERRUPT_ACK) = REG(VIRTIO_INTERRUPT_STATUS);
    dsb();
}

/* Take back the buffers the card has sent. */
static void tx_reclaim(void)
{
    while (*(volatile u16 *)&tx.used.idx != tx.last_used) {
        u32 id = tx.used.ring[tx.last_used % TX_SIZE].id;
        tx.last_used++;
        if (id < TX_SIZE)
            tx.free[tx.free_count++] = (u16)id;
    }
}

int hal_net_send(const void *frame, u32 bytes)
{
    if (!base || bytes > HAL_NET_FRAME_MAX)
        return -1;
    tx_reclaim();
    if (!tx.free_count)
        return -1;
    u16 i = tx.free[--tx.free_count];
    memset(tx.buf[i], 0, HDR);
    memcpy(tx.buf[i] + HDR, frame, bytes);
    tx.desc[i] = (struct vq_desc){ (u64)tx.buf[i], HDR + bytes, 0, 0 };
    tx.avail.ring[tx.avail.idx % TX_SIZE] = i;
    dsb();
    tx.avail.idx++;
    dsb();
    REG(VIRTIO_QUEUE_NOTIFY) = 1;
    return 0;
}

int hal_net_receive(void *out, u32 room)
{
    if (!base)
        return 0;
    for (;;) {
        if (*(volatile u16 *)&rx.used.idx == rx.last_used)
            return 0;
        struct vq_used_elem u = rx.used.ring[rx.last_used % RX_SIZE];
        rx.last_used++;
        if (u.id >= RX_SIZE)
            continue;
        int n = 0;
        if (u.len > HDR && u.len - HDR <= room && u.len - HDR <= HAL_NET_FRAME_MAX) {
            n = (int)(u.len - HDR);
            memcpy(out, rx.buf[u.id] + HDR, (usize)n);
        }
        rx_give_back((u16)u.id);
        dsb();
        REG(VIRTIO_QUEUE_NOTIFY) = 0;
        if (n)
            return n;                     /* a runt or a giant is skipped */
    }
}
