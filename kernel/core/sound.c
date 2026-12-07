/* GS/OS 64 sound: the kernel's side.
 *
 * Like the screen, the kernel makes no sounds of its own: it keeps the
 * mechanism, and programs decide what to play.
 *
 *   - At start-up it asks the hardware layer for a sound card.
 *   - A system program asks to play a sound (GS_SOUND_PLAY): System/
 *     bootscreen's chime now, a sound server that mixes everyone's
 *     sounds later. The kernel copies the samples into memory of its own
 *     and returns at once, so the program carries on (bootscreen keeps
 *     its cursor flashing while the chime rings).
 *   - The sound is cut into pieces (a twentieth of a second each). On
 *     every timer tick (100 a second) the kernel collects the pieces the
 *     card has played and hands it more, keeping it about half a second
 *     ahead, so it never runs dry.
 *   - When the last piece has played, the stream is stopped and the
 *     memory freed. GS_SOUND_LEFT says how much is still to play, so
 *     bootscreen can wait for the chime to finish before fading.
 *
 * One sound at a time. A sound plays to the end even if its program
 * ends (a chime shouldn't be cut off). With no sound card (make
 * run-text), GS_SOUND_PLAY says GS_ERR_NOT_FOUND.
 *
 * Streaming (GS_SOUND_MORE in struct gs_sound's flags): a program that
 * makes its sound a bit at a time (GS/Term for GS/BASIC, a sound server
 * later) hands each bit over with the flag. If nothing is playing it
 * starts as usual. If its own sound is playing, at the same rate and
 * channels, the bit is kept as another part and follows on with no gap:
 * the card isn't stopped between parts. Other programs still get
 * GS_ERR_BUSY; a different rate or channels gets GS_ERR_BAD_FORMAT. To
 * bound the kernel's memory, at most PARTS parts are kept, and a bit is
 * refused (GS_ERR_BUSY, try again a little later) while more than
 * MORE_SECONDS are still to play. GS_SOUND_LEFT counts every part;
 * GS_SOUND_STOP drops them all.
 *
 * The card stays open (Paul, 7 Dec 2026). It's started at start-up, at
 * Music Shop's rate, and is not stopped when a sound ends: with nothing
 * to play it just plays silence. Closing it after every sound let
 * Bluetooth headphones (AirPods) go to sleep, so the next sound was lost,
 * or half lost, while they woke: the chime some boots and not others,
 * and games' short effects nearly always. Now the Mac's output is woken
 * once, while the kernel starts, and stays awake. Only a sound at another
 * rate or channel count, or GS_SOUND_STOP, sets the card up again. */

#include "sound.h"
#include "hal.h"
#include "gs_api.h"
#include "process.h"
#include "pmm.h"
#include "arch.h"
#include "timer.h"
#include "kernel.h"
#include "sched.h"

#define PIECES_A_SECOND 20
#define KEEP_AHEAD      10             /* pieces handed over at once: half a second */
#define PARTS           8              /* sounds (parts) waiting, the playing one included */
#define MORE_SECONDS    2              /* GS_SOUND_MORE is refused while more than this waits */
#define IN_CARD         16             /* at least the most pieces the card holds */
#define OPEN_RATE       48000          /* the card is opened at start-up as Music Shop plays: */
#define OPEN_CHANNELS   2              /* 48,000 a second, stereo (musicshop.c) */

static bool have_card;
static bool card_open;                 /* started, at open_rate and open_channels */
static u32  open_rate, open_channels;

/* Set the card up for this rate and channel count and start it, unless
 * it's already going that way. 0, or -1. */
static int card_ready(u32 rate, u32 channels)
{
    if (card_open && open_rate == rate && open_channels == channels)
        return 0;
    card_open = false;
    if (hal_sound_start(rate, channels, rate / PIECES_A_SECOND * 2 * channels))
        return -1;
    card_open = true;
    open_rate = rate;
    open_channels = channels;
    return 0;
}

/* One sound handed to GS_SOUND_PLAY: the kernel's copy of its samples. */
struct part {
    u8  *samples;
    u64  pages;
    u32  bytes;
    u32  sent;                         /* bytes handed to the card */
};

/* The sound playing now: parts in a ring, played one after another
 * with no gap. Only the timer tick, GS_SOUND_STOP and GS_SOUND_PLAY
 * change it, all with interrupts off. */
static struct {
    struct part part[PARTS];
    u32  first, count;                 /* count 0: quiet */
    u32  sending;                      /* parts (from first) fully handed to the card */
    u32  piece;                        /* bytes in each piece */
    u32  rate, channels;
    u32  bytes_a_second;
    u64  left;                         /* bytes not yet played, all parts */
    int  owner;                        /* task that started it: only it may add */
    struct { u32 bytes; bool ends_part; } card[IN_CARD];   /* pieces in the card, oldest first */
    u32  card_first, card_count;
} now_playing;

void sound_start(void)
{
    have_card = hal_sound_find();
    if (have_card && card_ready(OPEN_RATE, OPEN_CHANNELS))
        kprintf("  " C_YELLOW "!!" C_RESET "  Sound: the card wouldn't start; it will be tried again at the first sound\n");
    if (have_card)
        kprintf("  " C_GREEN "ok" C_RESET "  Sound: ready\n");
    else
        kprintf("  " C_GREY "--" C_RESET "  Sound: none\n");
}

static struct part *part_at(u32 i) { return &now_playing.part[(now_playing.first + i) % PARTS]; }

/* Hand the card more pieces, up to KEEP_AHEAD. Interrupts are off. */
static void feed(void)
{
    while (now_playing.sending < now_playing.count && hal_sound_waiting() < KEEP_AHEAD &&
           now_playing.card_count < IN_CARD) {
        struct part *pt = part_at(now_playing.sending);
        u32 n = pt->bytes - pt->sent;
        if (n > now_playing.piece)
            n = now_playing.piece;
        if (hal_sound_queue(pt->samples + pt->sent, n))
            break;
        pt->sent += n;
        bool ends = pt->sent == pt->bytes;
        u32 c = (now_playing.card_first + now_playing.card_count++) % IN_CARD;
        now_playing.card[c].bytes = n;
        now_playing.card[c].ends_part = ends;
        if (ends)
            now_playing.sending++;
    }
}

/* Free the oldest part. Interrupts are off. */
static void drop_first(void)
{
    struct part *pt = part_at(0);
    page_free(pt->samples, pt->pages);
    pt->samples = NULL;
    now_playing.first = (now_playing.first + 1) % PARTS;
    now_playing.count--;
    if (now_playing.sending)
        now_playing.sending--;
}

/* Free everything. With close_card the card is stopped too (GS_SOUND_STOP);
 * otherwise it's left going, playing silence. Interrupts are off. */
static void finish(bool close_card)
{
    if (close_card) {
        hal_sound_stop();
        card_open = false;
    }
    while (now_playing.count)
        drop_first();
    now_playing.left = 0;
    now_playing.card_count = 0;
}

/* Every timer tick: collect played pieces, free parts that have played,
 * hand over more, and stop the card when the last part has ended. Runs
 * with interrupts off. */
void sound_tick(void)
{
    if (!now_playing.count)
        return;
    for (u32 done = hal_sound_done(); done && now_playing.card_count; done--) {
        u32 c = now_playing.card_first;
        now_playing.card_first = (c + 1) % IN_CARD;
        now_playing.card_count--;
        u32 n = now_playing.card[c].bytes;
        now_playing.left -= n < now_playing.left ? n : now_playing.left;
        if (now_playing.card[c].ends_part)
            drop_first();
    }
    if (now_playing.sending >= now_playing.count && hal_sound_waiting() == 0)
        finish(false);                           /* all played (or the count went astray) */
    else
        feed();
}

static i64 play(struct process *p, u64 sound_u)
{
    struct gs_sound s;
    if (copy_from_user(p, &s, sound_u, sizeof(s)))
        return GS_ERR_BAD_ADDRESS;
    if (!have_card)
        return GS_ERR_NOT_FOUND;
    if (s.channels < 1 || s.channels > 2 || !hal_sound_can(s.rate, s.channels))
        return GS_ERR_BAD_FORMAT;
    u32 frame = 2 * s.channels;                  /* bytes per moment: 16 bits a channel */
    if (s.bytes > GS_SOUND_MAX)
        return GS_ERR_TOO_BIG;
    s.bytes -= s.bytes % frame;                  /* whole moments only */
    if (!s.bytes)
        return GS_OK;                            /* nothing to play */
    bool more = s.flags & GS_SOUND_MORE;
    struct task *me = task_current();
    int my_id = me ? me->id : -1;

    /* Say no early, before copying, where we can. Checked again below. */
    if (now_playing.count && !more)
        return GS_ERR_BUSY;

    /* Copy the samples while the old sound (if any) is left alone. */
    u64 pages = (s.bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    u8 *copy = page_alloc(pages);
    if (!copy)
        return GS_ERR_NO_MEMORY;
    if (copy_from_user(p, copy, (u64)s.samples, s.bytes)) {
        page_free(copy, pages);
        return GS_ERR_BAD_ADDRESS;
    }

    i64 r = GS_OK;
    u64 flags = irq_save();
    if (now_playing.count) {
        /* Something's playing: add to its end, or say no. */
        if (!more || my_id != now_playing.owner)
            r = GS_ERR_BUSY;
        else if (s.rate != now_playing.rate || s.channels != now_playing.channels)
            r = GS_ERR_BAD_FORMAT;
        else if (now_playing.count >= PARTS ||
                 now_playing.left > (u64)MORE_SECONDS * now_playing.bytes_a_second)
            r = GS_ERR_BUSY;                     /* enough waits: try again a little later */
    } else {
        u32 piece = s.rate / PIECES_A_SECOND * frame;
        if (card_ready(s.rate, s.channels))
            r = GS_ERR_IO;
        else {
            now_playing.first = now_playing.sending = 0;
            now_playing.card_first = now_playing.card_count = 0;
            now_playing.left = 0;
            now_playing.piece = piece;
            now_playing.rate = s.rate;
            now_playing.channels = s.channels;
            now_playing.bytes_a_second = s.rate * frame;
            now_playing.owner = my_id;
        }
    }
    if (r != GS_OK) {
        irq_restore(flags);
        page_free(copy, pages);
        return r;
    }
    struct part *pt = part_at(now_playing.count++);
    pt->samples = copy;
    pt->pages = pages;
    pt->bytes = s.bytes;
    pt->sent = 0;
    now_playing.left += s.bytes;
    feed();
    irq_restore(flags);
    return GS_OK;
}

/* How long is still to play, in ms: every part. */
static i64 left(void)
{
    u64 flags = irq_save();
    i64 ms = 0;
    if (now_playing.count && now_playing.bytes_a_second)
        ms = (i64)(now_playing.left * 1000 / now_playing.bytes_a_second);
    if (now_playing.count && ms == 0)
        ms = 1;                                  /* the last piece is still in the card */
    irq_restore(flags);
    return ms;
}

i64 sound_call(struct process *p, u64 op, u64 arg)
{
    /* Only the system's own programs, as with the screen. A sound server
     * will play everyone else's sounds. */
    if (!p || !is_system(p))
        return GS_ERR_DENIED;
    switch (op) {
    case GS_SOUND_PLAY:
        return play(p, arg);
    case GS_SOUND_LEFT:
        return left();
    case GS_SOUND_STOP: {
        u64 flags = irq_save();
        if (now_playing.count || card_open)
            finish(true);                        /* the card too: what it holds is dropped */
        irq_restore(flags);
        return GS_OK;
    }
    default:
        return GS_ERR_BAD_CALL;
    }
}
