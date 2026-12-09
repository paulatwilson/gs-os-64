/* Tinker's functions as values, and the boxes arrows share (docs/tinker-
 * spec.md, slice 3, piece 3). A function value is counted like the rest:
 * a named function's, or an arrow's that sees nothing around it, is part
 * of the program file (count -1); an arrow that sees variables around it
 * is made here, holding a box for each. */

#include "runtime.h"
#include "gs.h"
#include <stdlib.h>
#include <string.h>

const struct tk_shape tk_rt_shape_box = { TK_SHAPE_BOX, 0 };

struct tk_box *tk_rt_box_new(const struct tk_shape *of, i64 value)
{
    struct tk_box *b = malloc(sizeof(*b));
    if (!b)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    b->count = 1;
    b->shape = &tk_rt_shape_box;
    b->value = value;
    b->of = of;
    return b;
}

void tk_rt_free_box(struct tk_box *b)
{
    tk_rt_release_as(b->value, b->of);
    free(b);
}

struct tk_function *tk_rt_function_new(const struct tk_function *made, i64 boxes)
{
    struct tk_function *f = malloc(sizeof(*f) + (usize)boxes * sizeof(f->boxes[0]));
    if (!f)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    f->count = 1;
    f->shape = &tk_rt_shape_function;
    f->code = made->code;
    f->box_count = boxes;
    memset(f->boxes, 0, (usize)boxes * sizeof(f->boxes[0]));
    return f;
}

void tk_rt_free_function(struct tk_function *f)
{
    for (i64 i = 0; i < f->box_count; i++)
        tk_rt_release(f->boxes[i]);
    free(f);
}

/* Call a Tinker function from C: its inputs in x0 up, itself in x9 (as
 * made code calls one), its result back in x0. It takes over the inputs'
 * references; the caller keeps its own on f. Its code saves what C needs
 * kept (it uses only x0 to x17, d0 to d2, and its own frame), so this only
 * moves the values over and jumps. */
__attribute__((naked)) i64 tk_rt_call(const struct tk_function *f, i64 a, i64 b, i64 c)
{
    __asm__ volatile("mov x9, x0\n\t"
                     "ldr x16, [x9, #16]\n\t"
                     "mov x0, x1\n\t"
                     "mov x1, x2\n\t"
                     "mov x2, x3\n\t"
                     "br x16\n\t");
}

/* f(item, index) for one item: given its own reference, and the caller's
 * place noted back after, so a stop later names the caller's line. */
static i64 call_on(const struct tk_function *f, const struct tk_list *l, i64 i)
{
    struct tk_where here = tk_rt_where;
    tk_rt_retain_as(l->items[i], l->shape->parts[0]);
    i64 r = tk_rt_call(f, l->items[i], i, 0);
    tk_rt_where = here;
    return r;
}

/* list.filter(f): the items f says true to, in order. */
struct tk_list *tk_rt_list_filter(struct tk_list *l, struct tk_function *f)
{
    struct tk_list *out = tk_rt_list_new(l->shape, 0);
    for (i64 i = 0; i < l->len; i++) {
        if (call_on(f, l, i)) {
            tk_rt_retain_as(l->items[i], l->shape->parts[0]);
            out = tk_rt_list_add(out, l->items[i]);
        }
    }
    tk_rt_release(l);
    tk_rt_release(f);
    return out;
}

/* list.map(f): what f gives for each item, in a list of shape `shape`. */
struct tk_list *tk_rt_list_map(struct tk_list *l, struct tk_function *f, const struct tk_shape *shape)
{
    struct tk_list *out = tk_rt_list_new(shape, l->len);
    for (i64 i = 0; i < l->len; i++)
        out->items[i] = call_on(f, l, i);
    tk_rt_release(l);
    tk_rt_release(f);
    return out;
}

/* list.reduce(f, start): f(sum, item, index) for each item in turn, each
 * given the last one's result, the first given start. f takes over the
 * sum it's handed and gives back a new one. */
i64 tk_rt_list_reduce(struct tk_list *l, struct tk_function *f, i64 start)
{
    i64 sum = start;
    for (i64 i = 0; i < l->len; i++) {
        struct tk_where here = tk_rt_where;
        tk_rt_retain_as(l->items[i], l->shape->parts[0]);
        sum = tk_rt_call(f, sum, l->items[i], i);
        tk_rt_where = here;
    }
    tk_rt_release(l);
    tk_rt_release(f);
    return sum;
}
