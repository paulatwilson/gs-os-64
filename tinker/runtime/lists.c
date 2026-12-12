/* Tinker's lists (docs/tinker-spec.md, slice 3). A list is a value: a
 * change to one that's shared copies it first, so nobody else sees it.
 * One held only here (count 1) is changed where it is, so a loop setting
 * items doesn't copy the list every time. */

#include "runtime.h"
#include "gs.h"
#include <stdlib.h>
#include <string.h>

static const struct tk_shape *item_shape(const struct tk_list *l)
{
    return l->shape->parts[0];
}

static struct tk_list *make(const struct tk_shape *shape, i64 len)
{
    struct tk_list *l = malloc(sizeof(*l) + (usize)len * sizeof(l->items[0]));
    if (!l)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    l->count = 1;
    l->shape = shape;
    l->len = len;
    return l;
}

struct tk_list *tk_rt_list_new(const struct tk_shape *shape, i64 len)
{
    struct tk_list *l = make(shape, len);
    memset(l->items, 0, (usize)len * sizeof(l->items[0]));
    return l;
}

void tk_rt_free_list(struct tk_list *l)
{
    if (tk_rt_counted(item_shape(l)))
        for (i64 i = 0; i < l->len; i++)
            tk_rt_release((void *)l->items[i]);
    free(l);
}

/* A list of len items, the first `keep` of them l's (each one more
 * reference), the rest to fill. l's own reference is given up. */
static struct tk_list *copy(struct tk_list *l, i64 keep, i64 len)
{
    struct tk_list *c = make(l->shape, len);
    memcpy(c->items, l->items, (usize)keep * sizeof(l->items[0]));
    for (i64 i = 0; i < keep; i++)
        tk_rt_retain_as(c->items[i], item_shape(l));
    tk_rt_release(l);
    return c;
}

/* l, longer by `more` items at the end, held only here. One held only
 * here grows where it is, asking for a power of two of bytes: realloc
 * keeps a piece while what's asked for still fits, so the spare room
 * doubles, and adding one item at a time copies the list only now and
 * then, never each time. */
static struct tk_list *longer(struct tk_list *l, i64 more)
{
    if (l->count != 1)
        return copy(l, l->len, l->len + more);
    usize need = sizeof(*l) + (usize)(l->len + more) * sizeof(l->items[0]), room = 64;
    while (room < need)
        room *= 2;
    struct tk_list *g = realloc(l, room);
    if (!g)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    g->len += more;
    return g;
}

/* For v = [...v, x]: l is v's list, loaded from `place`, and the rest of
 * the new list has been worked out. If v still holds l and nobody else
 * does (one reference v's, one ours), v gives up its hold, so l is held
 * only here and grows where it is. v is about to be set, so it's never
 * read empty. */
struct tk_list *tk_rt_list_take(struct tk_list *l, struct tk_list **place)
{
    if (*place == l && l->count == 2) {
        l->count = 1;
        *place = NULL;
    }
    return l;
}

struct tk_list *tk_rt_list_add(struct tk_list *l, i64 item)
{
    l = longer(l, 1);
    l->items[l->len - 1] = item;
    return l;
}

struct tk_list *tk_rt_list_concat(struct tk_list *a, struct tk_list *b)
{
    if (b->len == 0) {
        tk_rt_release(b);
        return a;
    }
    i64 at = a->len;
    a = longer(a, b->len);
    memcpy(a->items + at, b->items, (usize)b->len * sizeof(b->items[0]));
    for (i64 i = 0; i < b->len; i++)
        tk_rt_retain_as(b->items[i], item_shape(b));
    tk_rt_release(b);
    return a;
}

static void inside(const struct tk_list *l, i64 i)
{
    if (i < 0 || i >= l->len)
        tk_rt_stop_here(TK_STOP_OUTSIDE_LIST);
}

i64 tk_rt_list_get(struct tk_list *l, i64 i)
{
    inside(l, i);
    i64 item = l->items[i];
    tk_rt_retain_as(item, item_shape(l));
    tk_rt_release(l);
    return item;
}

struct tk_list *tk_rt_list_with(struct tk_list *l, i64 i, i64 item)
{
    inside(l, i);
    if (l->count != 1)
        l = copy(l, l->len, l->len);
    tk_rt_release_as(l->items[i], item_shape(l));
    l->items[i] = item;
    return l;
}

/* For setting inside a value (list[i] = x, team[1].lives = 2): the list
 * in *holder is made one held only there, copying it if it's shared, so
 * a change through the place given back is seen by nobody else. */
i64 *tk_rt_list_slot(struct tk_list **holder, i64 i)
{
    struct tk_list *l = *holder;
    inside(l, i);
    if (l->count != 1)
        *holder = l = copy(l, l->len, l->len);
    return &l->items[i];
}

/* As JavaScript's toSpliced: start counts from the end if it's below 0,
 * and both are kept within the list. */
struct tk_list *tk_rt_list_spliced(struct tk_list *l, i64 start, i64 skip, struct tk_list *in)
{
    if (start < 0)
        start = start + l->len < 0 ? 0 : start + l->len;
    if (start > l->len)
        start = l->len;
    if (skip < 0)
        skip = 0;
    if (skip > l->len - start)
        skip = l->len - start;
    i64 after = l->len - start - skip;
    struct tk_list *r = make(l->shape, start + in->len + after);
    memcpy(r->items, l->items, (usize)start * sizeof(r->items[0]));
    memcpy(r->items + start, in->items, (usize)in->len * sizeof(r->items[0]));
    memcpy(r->items + start + in->len, l->items + start + skip, (usize)after * sizeof(r->items[0]));
    for (i64 i = 0; i < r->len; i++)
        tk_rt_retain_as(r->items[i], item_shape(l));
    tk_rt_release(l);
    tk_rt_release(in);
    return r;
}

i64 tk_rt_list_length(struct tk_list *l)
{
    i64 n = l->len;
    tk_rt_release(l);
    return n;
}

/* Two values of one shape: the same? */
bool tk_rt_same(i64 a, i64 b, const struct tk_shape *shape)
{
    if (!shape || (shape->kind != TK_SHAPE_FLOAT && (!a || !b)))    /* an int or bool, or none (0) */
        return a == b;
    switch (shape->kind) {
    case TK_SHAPE_FLOAT: {
        double x, y;
        memcpy(&x, &a, sizeof(x));
        memcpy(&y, &b, sizeof(y));
        return x == y;
    }
    case TK_SHAPE_STRING: {
        const struct tk_string *s = (void *)a, *t = (void *)b;
        return s->len == t->len && memcmp(s->bytes, t->bytes, (usize)s->len) == 0;
    }
    case TK_SHAPE_LIST: {
        const struct tk_list *l = (void *)a, *m = (void *)b;
        if (l->len != m->len)
            return false;
        for (i64 i = 0; i < l->len; i++)
            if (!tk_rt_same(l->items[i], m->items[i], shape->parts[0]))
                return false;
        return true;
    }
    case TK_SHAPE_HANDLE:                    /* one record for each thing */
        return a == b;
    case TK_SHAPE_BYTES: {
        const struct tk_bytes *x = (void *)a, *y = (void *)b;
        return x->len == y->len && memcmp(x->bytes, y->bytes, (usize)x->len) == 0;
    }
    case TK_SHAPE_MAP:
        return tk_rt_map_same((const void *)a, (const void *)b);
    case TK_SHAPE_BOX: {
        const struct tk_box *x = (const void *)a, *y = (const void *)b;
        return tk_rt_same(x->value, y->value, x->of);
    }
    case TK_SHAPE_RECORD: {
        const i64 *f = (const i64 *)((const struct tk_counted *)a + 1);
        const i64 *g = (const i64 *)((const struct tk_counted *)b + 1);
        for (i64 i = 0; i < shape->count; i++)
            if (!tk_rt_same(f[i], g[i], shape->parts[i]))
                return false;
        return true;
    }
    }
    return false;
}

i64 tk_rt_equal(void *a, void *b)
{
    bool r = a && b ? tk_rt_same((i64)a, (i64)b, ((struct tk_counted *)a)->shape) : a == b;
    tk_rt_release(a);
    tk_rt_release(b);
    return r;
}
