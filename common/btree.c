/* A B-tree: see btree.h.
 *
 * Page 0:   "GSBTREE1", then the root, the first spare page, how many
 *           pages, how deep, and how many records.
 * A node:   16 bytes of heading (kind, count, where its records start,
 *           bytes of records in use, and a branch's first child), then a
 *           table of 2-byte places, one per record in key order. The
 *           records fill the page from its end: key length, value length,
 *           key, value. A branch's value is the 4-byte page of the child
 *           holding keys at or after its key; keys before its first
 *           record are in its first child.
 * A spare page starts with the next spare page (0: none).
 *
 * Inserting splits a full node in two by bytes and passes the first key
 * of the right half up. Deleting joins a node under a quarter full with a
 * neighbour when both fit in one page; otherwise a thin node is left. */

#include "btree.h"

#define HEAD       16
#define LEAF       1
#define BRANCH     2
#define ROOM       (BTREE_PAGE - HEAD)
#define SPARE_MAGIC 0x45524150u         /* "PARE" */

static const u8 magic[8] = { 'G', 'S', 'B', 'T', 'R', 'E', 'E', '1' };

/* ---- Bytes ---- */

static u32 rd16(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8; }
static u32 rd32(const u8 *p) { return rd16(p) | rd16(p + 2) << 16; }
static u64 rd64(const u8 *p) { return (u64)rd32(p) | (u64)rd32(p + 4) << 32; }
static void wr16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static void wr32(u8 *p, u32 v) { wr16(p, v); wr16(p + 2, v >> 16); }
static void wr64(u8 *p, u64 v) { wr32(p, (u32)v); wr32(p + 4, (u32)(v >> 32)); }

static void copy(u8 *dst, const u8 *src, usize n)
{
    if (dst < src)
        for (usize i = 0; i < n; i++)
            dst[i] = src[i];
    else
        while (n--)
            dst[n] = src[n];
}

static void clear(u8 *p, usize n)
{
    while (n--)
        p[n] = 0;
}

static int bytes_compare(void *ctx, const u8 *a, usize alen, const u8 *b, usize blen)
{
    (void)ctx;
    for (usize i = 0; i < alen && i < blen; i++)
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    return alen < blen ? -1 : alen > blen;
}

static int cmp(struct btree *t, const u8 *a, usize alen, const u8 *b, usize blen)
{
    return t->compare(t->compare_ctx, a, alen, b, blen);
}

/* ---- One node ---- */

static u32 kind(const u8 *n)     { return n[0]; }
static u32 count(const u8 *n)    { return rd16(n + 2); }
static u32 high(const u8 *n)     { return rd16(n + 4); }
static u32 used(const u8 *n)     { return rd16(n + 6); }
static u32 first(const u8 *n)    { return rd32(n + 8); }
static u32 place(const u8 *n, u32 i) { return rd16(n + HEAD + 2 * i); }

static const u8 *rec(const u8 *n, u32 i) { return n + place(n, i); }
static u32 rec_klen(const u8 *r)  { return rd16(r); }
static u32 rec_vlen(const u8 *r)  { return rd16(r + 2); }
static const u8 *rec_key(const u8 *r) { return r + 4; }
static const u8 *rec_value(const u8 *r) { return r + 4 + rec_klen(r); }
static u32 rec_size(const u8 *r)  { return 4 + rec_klen(r) + rec_vlen(r); }
static u32 child(const u8 *n, i32 i) { return i < 0 ? first(n) : rd32(rec_value(rec(n, (u32)i))); }

/* Bytes in use: the records and their places. */
static u32 fill(const u8 *n) { return used(n) + 2 * count(n); }

static void node_init(u8 *n, u32 k, u32 first_child)
{
    clear(n, BTREE_PAGE);
    n[0] = (u8)k;
    wr16(n + 4, BTREE_PAGE);
    wr32(n + 8, first_child);
}

/* Never trust a page from the disk. */
static bool node_ok(const struct btree *t, const u8 *n)
{
    u32 k = kind(n), c = count(n), h = high(n);
    if ((k != LEAF && k != BRANCH) || HEAD + 2 * c > h || h > BTREE_PAGE)
        return false;
    if (k == BRANCH && (first(n) == 0 || first(n) >= t->pages))
        return false;
    u32 total = 0;
    for (u32 i = 0; i < c; i++) {
        u32 at = place(n, i);
        if (at < h || at + 4 > BTREE_PAGE)
            return false;
        const u8 *r = n + at;
        u32 kl = rec_klen(r), vl = rec_vlen(r);
        if (kl == 0 || kl > BTREE_KEY_MAX || 4 + kl + vl > BTREE_PAGE - at ||
            kl + vl > BTREE_RECORD_MAX || (k == BRANCH && vl != 4))
            return false;
        if (k == BRANCH) {
            u32 ch = rd32(rec_value(r));
            if (ch == 0 || ch >= t->pages)
                return false;
        }
        total += 4 + kl + vl;
    }
    return total == used(n) && total <= BTREE_PAGE - h;
}

static int load(struct btree *t, u32 page, u8 *n)
{
    if (page == 0 || page >= t->pages)
        return BTREE_ERR_DAMAGED;
    int err = t->store->read(t->store->ctx, page, n);
    if (err)
        return err;
    return node_ok(t, n) ? BTREE_OK : BTREE_ERR_DAMAGED;
}

static int save(struct btree *t, u32 page, const u8 *n)
{
    return t->store->write(t->store->ctx, page, n);
}

/* Gather the records at the end of the page, so all the free room is
 * one gap. */
static void compact(struct btree *t, u8 *n)
{
    u8 *w = t->work;
    copy(w, n, BTREE_PAGE);
    u32 h = BTREE_PAGE;
    for (u32 i = 0; i < count(n); i++) {
        const u8 *r = rec(w, i);
        u32 size = rec_size(r);
        h -= size;
        copy(n + h, r, size);
        wr16(n + HEAD + 2 * i, h);
    }
    wr16(n + 4, h);
}

/* Put a record in at place i, if it fits. */
static bool node_insert(struct btree *t, u8 *n, u32 i, const u8 *key, u32 klen,
                        const u8 *value, u32 vlen)
{
    u32 size = 4 + klen + vlen, c = count(n);
    if (fill(n) + size + 2 > ROOM)
        return false;
    if (high(n) < HEAD + 2 * (c + 1) + size)
        compact(t, n);
    u32 h = high(n) - size;
    wr16(n + h, klen);
    wr16(n + h + 2, vlen);
    copy(n + h + 4, key, klen);
    copy(n + h + 4 + klen, value, vlen);
    copy(n + HEAD + 2 * (i + 1), n + HEAD + 2 * i, 2 * (c - i));
    wr16(n + HEAD + 2 * i, h);
    wr16(n + 2, c + 1);
    wr16(n + 4, h);
    wr16(n + 6, used(n) + size);
    return true;
}

static void node_remove(u8 *n, u32 i)
{
    u32 c = count(n);
    wr16(n + 6, used(n) - rec_size(rec(n, i)));
    copy(n + HEAD + 2 * i, n + HEAD + 2 * (i + 1), 2 * (c - i - 1));
    wr16(n + 2, c - 1);
    if (c == 1)
        wr16(n + 4, BTREE_PAGE);
}

/* The first place whose key is at or after `key` (after it, if `after`),
 * and whether it's the same key. */
static u32 search(struct btree *t, const u8 *n, const u8 *key, usize klen, bool after,
                  bool *same)
{
    u32 lo = 0, hi = count(n);
    *same = false;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        const u8 *r = rec(n, mid);
        int c = cmp(t, rec_key(r), rec_klen(r), key, klen);
        if (c == 0 && !after)
            *same = true;
        if (c < 0 || (c == 0 && after))
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

/* Which child of a branch holds `key`: -1 for its first child. */
static i32 branch_child(struct btree *t, const u8 *n, const u8 *key, usize klen)
{
    bool same;
    return (i32)search(t, n, key, klen, true, &same) - 1;
}

/* ---- Page 0 and spare pages ---- */

static int save_head(struct btree *t)
{
    u8 *p = t->page[2];
    clear(p, BTREE_PAGE);
    copy(p, magic, 8);
    wr32(p + 8, t->root);
    wr32(p + 12, t->free);
    wr32(p + 16, t->pages);
    wr32(p + 20, t->depth);
    wr64(p + 24, t->count);
    return save(t, 0, p);
}

static int new_page(struct btree *t, u32 *page)
{
    if (t->free) {
        u8 *p = t->work;
        u32 at = t->free;
        int err = t->store->read(t->store->ctx, at, p);
        if (err)
            return err;
        u32 next = rd32(p);
        if (rd32(p + 4) != SPARE_MAGIC || next >= t->pages)
            return BTREE_ERR_DAMAGED;
        t->free = next;
        *page = at;
        return BTREE_OK;
    }
    int err = t->store->grow(t->store->ctx, page);
    if (err)
        return err;
    if (*page != t->pages)
        return BTREE_ERR_DAMAGED;
    t->pages++;
    return BTREE_OK;
}

static int free_page(struct btree *t, u32 page)
{
    u8 *p = t->work;
    clear(p, BTREE_PAGE);
    wr32(p, t->free);
    wr32(p + 4, SPARE_MAGIC);
    t->free = page;
    return save(t, page, p);
}

/* ---- Opening ---- */

static void setup(struct btree *t, const struct btree_store *store, btree_compare compare,
                  void *ctx)
{
    t->store = store;
    t->compare = compare ? compare : bytes_compare;
    t->compare_ctx = ctx;
}

int btree_create(struct btree *t, const struct btree_store *store, btree_compare compare,
                 void *compare_ctx)
{
    setup(t, store, compare, compare_ctx);
    u32 p0, p1;
    int err;
    if ((err = store->grow(store->ctx, &p0)) || (err = store->grow(store->ctx, &p1)))
        return err;
    if (p0 != 0 || p1 != 1)
        return BTREE_ERR_DAMAGED;
    t->root = 1;
    t->free = 0;
    t->pages = 2;
    t->depth = 1;
    t->count = 0;
    node_init(t->page[0], LEAF, 0);
    if ((err = save(t, 1, t->page[0])))
        return err;
    return save_head(t);
}

int btree_open(struct btree *t, const struct btree_store *store, btree_compare compare,
               void *compare_ctx)
{
    setup(t, store, compare, compare_ctx);
    u8 *p = t->page[2];
    int err = store->read(store->ctx, 0, p);
    if (err)
        return err;
    for (int i = 0; i < 8; i++)
        if (p[i] != magic[i])
            return BTREE_ERR_DAMAGED;
    t->root = rd32(p + 8);
    t->free = rd32(p + 12);
    t->pages = rd32(p + 16);
    t->depth = rd32(p + 20);
    t->count = rd64(p + 24);
    if (t->pages < 2 || t->root == 0 || t->root >= t->pages || t->free >= t->pages ||
        t->depth == 0 || t->depth > BTREE_DEPTH_MAX)
        return BTREE_ERR_DAMAGED;
    return BTREE_OK;
}

u64 btree_count(const struct btree *t) { return t->count; }

/* ---- Finding ---- */

struct step {
    u32 page;
    i32 child;                       /* the child taken: -1 for the first */
};

/* Down to the leaf for `key` (into page[0]), noting the way. */
static int descend(struct btree *t, const u8 *key, usize klen, struct step *path)
{
    u32 page = t->root;
    for (u32 d = 0;; d++) {
        int err = load(t, page, t->page[0]);
        if (err)
            return err;
        u8 *n = t->page[0];
        bool leaf = kind(n) == LEAF;
        if (leaf != (d == t->depth - 1))
            return BTREE_ERR_DAMAGED;    /* every leaf is as deep */
        path[d].page = page;
        path[d].child = -1;
        if (leaf)
            return BTREE_OK;
        path[d].child = branch_child(t, n, key, klen);
        page = child(n, path[d].child);
    }
}

static void item_from(struct btree_item *out, const u8 *r)
{
    out->key_len = (u16)rec_klen(r);
    out->value_len = (u16)rec_vlen(r);
    copy(out->key, rec_key(r), rec_klen(r));
    copy(out->value, rec_value(r), rec_vlen(r));
}

static bool key_ok(usize klen) { return klen > 0 && klen <= BTREE_KEY_MAX; }

int btree_get(struct btree *t, const void *key, usize klen, struct btree_item *out)
{
    if (!key_ok(klen))
        return BTREE_ERR_TOO_BIG;
    struct step path[BTREE_DEPTH_MAX];
    int err = descend(t, key, klen, path);
    if (err)
        return err;
    bool same;
    u32 i = search(t, t->page[0], key, klen, false, &same);
    if (!same)
        return BTREE_ERR_NOT_FOUND;
    item_from(out, rec(t->page[0], i));
    return BTREE_OK;
}

int btree_seek(struct btree *t, const void *key, usize klen, bool after,
               struct btree_item *out)
{
    if (klen > BTREE_KEY_MAX)
        return BTREE_ERR_TOO_BIG;
    struct step path[BTREE_DEPTH_MAX];
    int err;
    u32 i;
    if (klen) {
        if ((err = descend(t, key, klen, path)))
            return err;
        bool same;
        i = search(t, t->page[0], key, klen, after, &same);
    } else {
        /* From the very start: the leftmost leaf. */
        u32 page = t->root;
        for (u32 d = 0; d < t->depth; d++) {
            if ((err = load(t, page, t->page[0])))
                return err;
            path[d].page = page;
            path[d].child = -1;
            if (kind(t->page[0]) == LEAF)
                break;
            page = first(t->page[0]);
        }
        if (kind(t->page[0]) != LEAF)
            return BTREE_ERR_DAMAGED;
        i = 0;
    }
    /* Past the end of this leaf: up to the first branch with a child
     * further right, then down its left side. */
    i32 d = (i32)t->depth - 1;
    while (i >= count(t->page[0])) {
        do {
            if (--d < 0)
                return BTREE_ERR_NOT_FOUND;
            if ((err = load(t, path[d].page, t->page[0])))
                return err;
        } while (path[d].child + 1 >= (i32)count(t->page[0]));
        path[d].child++;
        u32 page = child(t->page[0], path[d].child);
        while (d < (i32)t->depth - 1) {
            d++;
            if ((err = load(t, page, t->page[0])))
                return err;
            if ((kind(t->page[0]) == LEAF) != (d == (i32)t->depth - 1))
                return BTREE_ERR_DAMAGED;
            path[d].page = page;
            path[d].child = -1;
            page = first(t->page[0]);
        }
        i = 0;
    }
    item_from(out, rec(t->page[0], i));
    return BTREE_OK;
}

/* ---- Adding ---- */

/* Split full node `n` (page `page`, holding `count` records plus the new
 * one at place i) into itself and a new page. The key for the parent
 * goes into t->sep. */
static int split(struct btree *t, u8 *n, u32 page, u32 i, const u8 *key, u32 klen,
                 const u8 *value, u32 vlen, u32 *right_page, u32 *sep_len)
{
    /* The new page first: taking a spare one uses the working space. */
    int err = new_page(t, right_page);
    if (err)
        return err;

    /* Every record, the new one in its place, into the working space. */
    u32 c = count(n), total = 0, at = 0;
    for (u32 j = 0; j <= c; j++) {
        u32 size;
        if (j == i) {
            size = 4 + klen + vlen;
            wr16(t->work + at, klen);
            wr16(t->work + at + 2, vlen);
            copy(t->work + at + 4, key, klen);
            copy(t->work + at + 4 + klen, value, vlen);
        } else {
            const u8 *r = rec(n, j < i ? j : j - 1);
            size = rec_size(r);
            copy(t->work + at, r, size);
        }
        t->at[j] = (u16)at;
        at += size;
        total += size + 2;
    }
    u32 all = c + 1;
    bool leaf = kind(n) == LEAF;

    /* Where to cut: about half the bytes each side. A branch's middle
     * record goes up rather than staying, so each side keeps one. */
    u32 m = 0, left = 0;
    while (m < all - 1 && left + rec_size(t->work + t->at[m]) + 2 <= total / 2)
        left += rec_size(t->work + t->at[m++]) + 2;
    if (m == 0)
        m = 1;
    if (!leaf && m >= all - 1)
        m = all - 2;

    u8 *r = t->page[1];
    const u8 *mid = t->work + t->at[m];
    *sep_len = rec_klen(mid);
    copy(t->sep, rec_key(mid), rec_klen(mid));
    node_init(r, kind(n), leaf ? 0 : rd32(rec_value(mid)));
    node_init(n, leaf ? LEAF : BRANCH, leaf ? 0 : first(n));
    for (u32 j = 0; j < m; j++) {
        const u8 *x = t->work + t->at[j];
        node_insert(t, n, j, rec_key(x), rec_klen(x), rec_value(x), rec_vlen(x));
    }
    for (u32 j = leaf ? m : m + 1, k = 0; j < all; j++, k++) {
        const u8 *x = t->work + t->at[j];
        node_insert(t, r, k, rec_key(x), rec_klen(x), rec_value(x), rec_vlen(x));
    }
    if ((err = save(t, page, n)))
        return err;
    return save(t, *right_page, r);
}

int btree_put(struct btree *t, const void *key_in, usize klen, const void *value_in,
              usize vlen, int how)
{
    const u8 *key = key_in, *value = value_in;
    if (!key_ok(klen) || klen + vlen > BTREE_RECORD_MAX)
        return BTREE_ERR_TOO_BIG;
    struct step path[BTREE_DEPTH_MAX];
    int err = descend(t, key, klen, path);
    if (err)
        return err;
    u8 *n = t->page[0];
    bool same;
    u32 i = search(t, n, key, klen, false, &same);
    if (same && how == BTREE_ADD)
        return BTREE_ERR_EXISTS;
    if (!same && how == BTREE_REPLACE)
        return BTREE_ERR_NOT_FOUND;
    if (same)
        node_remove(n, i);
    else
        t->count++;

    /* Up the tree: insert, splitting while it doesn't fit. */
    u8 child_ref[4];
    for (i32 d = (i32)t->depth - 1;; d--) {
        u32 page = path[d].page;
        if (node_insert(t, n, i, key, (u32)klen, value, (u32)vlen)) {
            if ((err = save(t, page, n)))
                return err;
            return save_head(t);
        }
        u32 right, sep_len;
        if ((err = split(t, n, page, i, key, (u32)klen, value, (u32)vlen, &right, &sep_len)))
            return err;
        wr32(child_ref, right);
        key = t->sep;
        klen = sep_len;
        value = child_ref;
        vlen = 4;
        if (d == 0) {
            /* The root split: a new root above both halves. */
            u32 root;
            if (t->depth == BTREE_DEPTH_MAX)
                return BTREE_ERR_TOO_BIG;
            if ((err = new_page(t, &root)))
                return err;
            node_init(n, BRANCH, page);
            node_insert(t, n, 0, key, (u32)klen, value, 4);
            if ((err = save(t, root, n)))
                return err;
            t->root = root;
            t->depth++;
            return save_head(t);
        }
        if ((err = load(t, path[d - 1].page, n)))
            return err;
        i = (u32)(path[d - 1].child + 1);
    }
}

/* ---- Deleting ---- */

/* Join node `left` and its right-hand neighbour if both fit in one page:
 * parent page[2] has `right` as child sep_at. True if they were joined. */
static int join(struct btree *t, u32 left_page, u32 right_page, u32 sep_at, bool *joined)
{
    u8 *l = t->page[0], *r = t->page[1], *p = t->page[2];
    int err;
    *joined = false;
    if ((err = load(t, left_page, l)) || (err = load(t, right_page, r)))
        return err;
    if (kind(l) != kind(r))
        return BTREE_ERR_DAMAGED;
    bool leaf = kind(l) == LEAF;
    const u8 *s = rec(p, sep_at);
    u32 extra = leaf ? 0 : 4 + rec_klen(s) + 4 + 2;
    if (fill(l) + fill(r) + extra > ROOM)
        return BTREE_OK;                 /* too full to join: leave it thin */
    u32 c = count(l);
    if (!leaf) {
        /* The key between them comes down, pointing at right's first child. */
        u8 ref[4];
        wr32(ref, first(r));
        node_insert(t, l, c++, rec_key(s), rec_klen(s), ref, 4);
    }
    for (u32 j = 0; j < count(r); j++) {
        const u8 *x = rec(r, j);
        node_insert(t, l, c++, rec_key(x), rec_klen(x), rec_value(x), rec_vlen(x));
    }
    if ((err = save(t, left_page, l)) || (err = free_page(t, right_page)))
        return err;
    node_remove(p, sep_at);
    *joined = true;
    return BTREE_OK;
}

int btree_delete(struct btree *t, const void *key, usize klen)
{
    if (!key_ok(klen))
        return BTREE_ERR_TOO_BIG;
    struct step path[BTREE_DEPTH_MAX];
    int err = descend(t, key, klen, path);
    if (err)
        return err;
    u8 *n = t->page[0];
    bool same;
    u32 i = search(t, n, key, klen, false, &same);
    if (!same)
        return BTREE_ERR_NOT_FOUND;
    node_remove(n, i);
    if ((err = save(t, path[t->depth - 1].page, n)))
        return err;
    t->count--;

    /* Up the tree while a node is under a quarter full. */
    for (i32 d = (i32)t->depth - 1; d > 0; d--) {
        if ((err = load(t, path[d].page, n)))
            return err;
        if (fill(n) >= ROOM / 4)
            break;
        u8 *p = t->page[2];
        if ((err = load(t, path[d - 1].page, p)))
            return err;
        i32 c = path[d - 1].child;
        bool joined;
        if (c + 1 < (i32)count(p))
            err = join(t, child(p, c), child(p, c + 1), (u32)(c + 1), &joined);
        else if (c >= 0)
            err = join(t, child(p, c - 1), child(p, c), (u32)c, &joined);
        else
            break;                       /* an only child */
        if (err)
            return err;
        if (!joined)
            break;
        if ((err = save(t, path[d - 1].page, p)))
            return err;
    }

    /* A root branch left with one child: that child is the root now. */
    while (t->depth > 1) {
        if ((err = load(t, t->root, n)))
            return err;
        if (count(n) > 0)
            break;
        u32 old = t->root;
        t->root = first(n);
        t->depth--;
        if ((err = free_page(t, old)))
            return err;
    }
    return save_head(t);
}

/* ---- Checking ---- */

struct bound {
    u8 key[BTREE_KEY_MAX];
    u32 len;                             /* 0: no bound */
};

static bool mark(u8 *seen, usize size, u32 page)
{
    if (page / 8 >= size || (seen[page / 8] & (1u << (page % 8))))
        return false;
    seen[page / 8] |= (u8)(1u << (page % 8));
    return true;
}

/* Keys in this subtree must be at or after lo and before hi. */
static int check_node(struct btree *t, u32 page, u32 depth, const struct bound *lo,
                      const struct bound *hi, u8 *seen, usize size, u64 *records)
{
    u8 *n = t->page[0];
    int err = load(t, page, n);
    if (err)
        return err;
    if (!mark(seen, size, page) || (kind(n) == LEAF) != (depth == t->depth - 1))
        return BTREE_ERR_DAMAGED;
    u32 c = count(n);
    for (u32 i = 0; i < c; i++) {
        const u8 *r = rec(n, i);
        if (i && cmp(t, rec_key(rec(n, i - 1)), rec_klen(rec(n, i - 1)),
                     rec_key(r), rec_klen(r)) >= 0)
            return BTREE_ERR_DAMAGED;
        if ((lo->len && cmp(t, rec_key(r), rec_klen(r), lo->key, lo->len) < 0) ||
            (hi->len && cmp(t, rec_key(r), rec_klen(r), hi->key, hi->len) >= 0))
            return BTREE_ERR_DAMAGED;
    }
    if (kind(n) == LEAF) {
        *records += c;
        return BTREE_OK;
    }
    /* Each child, between its neighbouring keys. The node is read again
     * after each, since the child used the same page of memory. */
    struct bound a, b;
    for (i32 i = -1; i < (i32)c; i++) {
        if ((err = load(t, page, n)))
            return err;
        if (i < 0) {
            a = *lo;
        } else {
            a.len = rec_klen(rec(n, (u32)i));
            copy(a.key, rec_key(rec(n, (u32)i)), a.len);
        }
        if (i + 1 < (i32)c) {
            b.len = rec_klen(rec(n, (u32)(i + 1)));
            copy(b.key, rec_key(rec(n, (u32)(i + 1))), b.len);
        } else {
            b = *hi;
        }
        u32 ch = child(n, i);
        if ((err = check_node(t, ch, depth + 1, &a, &b, seen, size, records)))
            return err;
    }
    return BTREE_OK;
}

int btree_check(struct btree *t, u8 *seen, usize size)
{
    if (size < t->pages / 8 + 1)
        return BTREE_ERR_TOO_BIG;
    clear(seen, size);
    mark(seen, size, 0);
    struct bound none = { .len = 0 };
    u64 records = 0;
    int err = check_node(t, t->root, 0, &none, &none, seen, size, &records);
    if (err)
        return err;
    if (records != t->count)
        return BTREE_ERR_DAMAGED;
    /* The spare pages: each once, and with everything else, all of them. */
    u32 spare = 0;
    for (u32 p = t->free; p; spare++) {
        if (p >= t->pages || !mark(seen, size, p) || spare > t->pages)
            return BTREE_ERR_DAMAGED;
        if ((err = t->store->read(t->store->ctx, p, t->work)))
            return err;
        if (rd32(t->work + 4) != SPARE_MAGIC)
            return BTREE_ERR_DAMAGED;
        p = rd32(t->work);
    }
    for (u32 p = 0; p < t->pages; p++)
        if (!(seen[p / 8] & (1u << (p % 8))))
            return BTREE_ERR_DAMAGED;    /* a page nobody uses */
    return BTREE_OK;
}
