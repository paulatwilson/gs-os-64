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
 * One sound at a time for now. A sound plays to the end even if its
 * program ends (a chime shouldn't be cut off). With no sound card
 * (make run-text), GS_SOUND_PLAY says GS_ERR_NOT_FOUND. */

#include "sound.h"
#include "hal.h"
#include "gs_api.h"
#include "process.h"
#include "pmm.h"
#include "arch.h"
#include "timer.h"
#include "kernel.h"

#define PIECES_A_SECOND 20
#define KEEP_AHEAD      10             /* pieces handed over at once: half a second */

static bool have_card;

/* The sound playing now. Only the timer tick and GS_SOUND_STOP change it
 * once it's started; both do so with interrupts off. */
static struct {
    u8  *samples;                      /* the kernel's copy, NULL when quiet */
    u64  pages;
    u32  bytes;
    u32  piece;                        /* bytes in each piece */
    u32  sent;                         /* bytes handed to the card */
    u32  played;                       /* bytes it has handed back */
    u32  bytes_a_second;
} now_playing;

void sound_start(void)
{
    have_card = hal_sound_find();
    if (have_card)
        kprintf("  " C_GREEN "ok" C_RESET "  Sound: ready\n");
    else
        kprintf("  " C_GREY "--" C_RESET "  Sound: none\n");
}

/* Hand the card more pieces, up to KEEP_AHEAD. Interrupts are off. */
static void feed(void)
{
    while (now_playing.sent < now_playing.bytes && hal_sound_waiting() < KEEP_AHEAD) {
        u32 n = now_playing.bytes - now_playing.sent;
        if (n > now_playing.piece)
            n = now_playing.piece;
        if (hal_sound_queue(now_playing.samples + now_playing.sent, n))
            break;
        now_playing.sent += n;
    }
}

/* Stop and free. Interrupts are off. */
static void finish(void)
{
    hal_sound_stop();
    page_free(now_playing.samples, now_playing.pages);
    now_playing.samples = NULL;
}

/* Every timer tick: collect played pieces, hand over more, and tidy up
 * when the sound has ended. Runs with interrupts off. */
void sound_tick(void)
{
    if (!now_playing.samples)
        return;
    u32 done = hal_sound_done();
    now_playing.played += done * now_playing.piece;
    if (now_playing.played > now_playing.sent)
        now_playing.played = now_playing.sent;   /* the last piece may be short */
    if (now_playing.sent >= now_playing.bytes && hal_sound_waiting() == 0)
        finish();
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
    if (now_playing.samples)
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

    u32 piece = s.rate / PIECES_A_SECOND * frame;
    u64 flags = irq_save();
    if (now_playing.samples) {                   /* someone else got in first */
        irq_restore(flags);
        page_free(copy, pages);
        return GS_ERR_BUSY;
    }
    if (hal_sound_start(s.rate, s.channels, piece)) {
        irq_restore(flags);
        page_free(copy, pages);
        return GS_ERR_IO;
    }
    now_playing.samples = copy;
    now_playing.pages = pages;
    now_playing.bytes = s.bytes;
    now_playing.piece = piece;
    now_playing.sent = now_playing.played = 0;
    now_playing.bytes_a_second = s.rate * frame;
    feed();
    irq_restore(flags);
    return GS_OK;
}

/* How long is still to play, in ms. */
static i64 left(void)
{
    u64 flags = irq_save();
    i64 ms = 0;
    if (now_playing.samples && now_playing.bytes_a_second)
        ms = (i64)((u64)(now_playing.bytes - now_playing.played) * 1000 / now_playing.bytes_a_second);
    if (now_playing.samples && ms == 0)
        ms = 1;                                  /* the last piece is still in the card */
    irq_restore(flags);
    return ms;
}

i64 sound_call(struct process *p, u64 op, u64 arg)
{
    /* Only the system's own programs, as with the screen. A sound server
     * will play everyone else's sounds. */
    if (!p || p->uid != GS_UID_SYSTEM)
        return GS_ERR_DENIED;
    switch (op) {
    case GS_SOUND_PLAY:
        return play(p, arg);
    case GS_SOUND_LEFT:
        return left();
    case GS_SOUND_STOP: {
        u64 flags = irq_save();
        if (now_playing.samples)
            finish();
        irq_restore(flags);
        return GS_OK;
    }
    default:
        return GS_ERR_BAD_CALL;
    }
}
