/* Tinker's bytes (docs/tinker-spec.md, "Before Tinker is written in
 * Tinker", piece 3): a list of 0 to 255, kept one byte each. A value, as
 * a list is: a change to bytes that are shared copies them first; bytes
 * held only here change where they are, and grow with spare room that
 * doubles, so b = [...b, x] doesn't copy them each time. */

#include "runtime.h"
#include "gs.h"
#include <stdlib.h>
#include <string.h>

const struct tk_shape tk_rt_shape_bytes = { TK_SHAPE_BYTES, 0 };

/* A byte going in: 0 to 255, or the program stops, as a bug. */
static u8 byte(i64 x)
{
    if (x < 0 || x > 255)
        tk_rt_stop_here(TK_STOP_NOT_A_BYTE);
    return (u8)x;
}

static usize room_for(i64 len)
{
    return sizeof(struct tk_bytes) + (usize)len;
}

static struct tk_bytes *make(i64 len)
{
    struct tk_bytes *b = malloc(room_for(len));
    if (!b)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    b->count = 1;
    b->shape = &tk_rt_shape_bytes;
    b->len = len;
    return b;
}

struct tk_bytes *tk_rt_bytes_new(i64 len)
{
    struct tk_bytes *b = make(len);
    memset(b->bytes, 0, (usize)len);
    return b;
}

/* A copy of b's first `keep` bytes, len long; b's reference is given up. */
static struct tk_bytes *copy(struct tk_bytes *b, i64 keep, i64 len)
{
    struct tk_bytes *c = make(len);
    memcpy(c->bytes, b->bytes, (usize)keep);
    tk_rt_release(b);
    return c;
}

/* b, longer by `more` at the end, held only here: as lists.c's longer,
 * asking for a power of two of bytes, so realloc moves it only now and
 * then. */
static struct tk_bytes *longer(struct tk_bytes *b, i64 more)
{
    if (b->count != 1)
        return copy(b, b->len, b->len + more);
    usize need = room_for(b->len + more), room = 64;
    while (room < need)
        room *= 2;
    struct tk_bytes *g = realloc(b, room);
    if (!g)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    g->len += more;
    return g;
}

struct tk_bytes *tk_rt_bytes_put(struct tk_bytes *b, i64 i, i64 x)
{
    b->bytes[i] = byte(x);
    return b;
}

struct tk_bytes *tk_rt_bytes_add(struct tk_bytes *b, i64 x)
{
    u8 v = byte(x);
    b = longer(b, 1);
    b->bytes[b->len - 1] = v;
    return b;
}

struct tk_bytes *tk_rt_bytes_concat(struct tk_bytes *a, struct tk_bytes *b)
{
    if (b->len == 0) {
        tk_rt_release(b);
        return a;
    }
    i64 at = a->len;
    a = longer(a, b->len);
    memcpy(a->bytes + at, b->bytes, (usize)b->len);
    tk_rt_release(b);
    return a;
}

/* As tk_rt_list_take: for b = [...b, x], b lets go of its bytes if nobody
 * else holds them, so they grow where they are. */
struct tk_bytes *tk_rt_bytes_take(struct tk_bytes *b, struct tk_bytes **place)
{
    if (*place == b && b->count == 2) {
        b->count = 1;
        *place = NULL;
    }
    return b;
}

static void inside(const struct tk_bytes *b, i64 i)
{
    if (i < 0 || i >= b->len)
        tk_rt_stop_here(TK_STOP_OUTSIDE_LIST);
}

i64 tk_rt_bytes_get(struct tk_bytes *b, i64 i)
{
    inside(b, i);
    i64 x = b->bytes[i];
    tk_rt_release(b);
    return x;
}

i64 tk_rt_bytes_length(struct tk_bytes *b)
{
    i64 n = b->len;
    tk_rt_release(b);
    return n;
}

/* For b[i] = x and b[i] |= x: as tk_rt_list_slot, the bytes in *holder
 * made held only there first. Made code checks the byte it puts there. */
u8 *tk_rt_bytes_slot(struct tk_bytes **holder, i64 i)
{
    struct tk_bytes *b = *holder;
    inside(b, i);
    if (b->count != 1)
        *holder = b = copy(b, b->len, b->len);
    return &b->bytes[i];
}

static i64 index_of(struct tk_bytes *b, i64 x)
{
    i64 r = -1;
    if (x >= 0 && x <= 255) {
        const u8 *at = memchr(b->bytes, (int)x, (usize)b->len);
        r = at ? at - b->bytes : -1;
    }
    tk_rt_release(b);
    return r;
}

i64 tk_rt_bytes_includes(struct tk_bytes *b, i64 x, i64 given)
{
    (void)given;
    return index_of(b, x) >= 0;
}

i64 tk_rt_bytes_indexOf(struct tk_bytes *b, i64 x, i64 given)
{
    (void)given;
    return index_of(b, x);
}

/* A place written in JavaScript's way: below 0 counts from the end; then
 * kept between 0 and n. */
static i64 place(i64 i, i64 n)
{
    if (i < 0)
        i += n;
    return i < 0 ? 0 : i > n ? n : i;
}

struct tk_bytes *tk_rt_bytes_slice(struct tk_bytes *b, i64 start, i64 end, i64 given)
{
    start = place(start, b->len);
    end = given > 1 ? place(end, b->len) : b->len;
    i64 n = end > start ? end - start : 0;
    struct tk_bytes *r = make(n);
    memcpy(r->bytes, b->bytes + start, (usize)n);
    tk_rt_release(b);
    return r;
}

/* As a list's with: a place outside stops. */
struct tk_bytes *tk_rt_bytes_with(struct tk_bytes *b, i64 i, i64 x, i64 given)
{
    (void)given;
    inside(b, i);
    u8 v = byte(x);
    if (b->count != 1)
        b = copy(b, b->len, b->len);
    b->bytes[i] = v;
    return b;
}

/* bytes("text"): its UTF-8, as it's kept. A string held only here becomes
 * the bytes itself (the same layout, its 0 at the end left over). */
struct tk_bytes *tk_rt_bytes_text(struct tk_string *s)
{
    if (s->count == 1) {
        struct tk_bytes *b = (struct tk_bytes *)(void *)s;
        b->shape = &tk_rt_shape_bytes;
        return b;
    }
    struct tk_bytes *b = make(s->len);
    memcpy(b->bytes, s->bytes, (usize)s->len);
    tk_rt_release(s);
    return b;
}

/* One character's UTF-8 into out: how many bytes. */
static i64 put_utf8(char *out, u32 c)
{
    if (c < 0x80) {
        out[0] = (char)c;
        return 1;
    }
    if (c < 0x800) {
        out[0] = (char)(0xC0 | c >> 6);
        out[1] = (char)(0x80 | (c & 0x3F));
        return 2;
    }
    if (c < 0x10000) {
        out[0] = (char)(0xE0 | c >> 12);
        out[1] = (char)(0x80 | (c >> 6 & 0x3F));
        out[2] = (char)(0x80 | (c & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | c >> 18);
    out[1] = (char)(0x80 | (c >> 12 & 0x3F));
    out[2] = (char)(0x80 | (c >> 6 & 0x3F));
    out[3] = (char)(0x80 | (c & 0x3F));
    return 4;
}

/* string(b): the text, as JavaScript's TextDecoder reads UTF-8 (the WHATWG
 * Encoding standard's decoder): each byte that can't start or carry on a
 * character, and each character cut short, becomes one U+FFFD. */
struct tk_string *tk_rt_text_bytes(struct tk_bytes *b)
{
    char *out = malloc((usize)b->len * 3 + 1);      /* at worst, each byte a U+FFFD */
    if (!out)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    i64 n = 0;
    u32 c = 0, needed = 0, seen = 0, lower = 0x80, upper = 0xBF;
    for (i64 i = 0; i < b->len; i++) {
        u32 x = b->bytes[i];
        if (needed == 0) {
            if (x <= 0x7F) {
                out[n++] = (char)x;
            } else if (x >= 0xC2 && x <= 0xDF) {
                needed = 1;
                c = x & 0x1F;
            } else if (x >= 0xE0 && x <= 0xEF) {
                lower = x == 0xE0 ? 0xA0 : 0x80;    /* not too long a way to write a short one */
                upper = x == 0xED ? 0x9F : 0xBF;    /* not U+D800 to U+DFFF */
                needed = 2;
                c = x & 0x0F;
            } else if (x >= 0xF0 && x <= 0xF4) {
                lower = x == 0xF0 ? 0x90 : 0x80;
                upper = x == 0xF4 ? 0x8F : 0xBF;    /* not past U+10FFFF */
                needed = 3;
                c = x & 0x07;
            } else {
                n += put_utf8(out + n, 0xFFFD);
            }
            continue;
        }
        if (x < lower || x > upper) {               /* cut short: this byte starts again */
            c = needed = seen = 0;
            lower = 0x80;
            upper = 0xBF;
            n += put_utf8(out + n, 0xFFFD);
            i--;
            continue;
        }
        lower = 0x80;
        upper = 0xBF;
        c = c << 6 | (x & 0x3F);
        if (++seen == needed) {
            n += put_utf8(out + n, c);
            c = needed = seen = 0;
        }
    }
    if (needed)
        n += put_utf8(out + n, 0xFFFD);
    struct tk_string *s = tk_rt_text(out, n);
    free(out);
    tk_rt_release(b);
    return s;
}
