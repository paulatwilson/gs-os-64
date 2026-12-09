/* Tinker's string and list functions, the modern JavaScript ones that give
 * a new value and leave the old unchanged (docs/tinker-spec.md, "Strings
 * and lists"). Each takes its values' references and gives them up, as
 * the rest of the runtime does; `given` is how many inputs were written,
 * for those with one that may be left out. Places count characters, as
 * .length does, and one below 0 counts from the end, as in JavaScript. */

#include "runtime.h"
#include "gs.h"
#include <stdlib.h>
#include <string.h>
#include <wctype.h>

/* Characters */

static bool carries_on(char c)
{
    return ((unsigned char)c & 0xC0) == 0x80;
}

static i64 characters(const char *p, i64 len)
{
    i64 n = 0;
    for (i64 b = 0; b < len; b++)
        n += !carries_on(p[b]);
    return n;
}

/* The byte where character i starts (len for one past the end). */
static i64 byte_of(const struct tk_string *s, i64 i)
{
    i64 b = 0;
    for (; b < s->len && i > 0; i--)
        for (b++; b < s->len && carries_on(s->bytes[b]); b++)
            ;
    return b;
}

/* A place written in JavaScript's way: below 0 counts from the end; then
 * kept between 0 and n. */
static i64 place(i64 i, i64 n)
{
    if (i < 0)
        i += n;
    return i < 0 ? 0 : i > n ? n : i;
}

static struct tk_string *join_bytes(const char *a, i64 an, const char *b, i64 bn)
{
    char *buf = malloc((usize)(an + bn) + 1);
    if (!buf)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    memcpy(buf, a, (usize)an);
    memcpy(buf + an, b, (usize)bn);
    struct tk_string *s = tk_rt_text(buf, an + bn);
    free(buf);
    return s;
}

/* Where needle first is in s, from byte `from`, as a byte; -1 if not. */
static i64 find_bytes(const struct tk_string *s, const struct tk_string *needle, i64 from)
{
    for (i64 b = from; b + needle->len <= s->len; b++)
        if (memcmp(s->bytes + b, needle->bytes, (usize)needle->len) == 0)
            return b;
    return -1;
}

/* A growing buffer of bytes, made into a string at the end. */
struct text {
    char *bytes;
    i64 len, room;
};

static void put(struct text *t, const char *p, i64 n)
{
    if (t->len + n > t->room) {
        i64 room = t->room ? t->room * 2 : 64;
        while (room < t->len + n)
            room *= 2;
        char *more = realloc(t->bytes, (usize)room);
        if (!more)
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        t->bytes = more;
        t->room = room;
    }
    memcpy(t->bytes + t->len, p, (usize)n);
    t->len += n;
}

static struct tk_string *made(struct text *t)
{
    struct tk_string *s = tk_rt_text(t->bytes ? t->bytes : "", t->len);
    free(t->bytes);
    return s;
}

/* Strings */

i64 tk_rt_text_includes(struct tk_string *s, struct tk_string *part, i64 given)
{
    (void)given;
    i64 r = find_bytes(s, part, 0) >= 0;
    tk_rt_release(s);
    tk_rt_release(part);
    return r;
}

i64 tk_rt_text_startsWith(struct tk_string *s, struct tk_string *part, i64 given)
{
    (void)given;
    i64 r = part->len <= s->len && memcmp(s->bytes, part->bytes, (usize)part->len) == 0;
    tk_rt_release(s);
    tk_rt_release(part);
    return r;
}

i64 tk_rt_text_endsWith(struct tk_string *s, struct tk_string *part, i64 given)
{
    (void)given;
    i64 r = part->len <= s->len && memcmp(s->bytes + s->len - part->len, part->bytes, (usize)part->len) == 0;
    tk_rt_release(s);
    tk_rt_release(part);
    return r;
}

/* The character where part first is, or -1. */
i64 tk_rt_text_indexOf(struct tk_string *s, struct tk_string *part, i64 given)
{
    (void)given;
    i64 b = find_bytes(s, part, 0);
    i64 r = b < 0 ? -1 : characters(s->bytes, b);
    tk_rt_release(s);
    tk_rt_release(part);
    return r;
}

/* s.slice(start) and s.slice(start, end), by characters. */
struct tk_string *tk_rt_text_slice(struct tk_string *s, i64 start, i64 end, i64 given)
{
    i64 n = characters(s->bytes, s->len);
    start = place(start, n);
    end = given > 1 ? place(end, n) : n;
    i64 from = byte_of(s, start), to = end > start ? byte_of(s, end) : from;
    struct tk_string *r = tk_rt_text(s->bytes + from, to - from);
    tk_rt_release(s);
    return r;
}

static bool blank(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

static struct tk_string *trimmed(struct tk_string *s, bool front, bool back)
{
    i64 from = 0, to = s->len;
    while (front && from < to && blank(s->bytes[from]))
        from++;
    while (back && to > from && blank(s->bytes[to - 1]))
        to--;
    struct tk_string *r = tk_rt_text(s->bytes + from, to - from);
    tk_rt_release(s);
    return r;
}

struct tk_string *tk_rt_text_trim(struct tk_string *s, i64 given)
{
    (void)given;
    return trimmed(s, true, true);
}

struct tk_string *tk_rt_text_trimStart(struct tk_string *s, i64 given)
{
    (void)given;
    return trimmed(s, true, false);
}

struct tk_string *tk_rt_text_trimEnd(struct tk_string *s, i64 given)
{
    (void)given;
    return trimmed(s, false, true);
}

/* Each character changed by `change` (towupper or towlower), read and
 * written as UTF-8. */
static struct tk_string *each_character(struct tk_string *s, wint_t (*change)(wint_t))
{
    struct text t = { 0 };
    for (i64 b = 0; b < s->len;) {
        unsigned char c = (unsigned char)s->bytes[b];
        i64 n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (b + n > s->len)
            n = s->len - b;
        u32 code = n == 1 ? c : c & (0x7F >> n);
        for (i64 k = 1; k < n; k++)
            code = code << 6 | ((unsigned char)s->bytes[b + k] & 0x3F);
        code = (u32)change((wint_t)code);
        char out[4];
        i64 m = code < 0x80 ? 1 : code < 0x800 ? 2 : code < 0x10000 ? 3 : 4;
        if (m == 1) {
            out[0] = (char)code;
        } else {
            for (i64 k = m - 1; k > 0; k--, code >>= 6)
                out[k] = (char)(0x80 | (code & 0x3F));
            out[0] = (char)((0xF00 >> m) | code);
        }
        put(&t, out, m);
        b += n;
    }
    tk_rt_release(s);
    return made(&t);
}

struct tk_string *tk_rt_text_toUpperCase(struct tk_string *s, i64 given)
{
    (void)given;
    return each_character(s, towupper);
}

struct tk_string *tk_rt_text_toLowerCase(struct tk_string *s, i64 given)
{
    (void)given;
    return each_character(s, towlower);
}

/* s.split(by): the pieces between each by, in a list of strings. With ""
 * as by, each character. */
struct tk_list *tk_rt_text_split(struct tk_string *s, struct tk_string *by, i64 given)
{
    (void)given;
    struct tk_list *l = tk_rt_list_new(&tk_rt_shape_strings, 0);
    if (by->len == 0) {
        for (i64 b = 0; b < s->len;) {
            i64 e = b + 1;
            while (e < s->len && carries_on(s->bytes[e]))
                e++;
            l = tk_rt_list_add(l, (i64)tk_rt_text(s->bytes + b, e - b));
            b = e;
        }
    } else {
        i64 from = 0, at;
        while ((at = find_bytes(s, by, from)) >= 0) {
            l = tk_rt_list_add(l, (i64)tk_rt_text(s->bytes + from, at - from));
            from = at + by->len;
        }
        l = tk_rt_list_add(l, (i64)tk_rt_text(s->bytes + from, s->len - from));
    }
    tk_rt_release(s);
    tk_rt_release(by);
    return l;
}

/* Every `what` changed to `with`. With "" as what, with goes between every
 * character and at both ends, as in JavaScript. */
struct tk_string *tk_rt_text_replaceAll(struct tk_string *s, struct tk_string *what, struct tk_string *with,
                                        i64 given)
{
    (void)given;
    struct text t = { 0 };
    if (what->len == 0) {
        put(&t, with->bytes, with->len);
        for (i64 b = 0; b < s->len;) {
            i64 e = b + 1;
            while (e < s->len && carries_on(s->bytes[e]))
                e++;
            put(&t, s->bytes + b, e - b);
            put(&t, with->bytes, with->len);
            b = e;
        }
    } else {
        i64 from = 0, at;
        while ((at = find_bytes(s, what, from)) >= 0) {
            put(&t, s->bytes + from, at - from);
            put(&t, with->bytes, with->len);
            from = at + what->len;
        }
        put(&t, s->bytes + from, s->len - from);
    }
    tk_rt_release(s);
    tk_rt_release(what);
    tk_rt_release(with);
    return made(&t);
}

/* s repeated count times; a count below 0 is a bug, and stops. */
struct tk_string *tk_rt_text_repeat(struct tk_string *s, i64 count, i64 given)
{
    (void)given;
    if (count < 0)
        tk_rt_stop_here(TK_STOP_BELOW_ZERO);
    struct text t = { 0 };
    for (i64 i = 0; i < count; i++)
        put(&t, s->bytes, s->len);
    tk_rt_release(s);
    return made(&t);
}

/* s made `length` characters long with fill (a space if left out), in
 * front or behind; fill is cut short where it doesn't fit. */
static struct tk_string *padded(struct tk_string *s, i64 length, struct tk_string *fill, i64 given, bool front)
{
    struct tk_string *with = given > 1 ? fill : tk_rt_text(" ", 1);
    i64 have = characters(s->bytes, s->len), need = length - have;
    struct text pad = { 0 };
    for (i64 i = 0; i < need && with->len > 0;) {
        for (i64 b = 0; b < with->len && i < need; i++) {
            i64 e = b + 1;
            while (e < with->len && carries_on(with->bytes[e]))
                e++;
            put(&pad, with->bytes + b, e - b);
            b = e;
        }
    }
    struct tk_string *r = front ? join_bytes(pad.bytes, pad.len, s->bytes, s->len)
                                : join_bytes(s->bytes, s->len, pad.bytes, pad.len);
    free(pad.bytes);
    tk_rt_release(s);
    tk_rt_release(with);
    return r;
}

struct tk_string *tk_rt_text_padStart(struct tk_string *s, i64 length, struct tk_string *fill, i64 given)
{
    return padded(s, length, fill, given, true);
}

struct tk_string *tk_rt_text_padEnd(struct tk_string *s, i64 length, struct tk_string *fill, i64 given)
{
    return padded(s, length, fill, given, false);
}

/* Lists */

static const struct tk_shape *item_shape(const struct tk_list *l)
{
    return l->shape->parts[0];
}

/* A new list of l's shape holding items from..to of l, each with a
 * reference of its own. */
static struct tk_list *part_of(const struct tk_list *l, i64 from, i64 to)
{
    struct tk_list *r = tk_rt_list_new(l->shape, to > from ? to - from : 0);
    for (i64 i = from; i < to; i++) {
        tk_rt_retain_as(l->items[i], item_shape(l));
        r->items[i - from] = l->items[i];
    }
    return r;
}

static i64 index_of(struct tk_list *l, i64 item)
{
    i64 r = -1;
    for (i64 i = 0; i < l->len && r < 0; i++)
        if (tk_rt_same(l->items[i], item, item_shape(l)))
            r = i;
    tk_rt_release_as(item, item_shape(l));
    tk_rt_release(l);
    return r;
}

i64 tk_rt_list_includes(struct tk_list *l, i64 item, i64 given)
{
    (void)given;
    return index_of(l, item) >= 0;
}

i64 tk_rt_list_indexOf(struct tk_list *l, i64 item, i64 given)
{
    (void)given;
    return index_of(l, item);
}

/* A list of strings joined into one, with `between` between each. */
struct tk_string *tk_rt_list_join(struct tk_list *l, struct tk_string *between, i64 given)
{
    (void)given;
    struct text t = { 0 };
    for (i64 i = 0; i < l->len; i++) {
        if (i > 0)
            put(&t, between->bytes, between->len);
        const struct tk_string *s = (const void *)l->items[i];
        put(&t, s->bytes, s->len);
    }
    tk_rt_release(l);
    tk_rt_release(between);
    return made(&t);
}

struct tk_list *tk_rt_list_slice(struct tk_list *l, i64 start, i64 end, i64 given)
{
    start = place(start, l->len);
    end = given > 1 ? place(end, l->len) : l->len;
    struct tk_list *r = part_of(l, start, end);
    tk_rt_release(l);
    return r;
}

struct tk_list *tk_rt_list_toReversed(struct tk_list *l, i64 given)
{
    (void)given;
    struct tk_list *r = part_of(l, 0, l->len);
    for (i64 i = 0, j = r->len - 1; i < j; i++, j--) {
        i64 t = r->items[i];
        r->items[i] = r->items[j];
        r->items[j] = t;
    }
    tk_rt_release(l);
    return r;
}

/* f(item, index), the item given its own reference, the caller's line put
 * back after. */
static i64 ask(const struct tk_function *f, const struct tk_list *l, i64 i)
{
    struct tk_where here = tk_rt_where;
    tk_rt_retain_as(l->items[i], item_shape(l));
    i64 r = tk_rt_call(f, l->items[i], i, 0);
    tk_rt_where = here;
    return r;
}

/* The first place f says true to, or -1. */
static i64 first(struct tk_list *l, struct tk_function *f)
{
    for (i64 i = 0; i < l->len; i++)
        if (ask(f, l, i))
            return i;
    return -1;
}

/* The first item f says true to, with a reference of its own, or none. */
i64 tk_rt_list_find(struct tk_list *l, struct tk_function *f, i64 given)
{
    (void)given;
    i64 i = first(l, f), r = 0;
    if (i >= 0 && tk_rt_counted(item_shape(l))) {
        r = l->items[i];
        tk_rt_retain_as(r, item_shape(l));
    } else if (i >= 0) {                        /* an int, float or bool that may be none: in a box */
        r = (i64)tk_rt_box_new(item_shape(l), l->items[i]);
    }
    tk_rt_release(l);
    tk_rt_release(f);
    return r;
}

i64 tk_rt_list_findIndex(struct tk_list *l, struct tk_function *f, i64 given)
{
    (void)given;
    i64 i = first(l, f);
    tk_rt_release(l);
    tk_rt_release(f);
    return i;
}

i64 tk_rt_list_some(struct tk_list *l, struct tk_function *f, i64 given)
{
    (void)given;
    i64 r = first(l, f) >= 0;
    tk_rt_release(l);
    tk_rt_release(f);
    return r;
}

i64 tk_rt_list_every(struct tk_list *l, struct tk_function *f, i64 given)
{
    (void)given;
    i64 r = 1;
    for (i64 i = 0; i < l->len && r; i++)
        r = ask(f, l, i) != 0;
    tk_rt_release(l);
    tk_rt_release(f);
    return r;
}

/* Sorted by f(a, b): below 0 if a goes first, above 0 if b does, 0 to
 * keep their order (a merge sort, so equal items stay in order, as
 * JavaScript's toSorted keeps them). */
static bool after(const struct tk_function *f, i64 a, i64 b, const struct tk_shape *shape)
{
    struct tk_where here = tk_rt_where;
    tk_rt_retain_as(a, shape);
    tk_rt_retain_as(b, shape);
    i64 r = tk_rt_call(f, a, b, 0);
    tk_rt_where = here;
    return r > 0;
}

struct tk_list *tk_rt_list_toSorted(struct tk_list *l, struct tk_function *f, i64 given)
{
    (void)given;
    struct tk_list *r = part_of(l, 0, l->len);
    i64 n = r->len, *spare = malloc((usize)(n ? n : 1) * sizeof(i64));
    if (!spare)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    for (i64 width = 1; width < n; width *= 2) {
        for (i64 lo = 0; lo < n; lo += 2 * width) {
            i64 mid = lo + width < n ? lo + width : n, hi = lo + 2 * width < n ? lo + 2 * width : n;
            i64 i = lo, j = mid, k = lo;
            while (i < mid && j < hi)
                spare[k++] = after(f, r->items[i], r->items[j], item_shape(l)) ? r->items[j++] : r->items[i++];
            while (i < mid)
                spare[k++] = r->items[i++];
            while (j < hi)
                spare[k++] = r->items[j++];
        }
        memcpy(r->items, spare, (usize)n * sizeof(i64));
    }
    free(spare);
    tk_rt_release(l);
    tk_rt_release(f);
    return r;
}
