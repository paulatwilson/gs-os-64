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
    f->inputs = made->inputs;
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

/* Call a Tinker function from C: its inputs (v, TK_HAND_MOST of them;
 * those it doesn't take are anything) in x0 up, itself in x9 (as made
 * code calls one), its result back in x0. It takes over the inputs'
 * references; the caller keeps its own on f. Its code saves what C needs
 * kept (it uses only x0 to x17, d0 to d2, and its own frame), so this only
 * moves the values over and jumps. */
__attribute__((naked)) i64 tk_rt_call(const struct tk_function *f, const i64 v[TK_HAND_MOST])
{
    __asm__ volatile("mov x9, x0\n\t"
                     "ldr x16, [x9, #16]\n\t"
                     "ldr x0, [x1, #0]\n\t"
                     "ldp x2, x3, [x1, #16]\n\t"
                     "ldp x4, x5, [x1, #32]\n\t"
                     "ldr x6, [x1, #48]\n\t"
                     "ldr x1, [x1, #8]\n\t"
                     "br x16\n\t");
}

/* The one way C calls Tinker: f handed `count` values (up to
 * TK_HAND_MOST), each with a reference of its own, their shapes in
 * `shapes` (NULL for an int or bool). f may take fewer, as TypeScript allows; the ones it doesn't take
 * are given up here, so nothing leaks. The caller's file and line are put
 * back after, so a stop later names the caller's line. */
i64 tk_rt_hand(const struct tk_function *f, const i64 *values, const struct tk_shape *const *shapes, i64 count)
{
    i64 v[TK_HAND_MOST] = { 0 };
    for (i64 i = 0; i < count; i++) {
        if (i < f->inputs)
            v[i] = values[i];
        else
            tk_rt_release_as(values[i], shapes[i]);
    }
    struct tk_where here = tk_rt_where;
    i64 r = tk_rt_call(f, v);
    tk_rt_where = here;
    return r;
}

/* f(item, index, list) for item i of l, as JavaScript's filter, map, find
 * and the rest hand them: the item and the list each given a reference. */
i64 tk_rt_ask(const struct tk_function *f, struct tk_list *l, i64 i)
{
    const struct tk_shape *shapes[3] = { l->shape->parts[0], NULL, l->shape };
    i64 values[3] = { l->items[i], i, (i64)l };
    tk_rt_retain_as(values[0], shapes[0]);
    tk_rt_retain_as(values[2], shapes[2]);
    return tk_rt_hand(f, values, shapes, 3);
}

/* list.filter(f): the items f says true to, in order. */
struct tk_list *tk_rt_list_filter(struct tk_list *l, struct tk_function *f)
{
    struct tk_list *out = tk_rt_list_new(l->shape, 0);
    for (i64 i = 0; i < l->len; i++) {
        if (tk_rt_ask(f, l, i)) {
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
        out->items[i] = tk_rt_ask(f, l, i);
    tk_rt_release(l);
    tk_rt_release(f);
    return out;
}

/* list.reduce(f, start): f(sum, item, index, list) for each item in
 * turn, each given the last one's result, the first given start. f takes
 * over the sum it's handed and gives back a new one, of shape `sum`. */
i64 tk_rt_list_reduce(struct tk_list *l, struct tk_function *f, i64 start, const struct tk_shape *sum_shape)
{
    i64 sum = start;
    const struct tk_shape *shapes[4] = { sum_shape, l->shape->parts[0], NULL, l->shape };
    for (i64 i = 0; i < l->len; i++) {
        i64 values[4] = { sum, l->items[i], i, (i64)l };
        tk_rt_retain_as(values[1], shapes[1]);
        tk_rt_retain_as(values[3], shapes[3]);
        sum = tk_rt_hand(f, values, shapes, 4);
    }
    tk_rt_release(l);
    tk_rt_release(f);
    return sum;
}
