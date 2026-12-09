/* Tinker's records (docs/tinker-spec.md, slice 3). Like lists, a record
 * is a value: changing a shared one copies it first. */

#include "runtime.h"
#include "gs.h"
#include <stdlib.h>
#include <string.h>

static struct tk_record *make(const struct tk_shape *shape)
{
    struct tk_record *r = malloc(sizeof(*r) + (usize)shape->count * sizeof(r->fields[0]));
    if (!r)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    r->count = 1;
    r->shape = shape;
    return r;
}

struct tk_record *tk_rt_record_new(const struct tk_shape *shape)
{
    struct tk_record *r = make(shape);
    memset(r->fields, 0, (usize)shape->count * sizeof(r->fields[0]));
    return r;
}

void tk_rt_free_record(struct tk_record *r)
{
    for (i64 i = 0; i < r->shape->count; i++)
        tk_rt_release_as(r->fields[i], r->shape->parts[i]);
    free(r);
}

struct tk_record *tk_rt_record_put(struct tk_record *r, i64 i, i64 value)
{
    tk_rt_release_as(r->fields[i], r->shape->parts[i]);
    r->fields[i] = value;
    return r;
}

i64 tk_rt_record_get(struct tk_record *r, i64 i)
{
    i64 value = r->fields[i];
    tk_rt_retain_as(value, r->shape->parts[i]);
    tk_rt_release(r);
    return value;
}

/* As tk_rt_list_slot, for a record's field. */
i64 *tk_rt_record_slot(struct tk_record **holder, i64 i)
{
    struct tk_record *r = *holder;
    if (r->count != 1) {
        struct tk_record *c = make(r->shape);
        memcpy(c->fields, r->fields, (usize)r->shape->count * sizeof(r->fields[0]));
        for (i64 f = 0; f < r->shape->count; f++)
            tk_rt_retain_as(c->fields[f], r->shape->parts[f]);
        tk_rt_release(r);
        *holder = r = c;
    }
    return &r->fields[i];
}
