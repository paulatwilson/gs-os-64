/* ensoniq.h: the Apple IIgs's sound chip, the Ensoniq 5503 DOC
 * ("Digital Oscillator Chip"), as GS/BASIC and GS/Term both need it.
 * GS/BASIC keeps a copy so a program can read it back (has a voice
 * stopped?); GS/Term keeps one per console and makes the sound. Both use
 * this one copy of the rules, so they agree.
 *
 * The chip has 64 KB of its own memory for wave tables, and 32 voices
 * ("oscillators"). Its registers, as a IIgs program sees them through
 * the Sound GLU (49212 to 49215, see gsbasic.c):
 *
 *   $00-$1F  frequency, low byte     $20-$3F  frequency, high byte
 *   $40-$5F  volume (0 to 255)       $60-$7F  the last wave byte read
 *   $80-$9F  wave table start: address bits 8 to 15
 *   $A0-$BF  control: bit 0 stopped, bits 1-2 mode (0 free-run, 1 one
 *            shot, 2 sync, 3 swap), bit 3 interrupt on, bits 4-7 output
 *   $C0-$DF  bits 0-2 resolution, bits 3-5 table size (256 << n bytes)
 *   $E0      interrupt: bit 7 clear if a voice has one, bits 1-5 which
 *   $E1      voices on: (count - 1) * 2
 *
 * Each step, every running voice adds its frequency to a 24-bit counter;
 * the counter's top bits pick a byte of its table. A 0 byte stops the
 * voice. At the end of its table, a free-run voice goes round again and
 * a one-shot one stops; in swap mode, stopping starts its partner (the
 * voice next to it). The chip steps 894,886 times a second, shared by
 * the voices on, plus 2: 26,320 times a second each with all 32 on.
 * These rules follow MAME's es5503.cpp (R. Belmont), written again.
 *
 * Sync mode (2) plays as free-run; the output channels are mixed into one;
 * the chip's 128 KB option isn't kept. The includer gives u8, u32 and
 * memset. */
#ifndef ENSONIQ_H
#define ENSONIQ_H

#define DOC_CLOCK 894886                  /* 7.159 MHz / 8 */

struct doc {
    u8  ram[65536];
    u8  reg[256];
    u32 acc[32];                          /* each voice's counter, 24 bits */
    u8  irq[32];                          /* an interrupt waits */
};

static inline void doc_reset(struct doc *d)
{
    memset(d, 0, sizeof(*d));
    for (int o = 0; o < 32; o++)
        d->reg[0xA0 + o] = 1;             /* all stopped */
    d->reg[0xE1] = 0x3E;                  /* 32 voices, as the IIgs's tools set it */
}

static inline int doc_voices(const struct doc *d) { return (d->reg[0xE1] >> 1 & 31) + 1; }
static inline u32 doc_rate(const struct doc *d) { return DOC_CLOCK / (u32)(doc_voices(d) + 2); }

static inline bool doc_running(const struct doc *d)
{
    for (int o = 0; o < doc_voices(d); o++)
        if (!(d->reg[0xA0 + o] & 1))
            return true;
    return false;
}

/* A voice reached the end of its table (zero: or a 0 byte). */
static inline void doc_end(struct doc *d, int o, bool zero, int shift)
{
    u8 *c = &d->reg[0xA0 + o];
    int mode = *c >> 1 & 3;
    if (mode == 1 || mode == 3 || zero) {
        *c |= 1;
    } else {                              /* free-run: round again */
        u32 size = 0x100u << (d->reg[0xC0 + o] >> 3 & 7);
        u32 at = d->acc[o] >> shift;
        d->acc[o] = (at >= size ? at - size : 0) << shift;
    }
    if (mode == 3 && (*c & 1)) {          /* swap: the partner starts */
        d->reg[0xA0 + (o ^ 1)] &= (u8)~1;
        d->acc[o ^ 1] = 0;
    }
    if (*c & 8)
        d->irq[o] = 1;
}

/* One step of the chip. Returns the voices mixed: each is its wave byte
 * (less 128) times its volume. */
static inline int doc_step(struct doc *d)
{
    static const u32 wave_mask[8] = { 0xff00, 0xfe00, 0xfc00, 0xf800, 0xf000, 0xe000, 0xc000, 0x8000 };
    int sum = 0, n = doc_voices(d);
    for (int o = 0; o < n; o++) {
        u8 c = d->reg[0xA0 + o];
        if (c & 1)
            continue;
        int size = d->reg[0xC0 + o] >> 3 & 7, shift = 9 + (d->reg[0xC0 + o] & 7) - size;
        u32 at = d->acc[o] >> shift, last = (0x100u << size) - 1;
        u32 addr = ((u32)d->reg[0x80 + o] << 8 & wave_mask[size]) + (at & last);
        d->acc[o] = (d->acc[o] + (d->reg[o] | (u32)d->reg[0x20 + o] << 8)) & 0xffffff;
        u8 b = d->ram[addr & 0xffff];
        d->reg[0x60 + o] = b;
        if (!b) {
            doc_end(d, o, true, shift);
            continue;
        }
        sum += ((int)b - 128) * d->reg[0x40 + o];
        if (at >= last)
            doc_end(d, o, false, shift);
    }
    return sum;
}

/* A register written by a program (live) or set when a copy is brought
 * up to date (not live: nothing starts). */
static inline void doc_write(struct doc *d, int r, u8 v, bool live)
{
    r &= 0xff;
    if (r >= 0xA0 && r < 0xC0 && live && !(v & 1) && (d->reg[r] & 1))
        d->acc[r - 0xA0] = 0;             /* starting: from the table's start */
    if ((r >= 0x60 && r < 0x80) || r == 0xE0)
        return;                           /* read only */
    d->reg[r] = v;
}

static inline u8 doc_read(struct doc *d, int r)
{
    r &= 0xff;
    if (r == 0xE0) {
        for (int o = 0; o < doc_voices(d); o++)
            if (d->irq[o]) {
                d->irq[o] = 0;
                return (u8)(0x41 | o << 1);
            }
        return 0xC1;
    }
    return d->reg[r];
}

#endif
