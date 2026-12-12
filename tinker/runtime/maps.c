/* Tinker's maps (docs/tinker-spec.md, "Before Tinker is written in
 * Tinker", piece 4): Map<K, V>, keys strings or ints. A value, as a list
 * is: a change to a map that's shared copies it first; one held only here
 * changes where it is. Its entries stay in the order their keys were
 * first added, as JavaScript's Map keeps them, and a table of where each
 * key is, found by its hash, keeps m[k] quick however big it grows. */

#include "runtime.h"
#include "gs.h"
#include <stdlib.h>
#include <string.h>

static const struct tk_shape *key_shape(const struct tk_map *m)
{
    return m->shape->parts[0];
}

static const struct tk_shape *value_shape(const struct tk_map *m)
{
    return m->shape->parts[1];
}

/* Keys that are strings (else ints, with no shape). */
static bool text_keys(const struct tk_map *m)
{
    return key_shape(m) != NULL;
}

static u64 hash_of(const struct tk_map *m, i64 key)
{
    if (text_keys(m)) {                         /* FNV-1a */
        const struct tk_string *s = (const void *)key;
        u64 h = 0xCBF29CE484222325ull;
        for (i64 i = 0; i < s->len; i++)
            h = (h ^ (u8)s->bytes[i]) * 0x100000001B3ull;
        return h;
    }
    u64 h = (u64)key;                           /* splitmix64's mixing */
    h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
    h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
    return h ^ (h >> 31);
}

static bool same_key(const struct tk_map *m, i64 a, i64 b)
{
    if (!text_keys(m))
        return a == b;
    const struct tk_string *s = (const void *)a, *t = (const void *)b;
    return s->len == t->len && memcmp(s->bytes, t->bytes, (usize)s->len) == 0;
}

/* Where key is among the entries, or -1. *slot: its place in the table, or
 * the empty one where it would go (-1 if there's no table yet). */
static i64 find(const struct tk_map *m, i64 key, u64 h, i64 *slot)
{
    *slot = -1;
    if (!m->slots)
        return -1;
    u64 mask = (u64)m->slots - 1;
    for (u64 i = h & mask;; i = (i + 1) & mask) {     /* the table always has an empty slot */
        i64 e = m->table[i];
        if (!e || (m->entries[e - 1].hash == h && same_key(m, m->entries[e - 1].key, key))) {
            *slot = (i64)i;
            return e - 1;
        }
    }
}

static void *room(usize bytes)
{
    void *p = malloc(bytes ? bytes : 1);
    if (!p)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    return p;
}

struct tk_map *tk_rt_map_new(const struct tk_shape *shape)
{
    struct tk_map *m = room(sizeof(*m));
    *m = (struct tk_map){ .count = 1, .shape = shape };
    return m;
}

/* The table made again, `slots` big, from the entries. */
static void retable(struct tk_map *m, i64 slots)
{
    free(m->table);
    m->table = room((usize)slots * sizeof(*m->table));
    memset(m->table, 0, (usize)slots * sizeof(*m->table));
    m->slots = slots;
    u64 mask = (u64)slots - 1;
    for (i64 e = 0; e < m->len; e++) {
        u64 i = m->entries[e].hash & mask;
        while (m->table[i])
            i = (i + 1) & mask;
        m->table[i] = e + 1;
    }
}

/* A new key at the end, which isn't in m already; m held only here. The
 * entry and the table each double when full, so adding stays quick. */
static struct tk_entry *add(struct tk_map *m, i64 key, i64 value, u64 h)
{
    if (m->len == m->room) {
        i64 more = m->room ? m->room * 2 : 8;
        struct tk_entry *e = realloc(m->entries, (usize)more * sizeof(*e));
        if (!e)
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        m->entries = e;
        m->room = more;
    }
    if ((m->len + 1) * 2 > m->slots)
        retable(m, m->slots ? m->slots * 2 : 16);
    i64 slot;
    find(m, key, h, &slot);
    m->table[slot] = m->len + 1;
    struct tk_entry *e = &m->entries[m->len++];
    *e = (struct tk_entry){ key, value, h };
    return e;
}

/* m's own copy, each key and value one more reference; m's reference is
 * given up. */
static struct tk_map *copy(struct tk_map *m)
{
    struct tk_map *c = tk_rt_map_new(m->shape);
    c->len = c->room = m->len;
    c->entries = room((usize)m->len * sizeof(*c->entries));
    memcpy(c->entries, m->entries, (usize)m->len * sizeof(*c->entries));
    for (i64 e = 0; e < m->len; e++) {
        tk_rt_retain_as(c->entries[e].key, key_shape(m));
        tk_rt_retain_as(c->entries[e].value, value_shape(m));
    }
    if (m->slots) {
        c->slots = m->slots;
        c->table = room((usize)m->slots * sizeof(*c->table));
        memcpy(c->table, m->table, (usize)m->slots * sizeof(*c->table));
    }
    tk_rt_release(m);
    return c;
}

void tk_rt_free_map(struct tk_map *m)
{
    for (i64 e = 0; e < m->len; e++) {
        tk_rt_release_as(m->entries[e].key, key_shape(m));
        tk_rt_release_as(m->entries[e].value, value_shape(m));
    }
    free(m->entries);
    free(m->table);
    free(m);
}

struct tk_two tk_rt_map_get(struct tk_map *m, i64 key)
{
    struct tk_two r = { 0, 0 };
    i64 slot, e = find(m, key, hash_of(m, key), &slot);
    if (e >= 0) {
        r.a = m->entries[e].value;
        r.b = 1;
        tk_rt_retain_as(r.a, value_shape(m));
    }
    tk_rt_release_as(key, key_shape(m));
    tk_rt_release(m);
    return r;
}

/* For m[k] = v and m[k] += v: as tk_rt_list_slot, the map in *holder made
 * held only there first. A key that isn't there is added at the end,
 * holding `empty` (0 for =, as the place is set straight after; the empty
 * value for +=, Paul's choice). Takes key's and empty's references. */
i64 *tk_rt_map_slot(struct tk_map **holder, i64 key, i64 empty)
{
    struct tk_map *m = *holder;
    if (m->count != 1)
        *holder = m = copy(m);
    u64 h = hash_of(m, key);
    i64 slot, e = find(m, key, h, &slot);
    if (e >= 0) {
        tk_rt_release_as(key, key_shape(m));
        tk_rt_release_as(empty, value_shape(m));
        return &m->entries[e].value;
    }
    return &add(m, key, empty, h)->value;
}

i64 tk_rt_map_size(struct tk_map *m)
{
    i64 n = m->len;
    tk_rt_release(m);
    return n;
}

i64 tk_rt_map_has(struct tk_map *m, i64 key, i64 given)
{
    (void)given;
    i64 slot;
    bool there = find(m, key, hash_of(m, key), &slot) >= 0;
    tk_rt_release_as(key, key_shape(m));
    tk_rt_release(m);
    return there;
}

/* Its keys, or its values, as a list, in the order the keys were added. */
static struct tk_list *listed(struct tk_map *m, bool values)
{
    const struct tk_shape *shape = values ? value_shape(m) : key_shape(m);
    struct tk_list *l = tk_rt_list_new(m->shape->parts[values ? 3 : 2], m->len);
    for (i64 e = 0; e < m->len; e++) {
        l->items[e] = values ? m->entries[e].value : m->entries[e].key;
        tk_rt_retain_as(l->items[e], shape);
    }
    tk_rt_release(m);
    return l;
}

struct tk_list *tk_rt_map_keys(struct tk_map *m, i64 given)
{
    (void)given;
    return listed(m, false);
}

struct tk_list *tk_rt_map_values(struct tk_map *m, i64 given)
{
    (void)given;
    return listed(m, true);
}

/* A new map without key, the rest in the same order. */
struct tk_map *tk_rt_map_without(struct tk_map *m, i64 key, i64 given)
{
    (void)given;
    i64 slot, gone = find(m, key, hash_of(m, key), &slot);
    tk_rt_release_as(key, key_shape(m));
    if (gone < 0)
        return m;
    struct tk_map *r = tk_rt_map_new(m->shape);
    for (i64 e = 0; e < m->len; e++) {
        if (e == gone)
            continue;
        struct tk_entry *x = &m->entries[e];
        tk_rt_retain_as(x->key, key_shape(m));
        tk_rt_retain_as(x->value, value_shape(m));
        add(r, x->key, x->value, x->hash);
    }
    tk_rt_release(m);
    return r;
}

/* The same keys, each with the same value, in any order. */
bool tk_rt_map_same(const struct tk_map *a, const struct tk_map *b)
{
    if (a->len != b->len)
        return false;
    for (i64 e = 0; e < a->len; e++) {
        const struct tk_entry *x = &a->entries[e];
        i64 slot, f = find(b, x->key, x->hash, &slot);
        if (f < 0 || !tk_rt_same(x->value, b->entries[f].value, value_shape(a)))
            return false;
    }
    return true;
}
