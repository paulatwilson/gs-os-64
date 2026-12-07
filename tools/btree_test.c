/* Tests common/btree.c on the Mac: random puts, deletes, gets and seeks,
 * each checked against a plain sorted list, with btree_check throughout;
 * then damaged copies, which must give errors, never crash.
 *
 *   cc -g -O1 -fsanitize=address,undefined -Icommon/include \
 *      tools/btree_test.c common/btree.c -o build/btree_test
 *   build/btree_test [operations] [seed]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "btree.h"

/* ---- A store in memory ---- */

struct mem {
    u8 *pages;
    u32 count;
};

static int mem_read(void *ctx, u32 page, void *buf)
{
    struct mem *m = ctx;
    if (page >= m->count)
        return BTREE_ERR_IO;
    memcpy(buf, m->pages + (usize)page * BTREE_PAGE, BTREE_PAGE);
    return BTREE_OK;
}

static int mem_write(void *ctx, u32 page, const void *buf)
{
    struct mem *m = ctx;
    if (page >= m->count)
        return BTREE_ERR_IO;
    memcpy(m->pages + (usize)page * BTREE_PAGE, buf, BTREE_PAGE);
    return BTREE_OK;
}

static int mem_grow(void *ctx, u32 *page)
{
    struct mem *m = ctx;
    m->pages = realloc(m->pages, (usize)(m->count + 1) * BTREE_PAGE);
    memset(m->pages + (usize)m->count * BTREE_PAGE, 0xee, BTREE_PAGE);
    *page = m->count++;
    return BTREE_OK;
}

/* ---- The plain list it's checked against ---- */

struct rec {
    u8 key[BTREE_KEY_MAX];
    u32 klen;
    u8 value[BTREE_RECORD_MAX];
    u32 vlen;
};

static struct rec *list;
static usize used, room;
static btree_compare order;

static int bytes(void *ctx, const u8 *a, usize al, const u8 *b, usize bl)
{
    (void)ctx;
    int c = memcmp(a, b, al < bl ? al : bl);
    return c ? (c < 0 ? -1 : 1) : (al < bl ? -1 : al > bl);
}

/* As gsdb sorts: ignoring capitals first, then exactly. */
static int nocase(void *ctx, const u8 *a, usize al, const u8 *b, usize bl)
{
    (void)ctx;
    for (usize i = 0; i < al && i < bl; i++) {
        int x = (a[i] >= 'A' && a[i] <= 'Z') ? a[i] + 32 : a[i];
        int y = (b[i] >= 'A' && b[i] <= 'Z') ? b[i] + 32 : b[i];
        if (x != y)
            return x < y ? -1 : 1;
    }
    if (al != bl)
        return al < bl ? -1 : 1;
    return bytes(NULL, a, al, b, bl);
}

static long find(const u8 *key, u32 klen, bool *same)
{
    usize lo = 0, hi = used;
    while (lo < hi) {
        usize mid = (lo + hi) / 2;
        if (order(NULL, list[mid].key, list[mid].klen, key, klen) < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    *same = lo < used && order(NULL, list[lo].key, list[lo].klen, key, klen) == 0;
    return (long)lo;
}

/* ---- Random keys and values ---- */

static u32 rnd(u32 n) { return (u32)(random() % n); }

static u32 make_key(u8 *k)
{
    /* Mostly short keys from a small alphabet (so they repeat and share
     * starts), sometimes long ones, sometimes 16-byte ids. */
    u32 shape = rnd(10), len;
    if (shape < 6) {
        len = 1 + rnd(12);
        for (u32 i = 0; i < len; i++)
            k[i] = "abcABC01xyz"[rnd(11)];
    } else if (shape < 8) {
        len = 17;
        k[0] = (u8)rnd(2);
        for (u32 i = 1; i < len; i++)
            k[i] = (u8)rnd(256);
    } else {
        len = 1 + rnd(BTREE_KEY_MAX);
        for (u32 i = 0; i < len; i++)
            k[i] = (u8)(32 + rnd(90));
    }
    return len;
}

static u32 make_value(u8 *v, u32 klen)
{
    u32 most = BTREE_RECORD_MAX - klen, len;
    u32 shape = rnd(10);
    len = shape < 7 ? rnd(40 < most ? 40 : most + 1) : rnd(most + 1);
    for (u32 i = 0; i < len; i++)
        v[i] = (u8)rnd(256);
    return len;
}

static void fail(const char *what, long op)
{
    printf("FAIL at operation %ld: %s\n", op, what);
    exit(1);
}

static u8 seen[1 << 16];

static void check_all(struct btree *t, long op)
{
    int err = btree_check(t, seen, sizeof(seen));
    if (err) {
        printf("btree_check: %d\n", err);
        fail("check", op);
    }
    if (btree_count(t) != used)
        fail("count", op);
    /* Every record, in order, by seeking. */
    static struct btree_item it;
    usize i = 0;
    int r = btree_seek(t, NULL, 0, false, &it);
    while (r == BTREE_OK) {
        if (i >= used || it.key_len != list[i].klen || memcmp(it.key, list[i].key, it.key_len) ||
            it.value_len != list[i].vlen || memcmp(it.value, list[i].value, it.value_len))
            fail("walk", op);
        i++;
        r = btree_seek(t, it.key, it.key_len, true, &it);
    }
    if (r != BTREE_ERR_NOT_FOUND || i != used)
        fail("walk end", op);
}

static struct btree t;      /* about 18 KB */

static void run(long ops, btree_compare cmp, const char *name)
{
    struct mem m = { 0 };
    used = 0;
    order = cmp;
    static struct btree_store store;
    store = (struct btree_store){ &m, mem_read, mem_write, mem_grow };
    if (btree_create(&t, &store, cmp, NULL))
        fail("create", 0);
    static struct btree_item it;
    u8 key[BTREE_KEY_MAX + 1], value[BTREE_RECORD_MAX + 1];
    long adds = 0, dels = 0, most = 0, deepest = 0;

    for (long op = 1; op <= ops; op++) {
        /* Grow for a while, then shrink, then grow again, so pages are
         * joined and spare pages used again. */
        long phase = (op / (ops / 6 + 1)) % 3;
        u32 roll = rnd(100);
        u32 klen;
        bool same;
        if (roll < (phase == 1 ? 25u : 60u)) {
            klen = make_key(key);
            u32 vlen = make_value(value, klen);
            int how = 1 + (int)rnd(3);
            long at = find(key, klen, &same);
            int r = btree_put(&t, key, klen, value, vlen, how);
            int want = (same && how == BTREE_ADD) ? BTREE_ERR_EXISTS
                     : (!same && how == BTREE_REPLACE) ? BTREE_ERR_NOT_FOUND : BTREE_OK;
            if (r != want) {
                printf("put %d gave %d, wanted %d\n", how, r, want);
                fail("put", op);
            }
            if (r == BTREE_OK) {
                if (!same) {
                    if (used == room)
                        list = realloc(list, (room = room ? room * 2 : 256) * sizeof(*list));
                    memmove(&list[at + 1], &list[at], (used - (usize)at) * sizeof(*list));
                    used++;
                    adds++;
                }
                memcpy(list[at].key, key, klen);
                list[at].klen = klen;
                memcpy(list[at].value, value, vlen);
                list[at].vlen = vlen;
            }
        } else if (roll < 90) {
            /* Delete: usually a key that's there. */
            if (used && rnd(4)) {
                struct rec *x = &list[rnd((u32)used)];
                klen = x->klen;
                memcpy(key, x->key, klen);
            } else {
                klen = make_key(key);
            }
            long at = find(key, klen, &same);
            int r = btree_delete(&t, key, klen);
            if (r != (same ? BTREE_OK : BTREE_ERR_NOT_FOUND))
                fail("delete", op);
            if (same) {
                memmove(&list[at], &list[at + 1], (used - (usize)at - 1) * sizeof(*list));
                used--;
                dels++;
            }
        } else {
            /* Get and seek, at keys there and not there. */
            if (used && rnd(2)) {
                struct rec *x = &list[rnd((u32)used)];
                klen = x->klen;
                memcpy(key, x->key, klen);
            } else {
                klen = make_key(key);
            }
            long at = find(key, klen, &same);
            int r = btree_get(&t, key, klen, &it);
            if (same ? (r || it.value_len != list[at].vlen ||
                        memcmp(it.value, list[at].value, it.value_len))
                     : r != BTREE_ERR_NOT_FOUND)
                fail("get", op);
            bool after = rnd(2);
            long want = at + (same && after);
            r = btree_seek(&t, key, klen, after, &it);
            if (want >= (long)used ? r != BTREE_ERR_NOT_FOUND
                                   : (r || it.key_len != list[want].klen ||
                                      memcmp(it.key, list[want].key, it.key_len)))
                fail("seek", op);
        }
        if ((long)used > most)
            most = (long)used;
        if ((long)t.depth > deepest)
            deepest = t.depth;
        if (op % 5000 == 0) {
            check_all(&t, op);
            /* Open it again from the store, as after a restart. */
            if (btree_open(&t, &store, cmp, NULL))
                fail("reopen", op);
        }
    }
    check_all(&t, ops);

    /* Empty it completely: back to one empty leaf. */
    while (used) {
        if (btree_delete(&t, list[used - 1].key, list[used - 1].klen))
            fail("emptying", ops);
        used--;
    }
    check_all(&t, ops);
    if (t.depth != 1)
        fail("depth after emptying", ops);
    printf("%s: %ld operations, %ld added, %ld deleted, most %ld records, "
           "deepest %ld, %u pages; emptied to depth %u: OK\n",
           name, ops, adds, dels, most, deepest, m.count, t.depth);

    /* ---- Damage: fill it again, then spoil copies at random ---- */
    u32 klen;
    order = cmp;
    for (int i = 0; i < 20000; i++) {
        klen = make_key(key);
        btree_put(&t, key, klen, value, make_value(value, klen), BTREE_SET);
    }
    u32 good_count = m.count;
    u8 *good = malloc((usize)m.count * BTREE_PAGE);
    memcpy(good, m.pages, (usize)m.count * BTREE_PAGE);
    long errors = 0, fine = 0;
    for (int round = 0; round < 3000; round++) {
        m.count = good_count;
        memcpy(m.pages, good, (usize)m.count * BTREE_PAGE);
        for (int hits = 1 + (int)rnd(8); hits; hits--) {
            usize at = (usize)rnd(m.count) * BTREE_PAGE + rnd(BTREE_PAGE);
            m.pages[at] = rnd(3) ? (u8)rnd(256) : (u8)(m.pages[at] ^ (1u << rnd(8)));
        }
        if (btree_open(&t, &store, cmp, NULL)) {
            errors++;
            continue;
        }
        int bad = 0;
        for (int k = 0; k < 40; k++) {
            klen = make_key(key);
            int r;
            switch (rnd(4)) {
            case 0: r = btree_get(&t, key, klen, &it); break;
            case 1: r = btree_seek(&t, key, klen, rnd(2), &it); break;
            case 2: r = btree_put(&t, key, klen, value, make_value(value, klen), BTREE_SET); break;
            default: r = btree_delete(&t, key, klen); break;
            }
            bad |= r == BTREE_ERR_DAMAGED;
        }
        bad |= btree_check(&t, seen, sizeof(seen)) != BTREE_OK;
        bad ? errors++ : fine++;
    }
    printf("%s: 3000 damaged copies: %ld found damaged, %ld unharmed (no crash)\n",
           name, errors, fine);
    free(good);
    free(m.pages);
}

int main(int argc, char **argv)
{
    long ops = argc > 1 ? atol(argv[1]) : 300000;
    srandom(argc > 2 ? (unsigned)atoi(argv[2]) : 1);
    run(ops, bytes, "bytes");
    run(ops, nocase, "no capitals first");
    /* Too long or empty keys are refused. */
    u8 k[BTREE_KEY_MAX + 2] = { 1 }, v[BTREE_RECORD_MAX + 1] = { 0 };
    struct mem m = { 0 };
    struct btree_store s = { &m, mem_read, mem_write, mem_grow };
    btree_create(&t, &s, NULL, NULL);
    if (btree_put(&t, k, 0, v, 1, BTREE_SET) != BTREE_ERR_TOO_BIG ||
        btree_put(&t, k, BTREE_KEY_MAX + 1, v, 1, BTREE_SET) != BTREE_ERR_TOO_BIG ||
        btree_put(&t, k, 10, v, BTREE_RECORD_MAX - 9, BTREE_SET) != BTREE_ERR_TOO_BIG ||
        btree_put(&t, k, 10, v, BTREE_RECORD_MAX - 10, BTREE_SET) != BTREE_OK)
        fail("limits", 0);
    printf("limits: OK\n");
    free(m.pages);
    return 0;
}
