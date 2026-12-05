/* Ink's font checker: makes sure a TrueType file is safe to read before
 * stb_truetype sees it.
 *
 * Why: stb_truetype trusts the file. Its own header says "NO SECURITY
 * GUARANTEE -- DO NOT USE THIS ON UNTRUSTED FONT FILES": it follows the
 * offsets and counts inside the file without checking they stay inside
 * it, so a damaged or crafted font could make it read past the end, or
 * go round in circles. Fonts can come from anywhere, so every font is
 * checked here first (Paul's choice), and one that fails is refused with
 * a reason.
 *
 * What's checked is everything stb_truetype reads for the calls Ink makes
 * (opening the font, finding a letter, its widths and its outline):
 *
 *   - the table list, and that every table lies inside the file
 *   - head, hhea, maxp: sizes, and the numbers stb takes from them
 *   - hmtx: long enough for every letter
 *   - loca and glyf: every letter's place lies inside glyf, in order;
 *     every simple outline's contours, flags and points fit inside its
 *     own space; every compound letter's parts fit, name real letters,
 *     and never include themselves (stb would go round for ever)
 *   - cmap: each character map stb might choose, with every count, every
 *     search number and every place it points to inside the map
 *
 * Not used, so not checked: kerning (kern, GPOS), which Ink doesn't ask
 * stb for yet. Refused for now: PostScript outlines (CFF, "OTTO" files)
 * and font collections (.ttc), which Ink doesn't read yet.
 *
 * The checker reads the file's numbers itself, one careful step at a
 * time, and shares nothing with stb_truetype. */

#include "ink_font.h"

#define TAG(a, b, c, d) ((u32)(a) << 24 | (u32)(b) << 16 | (u32)(c) << 8 | (u32)(d))

struct span { u64 at, len; bool found; };

struct check {
    const u8 *d;
    u64 n;
    struct span head, hhea, hmtx, maxp, cmap, loca, glyf;
    u32 glyphs;
    int long_loca;
};

/* Is [at, at + len) inside [0, limit)? Safe from overflow. */
static bool fits(u64 at, u64 len, u64 limit)
{
    return at <= limit && len <= limit - at;
}

static u32 rd16(const u8 *d, u64 at) { return (u32)d[at] << 8 | d[at + 1]; }
static i64 s16(const u8 *d, u64 at) { return (i64)(short)rd16(d, at); }
static u32 rd32(const u8 *d, u64 at) { return (u32)d[at] << 24 | (u32)d[at + 1] << 16 | (u32)d[at + 2] << 8 | d[at + 3]; }

/* ---- Tables ---- */

static const char *tables(struct check *c)
{
    if (c->n < 12)
        return "is too short to be a font";
    u32 version = rd32(c->d, 0);
    if (version == TAG('O', 'T', 'T', 'O'))
        return "has PostScript (CFF) outlines, which Ink can't read yet";
    if (version == TAG('t', 't', 'c', 'f'))
        return "is a font collection, which Ink can't read yet";
    if (version != 0x00010000 && version != TAG('t', 'r', 'u', 'e'))
        return "isn't a TrueType font";

    u32 count = rd16(c->d, 4);
    if (!fits(12, (u64)count * 16, c->n))
        return "has a table list that runs past the end";
    for (u32 i = 0; i < count; i++) {
        u64 rec = 12 + (u64)i * 16;
        u32 tag = rd32(c->d, rec);
        u64 at = rd32(c->d, rec + 8), len = rd32(c->d, rec + 12);
        struct span *s = NULL;
        switch (tag) {
        case TAG('h', 'e', 'a', 'd'): s = &c->head; break;
        case TAG('h', 'h', 'e', 'a'): s = &c->hhea; break;
        case TAG('h', 'm', 't', 'x'): s = &c->hmtx; break;
        case TAG('m', 'a', 'x', 'p'): s = &c->maxp; break;
        case TAG('c', 'm', 'a', 'p'): s = &c->cmap; break;
        case TAG('l', 'o', 'c', 'a'): s = &c->loca; break;
        case TAG('g', 'l', 'y', 'f'): s = &c->glyf; break;
        }
        /* stb uses the first of each it finds, so check every table any
         * part of stb might look at, and remember the first. */
        if (!fits(at, len, c->n))
            return "has a table that runs past the end";
        if (s && !s->found)
            *s = (struct span){ at, len, true };
    }
    if (!c->head.found || !c->hhea.found || !c->hmtx.found || !c->maxp.found ||
        !c->cmap.found || !c->loca.found || !c->glyf.found)
        return "is missing a table every TrueType font needs";
    if (c->head.len < 54 || c->hhea.len < 36 || c->maxp.len < 6 || c->cmap.len < 4)
        return "has a table that's too short";

    const u8 *d = c->d;
    if (rd32(d, c->head.at + 12) != 0x5F0F3CF5)
        return "has a damaged head table";
    u32 em = rd16(d, c->head.at + 18);
    if (em < 16 || em > 16384)
        return "has an impossible em size";
    u32 loca_format = rd16(d, c->head.at + 50);
    if (loca_format > 1)
        return "has an unknown loca format";
    c->long_loca = (int)loca_format;
    c->glyphs = rd16(d, c->maxp.at + 4);
    if (c->glyphs == 0)
        return "has no letters";
    return NULL;
}

/* ---- Widths ---- */

static const char *widths(struct check *c)
{
    u32 long_metrics = rd16(c->d, c->hhea.at + 34);
    if (long_metrics == 0 || long_metrics > c->glyphs)
        return "has a damaged hhea table";
    u64 need = (u64)long_metrics * 4 + (u64)(c->glyphs - long_metrics) * 2;
    if (c->hmtx.len < need)
        return "has an hmtx table too short for its letters";
    return NULL;
}

/* ---- Outlines ---- */

/* Where letter g's outline lies in glyf: [*from, *to). */
static void place(const struct check *c, u32 g, u64 *from, u64 *to)
{
    if (c->long_loca) {
        *from = rd32(c->d, c->loca.at + (u64)g * 4);
        *to = rd32(c->d, c->loca.at + (u64)g * 4 + 4);
    } else {
        *from = (u64)rd16(c->d, c->loca.at + (u64)g * 2) * 2;
        *to = (u64)rd16(c->d, c->loca.at + (u64)g * 2 + 2) * 2;
    }
}

static const char *simple(const struct check *c, u64 at, u64 end, i64 contours)
{
    const u8 *d = c->d;
    u64 p = at + 10;
    if (!fits(p, (u64)contours * 2 + 2, end))
        return "has a letter whose contours run past it";
    i64 last = -1;
    for (i64 i = 0; i < contours; i++) {
        i64 e = rd16(d, p + (u64)i * 2);
        if (e <= last)
            return "has a letter with contours out of order";
        last = e;
    }
    u64 points = (u64)last + 1;
    p += (u64)contours * 2;
    u64 instructions = rd16(d, p);
    p += 2;
    if (!fits(p, instructions, end))
        return "has a letter whose instructions run past it";
    p += instructions;

    /* Flags, one per point, with repeats; then how many bytes each x and
     * y takes, which the flags say. */
    u64 xbytes = 0, ybytes = 0;
    u64 i = 0;
    while (i < points) {
        if (p >= end)
            return "has a letter whose flags run past it";
        u8 flags = d[p++];
        u64 times = 1;
        if (flags & 8) {
            if (p >= end)
                return "has a letter whose flags run past it";
            times += d[p++];
        }
        if (times > points - i)
            times = points - i;               /* stb stops at the last point too */
        u64 xb = (flags & 2) ? 1 : (flags & 16) ? 0 : 2;
        u64 yb = (flags & 4) ? 1 : (flags & 32) ? 0 : 2;
        xbytes += xb * times;
        ybytes += yb * times;
        i += times;
    }
    if (!fits(p, xbytes + ybytes, end))
        return "has a letter whose points run past it";
    return NULL;
}

/* A compound letter: parts, each another letter moved or scaled. */
static const char *compound(const struct check *c, u64 at, u64 end, u8 *state, u32 depth);

static const char *letter(const struct check *c, u32 g, u8 *state, u32 depth)
{
    /* state: 0 not seen, 1 being checked (so meeting it again is a loop),
     * 2 checked and fine. */
    if (state[g] == 2)
        return NULL;
    if (state[g] == 1 || depth > 16)
        return "has a compound letter that includes itself";
    state[g] = 1;

    u64 from, to;
    place(c, g, &from, &to);
    const char *why = NULL;
    if (from < to) {                          /* an empty letter (a space) has none */
        u64 at = c->glyf.at + from, end = c->glyf.at + to;
        if (to - from < 10)
            why = "has a letter too short for its header";
        else {
            i64 contours = s16(c->d, at);
            if (contours > 0)
                why = simple(c, at, end, contours);
            else if (contours < 0)
                why = compound(c, at, end, state, depth);
        }
    }
    state[g] = why ? 1 : 2;
    return why;
}

static const char *compound(const struct check *c, u64 at, u64 end, u8 *state, u32 depth)
{
    const u8 *d = c->d;
    u64 p = at + 10;
    for (;;) {
        if (!fits(p, 4, end))
            return "has a compound letter that runs past it";
        u32 flags = rd16(d, p), part = rd16(d, p + 2);
        p += 4;
        if (!(flags & 2))
            return "has a compound letter joined by points, which Ink can't read yet";
        u64 more = (flags & 1) ? 4 : 2;       /* the part's offset */
        if (flags & 8)
            more += 2;                        /* one scale */
        else if (flags & 0x40)
            more += 4;                        /* x and y scales */
        else if (flags & 0x80)
            more += 8;                        /* a 2 by 2 transform */
        if (!fits(p, more, end))
            return "has a compound letter that runs past it";
        p += more;
        if (part >= c->glyphs)
            return "has a compound letter made of a letter that isn't there";
        const char *why = letter(c, part, state, depth + 1);
        if (why)
            return why;
        if (!(flags & 0x20))                  /* no more parts */
            return NULL;
    }
}

static const char *outlines(struct check *c)
{
    u64 entry = c->long_loca ? 4 : 2;
    if (c->loca.len < ((u64)c->glyphs + 1) * entry)
        return "has a loca table too short for its letters";
    /* Every letter's place: in order, and inside glyf. */
    u64 previous = 0;
    for (u32 g = 0; g <= c->glyphs; g++) {
        u64 here = c->long_loca ? rd32(c->d, c->loca.at + (u64)g * 4)
                                : (u64)rd16(c->d, c->loca.at + (u64)g * 2) * 2;
        if (here < previous)
            return "has letters out of order";
        if (here > c->glyf.len)
            return "has a letter outside glyf";
        previous = here;
    }
    u8 *state = calloc(c->glyphs, 1);
    if (!state)
        return "couldn't be checked: out of memory";
    const char *why = NULL;
    for (u32 g = 0; g < c->glyphs && !why; g++)
        why = letter(c, g, state, 0);
    free(state);
    return why;
}

/* ---- Character maps ---- */

static const char *map_format4(const struct check *c, u64 at, u64 limit)
{
    const u8 *d = c->d;
    if (!fits(at, 14, limit))
        return "has a damaged character map";
    u64 length = rd16(d, at + 2);
    if (length < 16 || !fits(at, length, limit))
        return "has a character map that runs past the end";
    u32 seg2 = rd16(d, at + 6), segs = seg2 / 2;
    if (seg2 == 0 || (seg2 & 1))
        return "has a damaged character map";
    /* stb searches with the map's own search numbers, so they must be
     * exactly what the TrueType rules say. */
    u32 power = 1, log2 = 0;
    while (power * 2 <= segs) {
        power *= 2;
        log2++;
    }
    if (rd16(d, at + 8) != power * 2 || rd16(d, at + 10) != log2 || rd16(d, at + 12) != seg2 - power * 2)
        return "has a character map with wrong search numbers";
    if (length < 16 + (u64)seg2 * 4)
        return "has a character map too short for its parts";

    u64 ends = at + 14, starts = at + 16 + seg2, ranges = at + 16 + (u64)seg2 * 3;
    for (u32 i = 0; i < segs; i++) {
        u32 first = rd16(d, starts + i * 2), last = rd16(d, ends + i * 2);
        u32 range = rd16(d, ranges + i * 2);
        if (first > last)
            return "has a character map with a backwards range";
        if (range) {
            /* Where stb reads the letter for the range's last character. */
            u64 where = ranges + i * 2 + range + (u64)(last - first) * 2;
            if (!fits(where, 2, at + length))
                return "has a character map that points outside itself";
        }
    }
    return NULL;
}

static const char *map(const struct check *c, u64 at, u32 *format)
{
    const u8 *d = c->d;
    u64 limit = c->cmap.at + c->cmap.len;
    if (!fits(at, 2, limit))
        return "has a character map outside cmap";
    *format = rd16(d, at);
    switch (*format) {
    case 0:
        /* stb reads as far as the map's own length says. */
        if (!fits(at, 6, limit) || !fits(at, rd16(d, at + 2), limit))
            return "has a character map that runs past the end";
        return NULL;
    case 4:
        return map_format4(c, at, limit);
    case 6:
        if (!fits(at, 10, limit))
            return "has a damaged character map";
        return fits(at + 10, (u64)rd16(d, at + 8) * 2, limit) ? NULL : "has a character map that runs past the end";
    case 12:
    case 13:
        if (!fits(at, 16, limit))
            return "has a damaged character map";
        return fits(at + 16, (u64)rd32(d, at + 12) * 12, limit) ? NULL : "has a character map that runs past the end";
    default:
        return NULL;                          /* not chosen? fine; chosen? refused below */
    }
}

static const char *cmaps(struct check *c)
{
    const u8 *d = c->d;
    u32 count = rd16(d, c->cmap.at + 2);
    if (!fits(c->cmap.at + 4, (u64)count * 8, c->cmap.at + c->cmap.len))
        return "has a character map list that runs past cmap";
    /* stb chooses the last Unicode map it finds (Windows Unicode, or any
     * Unicode platform). Check every one it might use. */
    int chosen = -1;
    u32 chosen_format = 0;
    for (u32 i = 0; i < count; i++) {
        u64 rec = c->cmap.at + 4 + (u64)i * 8;
        u32 platform = rd16(d, rec), encoding = rd16(d, rec + 2);
        bool unicode = platform == 0 || (platform == 3 && (encoding == 1 || encoding == 10));
        if (!unicode)
            continue;
        u32 format;
        const char *why = map(c, c->cmap.at + rd32(d, rec + 4), &format);
        if (why)
            return why;
        chosen = (int)i;
        chosen_format = format;
    }
    if (chosen < 0)
        return "has no Unicode character map";
    if (chosen_format != 0 && chosen_format != 4 && chosen_format != 6 &&
        chosen_format != 12 && chosen_format != 13)
        return "has a kind of character map Ink can't read";
    return NULL;
}

const char *ink_check_font(const u8 *data, u64 length, u32 *glyphs)
{
    struct check c;
    memset(&c, 0, sizeof(c));
    c.d = data;
    c.n = length;
    const char *why = tables(&c);
    if (!why) why = widths(&c);
    if (!why) why = outlines(&c);
    if (!why) why = cmaps(&c);
    if (!why && glyphs)
        *glyphs = c.glyphs;
    return why;
}
