/* GS/OS 64 network card: the kernel's side.
 *
 * Like the keyboard, the screen and sound, the kernel keeps only the
 * mechanism (Paul's choice, 8 Dec 2026, the Minix and QNX way):
 *
 *   - At start-up it asks the hardware layer for a network card and
 *     starts its interrupt.
 *   - One system program at a time opens the card (GS_NET_OPEN):
 *     netserver. It sends frames and collects the ones that came, and
 *     gives the card a bell to ring when frames come. TCP/IP, addresses
 *     and everyone else's connections are netserver's business.
 *   - Frames wait in the card's own receive queue until collected. While
 *     nobody has the card open they're collected here and dropped, so
 *     netserver starts with nothing stale.
 *
 * Anyone may ask GS_NET_INFO: the address and the counts, for the
 * Activity tab. */

#include "net.h"
#include "hal.h"
#include "gs_api.h"
#include "process.h"
#include "sched.h"
#include "arch.h"
#include "kernel.h"

static bool found;
static int owner;                      /* task id of the program using it, 0 if none */
static u32 bell;                       /* the owner's bell for new frames, 0 if none */
static struct gs_net_info counts;      /* frames, bytes and drops (mac, mtu and owner filled when asked) */

/* Only the owner uses these, one call at a time. */
static u8 frame_in[GS_NET_FRAME_MAX];
static u8 frame_out[GS_NET_FRAME_MAX];

void net_start(void)
{
    found = hal_net_start();
    if (!found) {
        kprintf("  " C_GREY "--" C_RESET "  Network card: none\n");
        return;
    }
    u8 m[6];
    hal_net_mac(m);
    kprintf("  " C_GREEN "ok" C_RESET "  Network card: %02x:%02x:%02x:%02x:%02x:%02x\n",
            m[0], m[1], m[2], m[3], m[4], m[5]);
}

bool net_interrupt(u32 irq)
{
    if (!found || !hal_net_owns_irq(irq))
        return false;
    hal_net_ack();
    if (owner) {
        if (bell)
            task_ring(owner, bell);
    } else {
        while (hal_net_receive(frame_in, sizeof(frame_in)) > 0)
            counts.dropped++;
    }
    return true;
}

static int fill_info(struct process *p, u64 to)
{
    struct gs_net_info info;
    u64 flags = irq_save();
    info = counts;
    info.owner = (u32)owner;
    irq_restore(flags);
    hal_net_mac(info.mac);
    info.mtu = 1500;
    return copy_to_user(p, to, &info, sizeof(info));
}

i64 net_call(struct process *p, u64 op, u64 a1, u64 a2)
{
    if (!found)
        return GS_ERR_NOT_FOUND;
    if (op == GS_NET_INFO)
        return fill_info(p, a1);

    /* The rest only for the system's own programs: everyone else gets
     * their connections from netserver. */
    if (!p || !is_system(p))
        return GS_ERR_DENIED;
    int me = task_current()->id;

    switch (op) {
    case GS_NET_OPEN: {
        u64 flags = irq_save();
        if (owner && owner != me) {
            irq_restore(flags);
            return GS_ERR_BUSY;
        }
        if (!owner) {                  /* start afresh: nothing from before */
            while (hal_net_receive(frame_in, sizeof(frame_in)) > 0)
                counts.dropped++;
            owner = me;
            bell = 0;
        }
        irq_restore(flags);
        return a1 ? fill_info(p, a1) : GS_OK;
    }
    case GS_NET_CLOSE:
        net_release_for(me);
        return GS_OK;
    case GS_NET_BELL:
        if (owner != me)
            return GS_ERR_DENIED;
        if ((i64)a1 < -1 || (i64)a1 > 31)
            return GS_ERR_BAD_CALL;
        bell = (i64)a1 < 0 ? 0 : GS_BELL(a1);
        return GS_OK;
    case GS_NET_SEND: {
        if (owner != me)
            return GS_ERR_DENIED;
        if (a2 < 14 || a2 > GS_NET_FRAME_MAX)
            return GS_ERR_BAD_CALL;
        if (copy_from_user(p, frame_out, a1, a2))
            return GS_ERR_BAD_ADDRESS;
        u64 flags = irq_save();
        int r = hal_net_send(frame_out, (u32)a2);
        if (!r) {
            counts.frames_out++;
            counts.bytes_out += a2;
        }
        irq_restore(flags);
        return r ? GS_ERR_BUSY : GS_OK;
    }
    case GS_NET_RECEIVE: {
        if (owner != me)
            return GS_ERR_DENIED;
        if (a2 < GS_NET_FRAME_MAX)
            return GS_ERR_TOO_BIG;
        if (!user_range_ok(p, a1, GS_NET_FRAME_MAX, true))
            return GS_ERR_BAD_ADDRESS;
        u64 flags = irq_save();
        int n = hal_net_receive(frame_in, sizeof(frame_in));
        if (n > 0) {
            counts.frames_in++;
            counts.bytes_in += (u64)n;
        }
        irq_restore(flags);
        if (n > 0 && copy_to_user(p, a1, frame_in, (u64)n))
            return GS_ERR_BAD_ADDRESS;
        return n;
    }
    default:
        return GS_ERR_BAD_CALL;
    }
}

void net_release_for(int task_id)
{
    u64 flags = irq_save();
    if (owner == task_id) {
        owner = 0;
        bell = 0;
    }
    irq_restore(flags);
}
