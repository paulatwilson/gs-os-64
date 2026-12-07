/* QEMU virt board: sound, through virtio-sound.
 *
 * virtio-sound is QEMU's virtual sound card. Like the disk and the
 * screen, it talks over virtio. It has four queues; we use two:
 *
 *   - queue 0, control: set up a stream (how many channels, how many
 *     samples a second), then prepare it, start it, stop it.
 *   - queue 2, play ("TX"): pieces of sound for the card to play. Each
 *     piece is three buffers: which stream it's for, the samples, and a
 *     little answer the card writes once the piece has been played.
 *
 * A "stream" is one way out of the card (QEMU gives stream 0 for
 * playing, stream 1 for recording). A "period" is how much sound the
 * card is handed at a time; we send one period per piece.
 *
 * The card hands a piece back only when it has played it, so counting
 * the pieces handed back tells us how far the sound has got. The kernel
 * asks (hal_sound_done) on every timer tick and keeps the card fed.
 *
 * Samples are 16-bit, signed, little-endian (the WAV standard), mono or
 * stereo. The protocol is in the virtio specification (version 1.2),
 * section 5.14, "Sound Device". */

#include "hal.h"
#include "board.h"
#include "virtio_mmio.h"
#include "arch.h"
#include "kernel.h"

#define VIRTIO_DEVICE_SOUND 25

/* Control requests and answers */
#define R_PCM_INFO       0x0100
#define R_PCM_SET_PARAMS 0x0101
#define R_PCM_PREPARE    0x0102
#define R_PCM_RELEASE    0x0103
#define R_PCM_START      0x0104
#define R_PCM_STOP       0x0105
#define S_OK             0x8000

#define DIRECTION_OUTPUT 0
#define FORMAT_S16       5
#define RATE_UNKNOWN     0xff

struct pcm_info {
    u32 hda_fn_nid;
    u32 features;
    u64 formats;          /* 1 << FORMAT_... */
    u64 rates;            /* 1 << the rate's number below */
    u8  direction, channels_min, channels_max, padding[5];
};

/* The rates virtio-sound knows, in its order. */
_Static_assert(sizeof(struct pcm_info) == 32, "virtio_snd_pcm_info is 32 bytes");

static const u32 rate_list[] = {
    5512, 8000, 11025, 16000, 22050, 32000, 44100, 48000,
    64000, 88200, 96000, 176400, 192000, 384000,
};

/* ---- The queues ---- */

struct vq_desc  { u64 addr; u32 len; u16 flags; u16 next; };
struct vq_used_elem { u32 id; u32 len; };

/* Control: two descriptors per request (the request, then the answer). */
#define CQ 4
static struct vq_desc c_desc[CQ] __attribute__((aligned(16)));
static struct { u16 flags; u16 idx; u16 ring[CQ]; u16 used_event; } c_avail __attribute__((aligned(16)));
static struct { u16 flags; u16 idx; struct vq_used_elem ring[CQ]; u16 avail_event; } c_used __attribute__((aligned(16)));
static u16 c_last;
static bool c_waiting;                 /* a request the card hasn't answered yet */

/* How long the card may take to answer. Setting a stream up opens the
 * Mac's sound output (Core Audio), which can take a good while,
 * especially at start-up. The old limit was a count of spins, a few
 * hundredths of a second on the M1 (hvf), so a slow answer was given up
 * on, and every request after it then read the answer before its own:
 * no sound for the rest of the session (Paul, 7 Dec 2026). */
#define CONTROL_SECONDS 3

static union {
    struct { u32 code; } hdr;
    struct { u32 code, start_id, count, size; } query;
    struct { u32 code, stream_id; } pcm;
    struct { u32 code, stream_id, buffer_bytes, period_bytes, features;
             u8 channels, format, rate, padding; } params;
} req __attribute__((aligned(16)));

/* The answer: a 4-byte status, then (for PCM_INFO) the streams' details
 * straight after it, 4 bytes in. That isn't where a C struct would put
 * them (it would line the 8-byte numbers up on 8), so the answer is kept
 * as bytes and each stream's details are copied out. */
#define MAX_STREAMS 16
static union {
    u32 status;
    u8  bytes[4 + MAX_STREAMS * sizeof(struct pcm_info)];
} ans __attribute__((aligned(16)));

/* Play: three descriptors per piece, PIECES pieces at most in the card. */
#define PQ 64
#define PIECES 16
static struct vq_desc p_desc[PQ] __attribute__((aligned(16)));
static struct { u16 flags; u16 idx; u16 ring[PQ]; u16 used_event; } p_avail __attribute__((aligned(16)));
static struct { u16 flags; u16 idx; struct vq_used_elem ring[PQ]; u16 avail_event; } p_used __attribute__((aligned(16)));
static u16 p_last;
static u32 stream_header __attribute__((aligned(16)));          /* which stream: read by the card */
static struct { u32 status, latency; } p_status[PIECES] __attribute__((aligned(16)));
static bool piece_busy[PIECES];
static u32 in_card;                    /* pieces handed over and not yet back */

static u64 base;
static bool ready, playing;
static u32 stream = 0xffffffff;        /* the stream we play on */
static u64 rates;                      /* the rates the stream can play */
static u32 channels_max = 2;

#define REG(off) (*(volatile u32 *)(base + (off)))

/* Wait for the card's answer to the request on the control queue, timed
 * by the CPU's own counter (it runs with interrupts off). */
static bool control_answered(void)
{
    u64 freq = read_sysreg(cntfrq_el0);
    u64 start = read_sysreg(cntpct_el0);
    while (*(volatile u16 *)&c_used.idx == c_last)
        if (read_sysreg(cntpct_el0) - start > CONTROL_SECONDS * freq)
            return false;
    c_last++;
    dsb();
    return true;
}

/* Send `req` (len bytes) on the control queue and wait for the answer.
 * Returns the card's status (S_OK), or 0 if it never answered. A late
 * answer is collected before the next request is sent, so requests and
 * answers never get out of step, and `req` and `ans` aren't reused while
 * the card may still read or write them. */
static u32 control(u32 len, u32 answer_len)
{
    u64 flags = irq_save();
    if (c_waiting) {
        if (!control_answered()) {
            irq_restore(flags);
            return 0;                  /* still nothing: don't send another */
        }
        c_waiting = false;
    }
    ans.status = 0;
    c_desc[0] = (struct vq_desc){ (u64)&req, len, VIRTQ_DESC_NEXT, 1 };
    c_desc[1] = (struct vq_desc){ (u64)&ans, answer_len, VIRTQ_DESC_WRITE, 0 };
    c_avail.ring[c_avail.idx % CQ] = 0;
    dsb();
    c_avail.idx++;
    dsb();
    REG(VIRTIO_QUEUE_NOTIFY) = 0;
    if (!control_answered()) {
        c_waiting = true;
        irq_restore(flags);
        return 0;
    }
    u32 status = *(volatile u32 *)&ans.status;
    irq_restore(flags);
    return status;
}

static bool set_queue(u32 n, u32 size, void *d, void *a, void *u)
{
    REG(VIRTIO_QUEUE_SEL) = n;
    if (REG(VIRTIO_QUEUE_NUM_MAX) < size)
        return false;
    REG(VIRTIO_QUEUE_NUM) = size;
    REG(VIRTIO_QUEUE_DESC_LOW)   = (u32)(u64)d;
    REG(VIRTIO_QUEUE_DESC_HIGH)  = (u32)((u64)d >> 32);
    REG(VIRTIO_QUEUE_AVAIL_LOW)  = (u32)(u64)a;
    REG(VIRTIO_QUEUE_AVAIL_HIGH) = (u32)((u64)a >> 32);
    REG(VIRTIO_QUEUE_USED_LOW)   = (u32)(u64)u;
    REG(VIRTIO_QUEUE_USED_HIGH)  = (u32)((u64)u >> 32);
    REG(VIRTIO_QUEUE_READY) = 1;
    return true;
}

/* Find the card, bring it up, and choose a stream that can play 16-bit
 * sound. Returns false if there's no card or it can't. */
bool hal_sound_find(void)
{
    if (ready)
        return true;
    base = 0;
    for (u64 i = 0; i < VIRTIO_MMIO_COUNT; i++) {
        u64 b = VIRTIO_MMIO_BASE + i * VIRTIO_MMIO_STRIDE;
        volatile u32 *r = (volatile u32 *)b;
        if (r[VIRTIO_MAGIC_VALUE / 4] == VIRTIO_MAGIC &&
            r[VIRTIO_DEVICE_ID / 4] == VIRTIO_DEVICE_SOUND) {
            base = b;
            break;
        }
    }
    if (!base || REG(VIRTIO_VERSION) != 2)
        return false;                  /* no sound card (make run-text) */

    /* The standard handshake, asking for no extra features. */
    REG(VIRTIO_STATUS) = 0;
    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK;
    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER;
    REG(VIRTIO_DEVICE_FEATURES_SEL) = 1;
    if (!(REG(VIRTIO_DEVICE_FEATURES) & VIRTIO_FEATURE_VERSION_1))
        return false;
    REG(VIRTIO_DRIVER_FEATURES_SEL) = 0;
    REG(VIRTIO_DRIVER_FEATURES) = 0;
    REG(VIRTIO_DRIVER_FEATURES_SEL) = 1;
    REG(VIRTIO_DRIVER_FEATURES) = VIRTIO_FEATURE_VERSION_1;
    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER | VIRTIO_STATUS_FEATURES_OK;
    if (!(REG(VIRTIO_STATUS) & VIRTIO_STATUS_FEATURES_OK))
        return false;

    /* Queues 0 (control) and 2 (play). Events (1) and recording (3)
     * aren't needed to play. */
    if (!set_queue(0, CQ, c_desc, &c_avail, &c_used) || !set_queue(2, PQ, p_desc, &p_avail, &p_used))
        return false;
    c_last = p_last = 0;
    REG(VIRTIO_STATUS) = VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
                         VIRTIO_STATUS_FEATURES_OK | VIRTIO_STATUS_DRIVER_OK;

    /* Which streams are there? Pick the first that plays 16-bit sound. */
    u32 streams = REG(VIRTIO_CONFIG + 4);
    if (streams > MAX_STREAMS)
        streams = MAX_STREAMS;
    if (!streams)
        return false;
    memset(&req, 0, sizeof(req));
    req.query.code = R_PCM_INFO;
    req.query.start_id = 0;
    req.query.count = streams;
    req.query.size = sizeof(struct pcm_info);
    u32 status = control(sizeof(req.query), 4 + streams * sizeof(struct pcm_info));
    if (status != S_OK) {
        kprintf("  sound card: %s when asked for its streams\n", status ? "refused" : "no answer");
        return false;
    }
    for (u32 i = 0; i < streams; i++) {
        struct pcm_info info;
        memcpy(&info, ans.bytes + 4 + i * sizeof(struct pcm_info), sizeof(info));
        struct pcm_info *s = &info;
        if (s->direction == DIRECTION_OUTPUT && (s->formats & (1ull << FORMAT_S16))) {
            stream = i;
            rates = s->rates;
            channels_max = s->channels_max;
            break;
        }
    }
    if (stream == 0xffffffff)
        return false;
    stream_header = stream;
    ready = true;
    return true;
}

static u32 rate_number(u32 rate)
{
    for (u32 i = 0; i < sizeof(rate_list) / sizeof(rate_list[0]); i++)
        if (rate_list[i] == rate && (rates & (1ull << i)))
            return i;
    return RATE_UNKNOWN;
}

/* Can the card play this? */
bool hal_sound_can(u32 rate, u32 channels)
{
    return ready && rate_number(rate) != RATE_UNKNOWN && channels >= 1 && channels <= channels_max;
}

static u32 pcm_request(u32 code)
{
    memset(&req, 0, sizeof(req));
    req.pcm.code = code;
    req.pcm.stream_id = stream;
    return control(sizeof(req.pcm), 4);
}

/* Say which step the card refused, and how: no answer, or its status. */
static void start_failed(const char *step, u32 status)
{
    if (status)
        kprintf("  sound card: couldn't %s the stream (status %x)\n", step, status);
    else
        kprintf("  sound card: no answer to \"%s the stream\" in %d s\n", step, CONTROL_SECONDS);
}

/* Set the stream up and start it. `piece` is the size of each piece the
 * kernel will hand over (one period). Returns 0, or -1. */
int hal_sound_start(u32 rate, u32 channels, u32 piece)
{
    if (!hal_sound_can(rate, channels) || !piece)
        return -1;
    if (playing)
        hal_sound_stop();
    memset(&req, 0, sizeof(req));
    req.params.code = R_PCM_SET_PARAMS;
    req.params.stream_id = stream;
    req.params.period_bytes = piece;
    req.params.buffer_bytes = piece * PIECES;     /* a whole number of periods */
    req.params.channels = (u8)channels;
    req.params.format = FORMAT_S16;
    req.params.rate = (u8)rate_number(rate);
    u32 status = control(sizeof(req.params), 4);
    if (status != S_OK) {
        start_failed("set up", status);
        return -1;
    }
    if ((status = pcm_request(R_PCM_PREPARE)) != S_OK) {
        start_failed("prepare", status);
        return -1;
    }
    if ((status = pcm_request(R_PCM_START)) != S_OK) {
        start_failed("start", status);
        pcm_request(R_PCM_RELEASE);
        return -1;
    }
    p_last = *(volatile u16 *)&p_used.idx;     /* anything from before is old */
    in_card = 0;
    for (int i = 0; i < PIECES; i++)
        piece_busy[i] = false;
    playing = true;
    return 0;
}

/* Hand the card a piece of sound (in memory the card can read: the
 * kernel's map is 1:1). The memory must stay put until the piece comes
 * back. Returns 0, or -1 if the card has as many as it can hold. */
int hal_sound_queue(const void *samples, u32 bytes)
{
    if (!playing || !bytes)
        return -1;
    u64 flags = irq_save();
    int slot = -1;
    for (int i = 0; i < PIECES; i++)
        if (!piece_busy[i]) {
            slot = i;
            break;
        }
    if (slot < 0) {
        irq_restore(flags);
        return -1;
    }
    piece_busy[slot] = true;
    in_card++;
    u16 d = (u16)(slot * 3);
    p_status[slot].status = 0;
    p_desc[d]     = (struct vq_desc){ (u64)&stream_header, 4, VIRTQ_DESC_NEXT, (u16)(d + 1) };
    p_desc[d + 1] = (struct vq_desc){ (u64)samples, bytes, VIRTQ_DESC_NEXT, (u16)(d + 2) };
    p_desc[d + 2] = (struct vq_desc){ (u64)&p_status[slot], sizeof(p_status[0]), VIRTQ_DESC_WRITE, 0 };
    p_avail.ring[p_avail.idx % PQ] = d;
    dsb();
    p_avail.idx++;
    dsb();
    REG(VIRTIO_QUEUE_NOTIFY) = 2;
    irq_restore(flags);
    return 0;
}

/* How many pieces has the card played since we last asked? */
u32 hal_sound_done(void)
{
    if (!playing)
        return 0;
    u64 flags = irq_save();
    u32 n = 0;
    while (*(volatile u16 *)&p_used.idx != p_last) {
        u32 d = p_used.ring[p_last % PQ].id;
        p_last++;
        if (d % 3 == 0 && d / 3 < PIECES && piece_busy[d / 3]) {
            piece_busy[d / 3] = false;
            in_card--;
            n++;
        }
    }
    REG(VIRTIO_INTERRUPT_ACK) = REG(VIRTIO_INTERRUPT_STATUS);
    irq_restore(flags);
    return n;
}

/* How many pieces the card is still holding. */
u32 hal_sound_waiting(void)
{
    return in_card;
}

/* Stop at once: the card hands back whatever it holds, unplayed. */
void hal_sound_stop(void)
{
    if (!playing)
        return;
    pcm_request(R_PCM_STOP);
    pcm_request(R_PCM_RELEASE);
    hal_sound_done();                  /* collect what it handed back */
    playing = false;
}
