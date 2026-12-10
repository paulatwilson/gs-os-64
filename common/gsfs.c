/* GS/OS 64 filesystem. See gsfs_format.h for the disk layout.
 *
 * Fragmentation is handled the way Linux and macOS handle it:
 *   - Prevent it: a file's data is placed near its folder (ext4's
 *     locality), in one run where possible, and space is only chosen once
 *     the whole file is known (like ext4's delayed allocation).
 *   - Never refuse: a file can use any number of runs (ext4 extents,
 *     HFS+ overflow extents).
 *   - Fix it: gsfs_defrag rewrites a file as one run, and
 *     gsfs_compact_folder gives back space in emptied folders. The kernel
 *     only offers these as system calls; the Tidy program uses them in the
 *     background, and the defrag command on demand (like e4defrag). */

#include "gsfs.h"
#include "kernel.h"

#define SECTORS_PER_BLOCK (GSFS_BLOCK_SIZE / SECTOR_SIZE)
#define BITS_PER_BLOCK    (GSFS_BLOCK_SIZE * 8)

/* ---- Blocks ---- */

static int read_block(struct gsfs *fs, u64 b, void *buf)
{
    return fs->dev->read(fs->dev, b * SECTORS_PER_BLOCK, SECTORS_PER_BLOCK, buf)
               ? GSFS_ERR_IO : GSFS_OK;
}

static int write_blocks(struct gsfs *fs, u64 b, u64 count, const void *buf)
{
    return fs->dev->write(fs->dev, b * SECTORS_PER_BLOCK,
                          (u32)(count * SECTORS_PER_BLOCK), buf)
               ? GSFS_ERR_IO : GSFS_OK;
}

static int zero_blocks(struct gsfs *fs, u64 start, u64 count)
{
    memset(fs->block, 0, GSFS_BLOCK_SIZE);
    for (u64 i = 0; i < count; i++)
        if (write_blocks(fs, start + i, 1, fs->block))
            return GSFS_ERR_IO;
    return GSFS_OK;
}

static u64 now(struct gsfs *fs)
{
    return fs->now ? fs->now() : 0;
}

static u64 first_data_block(struct gsfs *fs)
{
    return fs->sb.bitmap_start + fs->sb.bitmap_blocks;
}

/* ---- Free-space map ---- */

static int bmap_flush(struct gsfs *fs)
{
    if (fs->bmap_index < 0 || !fs->bmap_dirty)
        return GSFS_OK;
    fs->bmap_dirty = false;
    return write_blocks(fs, fs->sb.bitmap_start + (u64)fs->bmap_index, 1, fs->bmap);
}

static int bmap_load(struct gsfs *fs, u64 block)
{
    i64 idx = (i64)(block / BITS_PER_BLOCK);
    if (idx == fs->bmap_index)
        return GSFS_OK;
    int err = bmap_flush(fs);
    if (err)
        return err;
    fs->bmap_index = idx;
    return read_block(fs, fs->sb.bitmap_start + (u64)idx, fs->bmap);
}

static int bit_get(struct gsfs *fs, u64 block, bool *used)
{
    int err = bmap_load(fs, block);
    if (err)
        return err;
    u64 bit = block % BITS_PER_BLOCK;
    *used = (fs->bmap[bit / 8] >> (bit % 8)) & 1;
    return GSFS_OK;
}

static int bit_set(struct gsfs *fs, u64 block, bool used)
{
    int err = bmap_load(fs, block);
    if (err)
        return err;
    u64 bit = block % BITS_PER_BLOCK;
    if (used)
        fs->bmap[bit / 8] |= (u8)(1 << (bit % 8));
    else
        fs->bmap[bit / 8] &= (u8)~(1 << (bit % 8));
    fs->bmap_dirty = true;
    return GSFS_OK;
}

static int mark_run(struct gsfs *fs, u64 start, u64 count, bool used)
{
    for (u64 b = start; b < start + count; b++) {
        int err = bit_set(fs, b, used);
        if (err)
            return err;
    }
    if (used)
        fs->sb.free_blocks -= count;
    else
        fs->sb.free_blocks += count;
    return GSFS_OK;
}

/* Look for `count` free blocks in a row between `from` and `to`. */
static int scan_run(struct gsfs *fs, u64 from, u64 to, u64 count, u64 *start)
{
    u64 run = 0;
    for (u64 b = from; b < to; b++) {
        bool used;
        int err = bit_get(fs, b, &used);
        if (err)
            return err;
        run = used ? 0 : run + 1;
        if (run == count) {
            *start = b + 1 - count;
            return GSFS_OK;
        }
    }
    return GSFS_ERR_NO_SPACE;
}

/* One run of `count` blocks, searching from `goal` onwards first so that
 * related data ends up close together. */
static int alloc_run(struct gsfs *fs, u64 count, u64 goal, u64 *start)
{
    u64 first = first_data_block(fs);
    if (count == 0 || count > fs->sb.free_blocks)
        return GSFS_ERR_NO_SPACE;
    if (goal < first || goal >= fs->sb.total_blocks)
        goal = first;

    int err = scan_run(fs, goal, fs->sb.total_blocks, count, start);
    if (err == GSFS_ERR_NO_SPACE && goal > first)
        err = scan_run(fs, first, fs->sb.total_blocks, count, start);
    if (err)
        return err;
    return mark_run(fs, *start, count, true);
}

/* ---- Runs: walking a fork's list of runs ---- */

static int load_runs(struct gsfs *fs, u64 b)
{
    if (fs->runs_block == b)
        return GSFS_OK;
    fs->runs_block = 0;
    if (read_block(fs, b, fs->runs))
        return GSFS_ERR_IO;
    if (memcmp(fs->runs, GSFS_OVERFLOW_MAGIC, 4) != 0)
        return GSFS_ERR_BAD_VOLUME;
    fs->runs_block = b;
    return GSFS_OK;
}

struct run_iter {
    const struct gsfs_fork *f;
    u32 i;            /* next built-in run */
    u64 ovf;          /* current overflow block */
    u32 oi;           /* next run in it */
};

static void iter_start(struct run_iter *it, const struct gsfs_fork *f)
{
    it->f = f;
    it->i = 0;
    it->ovf = 0;
    it->oi = 0;
}

/* 1 = got a run, 0 = no more, < 0 = error */
static int run_next(struct gsfs *fs, struct run_iter *it, struct gsfs_extent *out)
{
    if (it->i < it->f->extent_count) {
        *out = it->f->extents[it->i++];
        return 1;
    }
    if (it->i == it->f->extent_count) {
        it->i++;
        it->ovf = it->f->overflow;
    }
    while (it->ovf) {
        int err = load_runs(fs, it->ovf);
        if (err)
            return err;
        const struct gsfs_overflow *o = (const void *)fs->runs;
        if (it->oi < o->count) {
            *out = o->extents[it->oi++];
            return 1;
        }
        it->ovf = o->next;
        it->oi = 0;
    }
    return 0;
}

/* Adds runs to an empty fork, spilling into overflow blocks as needed. */
struct run_builder {
    struct gsfs_fork *f;
    u64 tail;         /* last overflow block, 0 = none yet */
    u64 goal;
    u64 end;          /* the block just after the last run added */
};

static int new_overflow_block(struct gsfs *fs, struct run_builder *b, u64 *out)
{
    int err = alloc_run(fs, 1, b->goal, out);
    if (err)
        return err;
    memset(fs->runs, 0, GSFS_BLOCK_SIZE);
    memcpy(fs->runs, GSFS_OVERFLOW_MAGIC, 4);
    fs->runs_block = *out;
    return GSFS_OK;
}

static int builder_add(struct gsfs *fs, struct run_builder *b, struct gsfs_extent run)
{
    struct gsfs_fork *f = b->f;
    b->end = run.start + run.count;

    if (!f->overflow) {
        struct gsfs_extent *last = f->extent_count ? &f->extents[f->extent_count - 1] : NULL;
        if (last && last->start + last->count == run.start) {
            last->count += run.count;
            return GSFS_OK;
        }
        if (f->extent_count < GSFS_INLINE_EXTENTS) {
            f->extents[f->extent_count++] = run;
            return GSFS_OK;
        }
    }

    int err;
    if (!b->tail) {
        if ((err = new_overflow_block(fs, b, &b->tail)))
            return err;
        f->overflow = b->tail;
    } else if ((err = load_runs(fs, b->tail))) {
        return err;
    }

    struct gsfs_overflow *o = (void *)fs->runs;
    if (o->count) {
        struct gsfs_extent *last = &o->extents[o->count - 1];
        if (last->start + last->count == run.start) {
            last->count += run.count;
            return GSFS_OK;
        }
    }
    if (o->count == GSFS_OVERFLOW_RUNS) {
        u64 next;
        u64 full = b->tail;
        /* Save the full block's link, then start a fresh one. */
        struct gsfs_overflow saved;
        memcpy(&saved, o, sizeof(saved));
        if ((err = new_overflow_block(fs, b, &next)))
            return err;
        saved.next = next;
        if ((err = write_blocks(fs, full, 1, &saved)))
            return err;
        b->tail = next;
        o = (void *)fs->runs;
    }
    o->extents[o->count++] = run;
    return GSFS_OK;
}

static int builder_finish(struct gsfs *fs, struct run_builder *b)
{
    if (!b->tail)
        return GSFS_OK;
    if (fs->runs_block != b->tail)
        return GSFS_ERR_IO;
    return write_blocks(fs, b->tail, 1, fs->runs);
}

static int free_fork(struct gsfs *fs, struct gsfs_fork *f)
{
    int err;
    for (u32 i = 0; i < f->extent_count; i++)
        if ((err = mark_run(fs, f->extents[i].start, f->extents[i].count, false)))
            return err;

    u64 ovf = f->overflow;
    while (ovf) {
        if ((err = load_runs(fs, ovf)))
            return err;
        const struct gsfs_overflow *o = (const void *)fs->runs;
        u64 next = o->next;
        for (u32 i = 0; i < o->count; i++)
            if ((err = mark_run(fs, o->extents[i].start, o->extents[i].count, false)))
                return err;
        fs->runs_block = 0;
        if ((err = mark_run(fs, ovf, 1, false)))
            return err;
        ovf = next;
    }
    memset(f, 0, sizeof(*f));
    return GSFS_OK;
}

/* Writes the caller's data into a run just taken: whole blocks straight
 * from `*src`, the last part through the scratch block. `*left` counts the
 * bytes still to write. With no data (src NULL) nothing is written. */
static int fill_run(struct gsfs *fs, u64 start, u64 count, const u8 **src, u64 *left)
{
    if (!*src)
        return GSFS_OK;
    u64 full = *left / GSFS_BLOCK_SIZE;
    if (full > count)
        full = count;
    int err;
    if (full && (err = write_blocks(fs, start, full, *src)))
        return err;
    *src += full * GSFS_BLOCK_SIZE;
    *left -= full * GSFS_BLOCK_SIZE;
    if (full < count && *left) {
        memset(fs->block, 0, GSFS_BLOCK_SIZE);
        memcpy(fs->block, *src, *left);
        if ((err = write_blocks(fs, start + full, 1, fs->block)))
            return err;
        *src += *left;
        *left = 0;
    }
    return GSFS_OK;
}

/* Takes `blocks` more blocks for a fork being built: one run near `goal`
 * if possible, otherwise as many runs as it takes (never refusing while
 * space remains). Each run is filled from `src` (`len` bytes, or NULL for
 * none) and added to the builder. On an error, runs already added stay in
 * the fork, for the caller to free. */
static int take_blocks(struct gsfs *fs, struct run_builder *b, u64 blocks, u64 goal,
                       const u8 *src, u64 len)
{
    u64 start;
    if (blocks == 0)
        return GSFS_OK;
    if (blocks > fs->sb.free_blocks)
        return GSFS_ERR_NO_SPACE;
    int err = alloc_run(fs, blocks, goal, &start);
    if (err == GSFS_OK) {
        if ((err = fill_run(fs, start, blocks, &src, &len)) ||
            (err = builder_add(fs, b, (struct gsfs_extent){ start, blocks }))) {
            mark_run(fs, start, blocks, false);
            return err;
        }
        return GSFS_OK;
    }
    if (err != GSFS_ERR_NO_SPACE)
        return err;

    /* Fragmented: take free runs in order, starting at the goal. */
    u64 first = first_data_block(fs), total = fs->sb.total_blocks;
    u64 cursor = (goal >= first && goal < total) ? goal : first;
    u64 need = blocks, scanned = 0;
    err = GSFS_OK;
    while (need && scanned < 2 * total) {
        if (cursor >= total)
            cursor = first;
        bool used;
        if ((err = bit_get(fs, cursor, &used)))
            break;
        scanned++;
        if (used) {
            cursor++;
            continue;
        }
        u64 run = 0;
        while (cursor + run < total && run < need) {
            if ((err = bit_get(fs, cursor + run, &used)) || used)
                break;
            run++;
        }
        if (err)
            break;
        if ((err = mark_run(fs, cursor, run, true)))
            break;
        if ((err = fill_run(fs, cursor, run, &src, &len)) ||
            (err = builder_add(fs, b, (struct gsfs_extent){ cursor, run }))) {
            mark_run(fs, cursor, run, false);
            break;
        }
        need -= run;
        cursor += run;
        scanned += run;
    }
    if (!err && need)
        err = GSFS_ERR_NO_SPACE;
    return err;
}

/* ---- Volume header ---- */

static int write_super(struct gsfs *fs)
{
    memset(fs->block, 0, GSFS_BLOCK_SIZE);
    memcpy(fs->block, &fs->sb, sizeof(fs->sb));
    return write_blocks(fs, GSFS_SUPER_BLOCK, 1, fs->block);
}

/* Save the map and header after every change. The header write ends
 * the change, so it clears the index's "being changed" mark (unless the
 * index went wrong: then the mark stays, and the next start-up rebuilds
 * it). Only then are the index's old blocks given back, once nothing on
 * the disk points to them. */
static int commit(struct gsfs *fs)
{
    if (fs->ix_marked && !fs->ix_bad) {
        fs->sb.index_changing = 0;
        memset(fs->sb.moving, 0, sizeof(fs->sb.moving));
        memset(fs->sb.moving_folder, 0, sizeof(fs->sb.moving_folder));
        fs->sb.moving_slot = 0;
        fs->ix_marked = false;
    }
    int err = bmap_flush(fs);
    if (!err)
        err = write_super(fs);
    if (!err && fs->ix_old.extent_count) {
        for (u32 i = 0; !err && i < fs->ix_old.extent_count; i++)
            err = mark_run(fs, fs->ix_old.extents[i].start, fs->ix_old.extents[i].count, false);
        memset(&fs->ix_old, 0, sizeof(fs->ix_old));
        if (!err)
            err = bmap_flush(fs);
        if (!err)
            err = write_super(fs);
    }
    return err;
}

/* Before an item moves to another slot: note where it's going, with the
 * mark, on the disk (see gsfs_format.h). */
static int note_move(struct gsfs *fs, const u8 id[16], const u8 folder[16], u64 slot)
{
    memcpy(fs->sb.moving, id, 16);
    memcpy(fs->sb.moving_folder, folder, 16);
    fs->sb.moving_slot = slot;
    fs->sb.index_changing = 1;
    fs->ix_marked = true;
    int err = bmap_flush(fs);
    return err ? err : write_super(fs);
}

/* Before an entry is written: mark the index as being changed, on the
 * disk, so a change cut short anywhere after this is noticed. */
static int ix_mark(struct gsfs *fs)
{
    if (fs->ix_marked || !fs->ix_open)
        return GSFS_OK;
    fs->sb.index_changing = 1;
    fs->ix_marked = true;
    int err = bmap_flush(fs);
    return err ? err : write_super(fs);
}

/* ---- Names ---- */

static bool name_ok(const char *name, usize len)
{
    if (len == 0 || len > GSFS_NAME_MAX)
        return false;
    if ((len == 1 && name[0] == '.') || (len == 2 && name[0] == '.' && name[1] == '.'))
        return false;
    for (usize i = 0; i < len; i++)
        if (name[i] == '/' || name[i] == '\0')
            return false;
    return true;
}

static void set_name(struct gsfs_entry *e, const char *name, usize len)
{
    memset(e->name, 0, sizeof(e->name));
    memcpy(e->name, name, len);
    e->name_length = (u16)len;
}

static void set_type(struct gsfs_entry *e, const char *type)
{
    memset(e->type, 0, sizeof(e->type));
    for (usize i = 0; i < GSFS_TYPE_MAX && type && type[i]; i++)
        e->type[i] = type[i];
}

static bool name_is(const struct gsfs_entry *e, const char *name, usize len)
{
    return e->name_length == len && memcmp(e->name, name, len) == 0;
}

/* ---- Entries ---- */

static struct gsfs_fork *pick_fork(struct gsfs_entry *e, int fork)
{
    return fork == GSFS_RESOURCE ? &e->resource : &e->data;
}

/* Folders always keep their runs built in (at most 4), so finding
 * block `n` of a folder never needs a disk read. */
static u64 folder_block(const struct gsfs_fork *f, u64 n)
{
    for (u32 i = 0; i < f->extent_count; i++) {
        if (n < f->extents[i].count)
            return f->extents[i].start + n;
        n -= f->extents[i].count;
    }
    return 0;
}

static u64 folder_goal(const struct gsfs_node *folder)
{
    return folder->e.data.extent_count ? folder->e.data.extents[0].start : 0;
}

/* Double a fork that never uses overflow blocks (a folder, the index),
 * with its new blocks cleared. In order of preference: extend its last
 * run, add another run, or move it all to one bigger run. */
static int grow_fork(struct gsfs *fs, struct gsfs_fork *f, u64 goal)
{
    u64 old_blocks = f->size / GSFS_BLOCK_SIZE;
    u64 add = old_blocks ? old_blocks : 1;
    int err;

    /* 1. Are the blocks just after the last run free? */
    bool room = f->extent_count > 0;
    u64 next = 0;
    if (room) {
        struct gsfs_extent *last = &f->extents[f->extent_count - 1];
        next = last->start + last->count;
        room = next + add <= fs->sb.total_blocks && add <= fs->sb.free_blocks;
    }
    for (u64 b = next; room && b < next + add; b++) {
        bool used;
        if ((err = bit_get(fs, b, &used)))
            return err;
        room = !used;
    }
    if (room) {
        if ((err = mark_run(fs, next, add, true)))
            return err;
        f->extents[f->extent_count - 1].count += add;
        if ((err = zero_blocks(fs, next, add)))
            return err;
    } else if (f->extent_count < GSFS_INLINE_EXTENTS) {
        /* 2. Add another run. */
        u64 start;
        if ((err = alloc_run(fs, add, next ? next : goal, &start)))
            return err;
        f->extents[f->extent_count++] = (struct gsfs_extent){ start, add };
        if ((err = zero_blocks(fs, start, add)))
            return err;
    } else {
        /* 3. Move the whole fork into one run, twice the size. */
        u64 start, total = old_blocks + add;
        if ((err = alloc_run(fs, total, goal, &start)))
            return err;
        for (u64 i = 0; i < old_blocks; i++) {
            if (read_block(fs, folder_block(f, i), fs->block) ||
                write_blocks(fs, start + i, 1, fs->block))
                return GSFS_ERR_IO;
        }
        if ((err = zero_blocks(fs, start + old_blocks, add)))
            return err;
        struct gsfs_fork moved;
        memcpy(&moved, f, sizeof(moved));
        if (f == &fs->sb.index && !fs->ix_old.extent_count)
            memcpy(&fs->ix_old, &moved, sizeof(moved));   /* freed by commit (see there) */
        else if ((err = free_fork(fs, &moved)))
            return err;
        f->extent_count = 1;
        f->extents[0] = (struct gsfs_extent){ start, total };
    }
    f->size += add * GSFS_BLOCK_SIZE;
    return GSFS_OK;
}

/* ---- The index (gsfs_format.h) ----
 * Every entry written goes through index_entry, which compares it with
 * what was in that slot before and puts the index right. If a change to
 * the index fails, ix_bad is set: the folders are still right, and the
 * index has to be built again from them. */

static int ix_read(void *ctx, u32 page, void *buf)
{
    struct gsfs *fs = ctx;
    u64 b = folder_block(&fs->sb.index, page);
    if (!b || page >= fs->ix_pages)
        return BTREE_ERR_DAMAGED;
    return read_block(fs, b, buf) ? BTREE_ERR_IO : BTREE_OK;
}

static int ix_write(void *ctx, u32 page, const void *buf)
{
    struct gsfs *fs = ctx;
    u64 b = folder_block(&fs->sb.index, page);
    if (!b || page >= fs->ix_pages || !fs->new_id)
        return BTREE_ERR_DAMAGED;
    return write_blocks(fs, b, 1, buf) ? BTREE_ERR_IO : BTREE_OK;
}

static int ix_grow(void *ctx, u32 *page)
{
    struct gsfs *fs = ctx;
    if (!fs->new_id)
        return BTREE_ERR_DAMAGED;
    if ((u64)fs->ix_pages >= fs->sb.index.size / GSFS_BLOCK_SIZE) {
        int err = grow_fork(fs, &fs->sb.index, first_data_block(fs));
        if (err)
            return err == GSFS_ERR_NO_SPACE ? BTREE_ERR_NO_SPACE : BTREE_ERR_IO;
    }
    *page = fs->ix_pages++;
    return BTREE_OK;
}

static void ix_setup(struct gsfs *fs)
{
    fs->ix_store = (struct btree_store){ fs, ix_read, ix_write, ix_grow };
}

static void ix_key(u8 *key, u8 kind, const u8 *a, const u8 *b)
{
    key[0] = kind;
    memcpy(key + 1, a, 16);
    if (b)
        memcpy(key + 17, b, 16);
}

static void ix_check(struct gsfs *fs, int err)
{
    if (err)
        fs->ix_bad = true;      /* the mark stays on the disk: rebuilt next time */
}

/* The owner and group records for an item: add or take out. */
static void ix_people(struct gsfs *fs, const struct gsfs_entry *e, bool add)
{
    u8 key[33];
    ix_key(key, GSFS_IX_OWNER, e->owner.b, e->id);
    ix_check(fs, add ? btree_put(&fs->ix, key, 33, NULL, 0, BTREE_SET)
                     : btree_delete(&fs->ix, key, 33));
    ix_key(key, GSFS_IX_GROUP, e->group.b, e->id);
    ix_check(fs, add ? btree_put(&fs->ix, key, 33, NULL, 0, BTREE_SET)
                     : btree_delete(&fs->ix, key, 33));
}

/* Slot `slot` of folder `folder` held `old` and now holds `new` (either
 * may be an empty slot, or NULL for none). */
static void index_entry(struct gsfs *fs, const u8 folder[16], u64 slot,
                        const struct gsfs_entry *old, const struct gsfs_entry *new)
{
    if (!fs->ix_open || fs->ix_bad)
        return;
    bool was = old && (old->flags & GSFS_F_USED);
    bool is = new && (new->flags & GSFS_F_USED);
    bool same = was && is && !memcmp(old->id, new->id, 16);
    u8 key[17];
    struct gsfs_ix_place here;
    memcpy(here.folder, folder, 16);
    here.slot = slot;

    if (was && !same) {
        /* Gone from this slot. If the index has it somewhere else, it
         * has moved there (written first, then this slot cleared). */
        struct btree_item *it = &fs->ix_item;
        ix_key(key, GSFS_IX_FILE, old->id, NULL);
        int err = btree_get(&fs->ix, key, 17, it);
        if (err) {
            ix_check(fs, err);
        } else if (it->value_len == sizeof(here) && !memcmp(it->value, &here, sizeof(here))) {
            ix_check(fs, btree_delete(&fs->ix, key, 17));
            ix_people(fs, old, false);
        }
    }
    if (is && !same) {
        ix_key(key, GSFS_IX_FILE, new->id, NULL);
        ix_check(fs, btree_put(&fs->ix, key, 17, &here, sizeof(here), BTREE_SET));
        ix_people(fs, new, true);
    } else if (same && (!gs_id_same(&old->owner, &new->owner) ||
                        !gs_id_same(&old->group, &new->group))) {
        ix_people(fs, old, false);
        ix_people(fs, new, true);
    }
}

/* Is the header's description of the index's blocks believable? */
static bool ix_fork_ok(struct gsfs *fs)
{
    const struct gsfs_fork *ix = &fs->sb.index;
    u64 blocks = 0;
    if (ix->extent_count > GSFS_INLINE_EXTENTS || ix->overflow)
        return false;
    for (u32 i = 0; i < ix->extent_count; i++) {
        const struct gsfs_extent *r = &ix->extents[i];
        if (r->start < first_data_block(fs) || !r->count || r->start + r->count < r->start ||
            r->start + r->count > fs->sb.total_blocks)
            return false;
        blocks += r->count;
    }
    return blocks * GSFS_BLOCK_SIZE == ix->size;
}

/* While rebuilding: the copies found of the item the header says was
 * moving (at most a few: one per place it was written). */
struct ix_copy {
    u64 block;
    u32 index;
    struct gsfs_ix_place place;
};
#define IX_COPIES 4
static struct ix_copy ix_copies[IX_COPIES];
static u32 ix_ncopies;

static bool moving_noted(const struct gsfs *fs)
{
    for (int i = 0; i < 16; i++)
        if (fs->sb.moving[i])
            return true;
    return false;
}

/* One item's three records, while rebuilding. False if its id was taken
 * already: a second copy, whose folder isn't walked again. */
static bool ix_add(struct gsfs *fs, const struct gsfs_node *n, u64 *items, u64 *dups)
{
    u8 key[17];
    struct gsfs_ix_place here;
    memcpy(here.folder, n->folder, 16);
    here.slot = n->slot;
    if (moving_noted(fs) && !memcmp(n->e.id, fs->sb.moving, 16) && ix_ncopies < IX_COPIES)
        ix_copies[ix_ncopies++] = (struct ix_copy){ n->block, n->index, here };
    ix_key(key, GSFS_IX_FILE, n->e.id, NULL);
    int err = btree_put(&fs->ix, key, 17, &here, sizeof(here), BTREE_ADD);
    if (err == BTREE_ERR_EXISTS) {
        (*dups)++;
        return false;
    }
    ix_check(fs, err);
    ix_people(fs, &n->e, true);
    (*items)++;
    return true;
}

/* Finish the move the header noted: if the item reached its new slot,
 * that copy stays and any other is cleared. If it didn't, the old copy is
 * the only one, and stays where it was. */
static int finish_move(struct gsfs *fs, u64 *dups)
{
    struct gsfs_ix_place to;
    memcpy(to.folder, fs->sb.moving_folder, 16);
    to.slot = fs->sb.moving_slot;
    bool arrived = false;
    for (u32 i = 0; i < ix_ncopies; i++)
        arrived |= !memcmp(&ix_copies[i].place, &to, sizeof(to));
    if (!arrived || ix_ncopies < 2)
        return GSFS_OK;
    for (u32 i = 0; i < ix_ncopies; i++) {
        if (!memcmp(&ix_copies[i].place, &to, sizeof(to)))
            continue;
        int err = read_block(fs, ix_copies[i].block, fs->block);
        if (err)
            return GSFS_ERR_IO;
        struct gsfs_entry *e = (void *)(fs->block + ix_copies[i].index * GSFS_ENTRY_SIZE);
        if (memcmp(e->id, fs->sb.moving, 16))
            continue;
        e->flags = 0;
        if (write_blocks(fs, ix_copies[i].block, 1, fs->block))
            return GSFS_ERR_IO;
        (*dups)--;
    }
    u8 key[17];
    ix_key(key, GSFS_IX_FILE, fs->sb.moving, NULL);
    ix_check(fs, btree_put(&fs->ix, key, 17, &to, sizeof(to), BTREE_SET));
    return GSFS_OK;
}

int gsfs_index_rebuild(struct gsfs *fs, u64 *items, u64 *dups)
{
    *items = *dups = 0;
    if (!fs->new_id)
        return GSFS_ERR_LOCKED;

    /* Marked first: a rebuild cut short is started again next time. The
     * old blocks are only the index's own (see grow_fork), so they can go
     * back, if the header's note of them is believable; if not, they're
     * left (a little space lost, nothing else harmed). The note of an
     * item moving stays until the commit at the end. */
    fs->ix_open = true;
    fs->ix_marked = false;
    fs->ix_bad = false;
    int err = ix_mark(fs);
    if (err)
        return err;
    if (ix_fork_ok(fs) && (err = free_fork(fs, &fs->sb.index)))
        return err;
    memset(&fs->sb.index, 0, sizeof(fs->sb.index));
    memset(&fs->ix_old, 0, sizeof(fs->ix_old));
    fs->ix_pages = 0;
    ix_setup(fs);
    if ((err = btree_create(&fs->ix, &fs->ix_store, NULL, NULL))) {
        fs->ix_bad = true;
        return err == BTREE_ERR_NO_SPACE ? GSFS_ERR_NO_SPACE : GSFS_ERR_IO;
    }

    /* Every folder, depth first, without the call stack: each level
     * keeps only where its folder's entry is and how far through it the
     * walk has got. */
    static struct { u64 block; u32 index; u64 pos; } up[GSFS_IX_DEPTH];
    struct gsfs_node cur, item;
    ix_ncopies = 0;
    gsfs_root(fs, &cur);
    ix_add(fs, &cur, items, dups);
    u32 depth = 0;
    u64 pos = 0;
    while (!fs->ix_bad) {
        int r = gsfs_folder_next(fs, &cur, &pos, &item);
        if (r < 0) {
            fs->ix_bad = true;
            return r;
        }
        if (r == 1) {
            if (ix_add(fs, &item, items, dups) && (item.e.flags & GSFS_F_FOLDER)) {
                if (depth == GSFS_IX_DEPTH) {
                    fs->ix_bad = true;
                    return GSFS_ERR_BAD_VOLUME;
                }
                up[depth].block = cur.block;
                up[depth].index = cur.index;
                up[depth].pos = pos;
                depth++;
                cur = item;
                pos = 0;
            }
            continue;
        }
        if (depth == 0)
            break;
        /* Back up to the folder above, where the walk left it. */
        depth--;
        if (up[depth].index == GSFS_ROOT_INDEX) {
            gsfs_root(fs, &cur);
        } else {
            if (read_block(fs, up[depth].block, fs->block)) {
                fs->ix_bad = true;
                return GSFS_ERR_IO;
            }
            memcpy(&cur.e, fs->block + up[depth].index * GSFS_ENTRY_SIZE, GSFS_ENTRY_SIZE);
            cur.block = up[depth].block;
            cur.index = up[depth].index;
        }
        pos = up[depth].pos;
    }
    if (fs->ix_bad)
        return GSFS_ERR_IO;
    if ((err = finish_move(fs, dups)))
        return err;
    return commit(fs);
}

int gsfs_index_place(struct gsfs *fs, const u8 id[16], struct gsfs_ix_place *out)
{
    if (!fs->ix_open || fs->ix_bad)
        return GSFS_ERR_BAD_VOLUME;
    u8 key[17];
    ix_key(key, GSFS_IX_FILE, id, NULL);
    int err = btree_get(&fs->ix, key, 17, &fs->ix_item);
    if (err == BTREE_ERR_NOT_FOUND)
        return GSFS_ERR_NOT_FOUND;
    if (err || fs->ix_item.value_len != sizeof(*out))
        return GSFS_ERR_BAD_VOLUME;
    memcpy(out, fs->ix_item.value, sizeof(*out));
    return GSFS_OK;
}

/* The root's entry lives in the volume header. */
static int save_root(struct gsfs *fs, const struct gsfs_entry *e)
{
    static const u8 none[16];
    int err = ix_mark(fs);
    if (err)
        return err;
    struct gsfs_entry old = fs->sb.root;
    fs->sb.root = *e;
    index_entry(fs, none, GSFS_IX_ROOT, &old, e);
    return commit(fs);
}

static int save_entry(struct gsfs *fs, const struct gsfs_node *n)
{
    if (n->index == GSFS_ROOT_INDEX)
        return save_root(fs, &n->e);
    int err = ix_mark(fs);
    if (err || (err = read_block(fs, n->block, fs->block)))
        return err;
    struct gsfs_entry old;
    memcpy(&old, fs->block + n->index * GSFS_ENTRY_SIZE, GSFS_ENTRY_SIZE);
    memcpy(fs->block + n->index * GSFS_ENTRY_SIZE, &n->e, GSFS_ENTRY_SIZE);
    if ((err = write_blocks(fs, n->block, 1, fs->block)))
        return err;
    index_entry(fs, n->folder, n->slot, &old, &n->e);
    return GSFS_OK;
}

int gsfs_reload(struct gsfs *fs, struct gsfs_node *node);

/* A folder's contents changed: give it today's date. The entry is read
 * fresh from disk, so an out-of-date copy can't undo other changes.
 * `goal` is the folder's first data block, to check it's the same folder.
 * The header is written by commit(). */
static int touch_folder_at(struct gsfs *fs, u64 block, u32 index, u64 goal)
{
    if (!block)
        return GSFS_OK;
    if (index == GSFS_ROOT_INDEX) {
        fs->sb.root.modified = now(fs);
        return GSFS_OK;
    }
    int err = read_block(fs, block, fs->block);
    if (err)
        return err;
    struct gsfs_entry *e = (void *)(fs->block + index * GSFS_ENTRY_SIZE);
    if (!(e->flags & GSFS_F_USED) || !(e->flags & GSFS_F_FOLDER) ||
        !e->data.extent_count || e->data.extents[0].start != goal)
        return GSFS_OK;   /* the folder has moved since: nothing to date */
    e->modified = now(fs);
    return write_blocks(fs, block, 1, fs->block);
}

static int touch_folder(struct gsfs *fs, struct gsfs_node *folder)
{
    folder->e.modified = now(fs);
    return touch_folder_at(fs, folder->block, folder->index, folder_goal(folder));
}

/* The folder an item is in. */
static int touch_parent(struct gsfs *fs, const struct gsfs_node *n)
{
    return touch_folder_at(fs, n->parent_block, n->parent_index, n->goal);
}

/* ---- Ids ---- */

void gsfs_make_id(u8 id[16], u64 ms, const u8 random[10])
{
    gs_id made;
    gs_id_make(&made, ms, random);
    memcpy(id, made.b, 16);
}

/* ---- Volumes ---- */

/* Every built-in id set, and no two the same: otherwise the system and
 * a group, say, would be one and the same to the access checks. */
static bool builtin_ok(const struct gs_builtin_ids *ids)
{
    for (int i = 0; i < GS_BUILTIN_COUNT; i++) {
        if (!gs_id_set(&ids->id[i]))
            return false;
        for (int j = 0; j < i; j++)
            if (gs_id_same(&ids->id[i], &ids->id[j]))
                return false;
    }
    return true;
}

/* A new item belongs to the system until someone takes it. */
static void owned_by_system(struct gsfs *fs, struct gsfs_entry *e)
{
    e->owner = fs->sb.builtin.id[GS_ID_SYSTEM];
    e->group = fs->sb.builtin.id[GS_ID_SYSTEM_GROUP];
}

int gsfs_format(struct gsfs *fs, struct block_device *dev, const char *name, u64 (*clock)(void))
{
    usize len = strlen(name);
    if (!name_ok(name, len))
        return GSFS_ERR_BAD_NAME;

    void (*new_id)(u8 id[16]) = fs->new_id;     /* set by the caller */
    memset(fs, 0, sizeof(*fs));
    fs->new_id = new_id;
    fs->dev = dev;
    fs->now = clock;
    fs->bmap_index = -1;
    if (!new_id)
        return GSFS_ERR_LOCKED;

    u64 total = dev->sectors / SECTORS_PER_BLOCK;
    u64 bitmap_blocks = (total + BITS_PER_BLOCK - 1) / BITS_PER_BLOCK;
    u64 reserved = GSFS_BITMAP_START + bitmap_blocks;
    if (total < reserved + 8)
        return GSFS_ERR_TOO_SMALL;

    memcpy(fs->sb.magic, GSFS_MAGIC, 8);
    fs->sb.version = GSFS_VERSION;
    fs->sb.block_size = GSFS_BLOCK_SIZE;
    fs->sb.total_blocks = total;
    fs->sb.bitmap_start = GSFS_BITMAP_START;
    fs->sb.bitmap_blocks = bitmap_blocks;
    fs->sb.free_blocks = total;
    for (int i = 0; i < GS_BUILTIN_COUNT; i++)
        new_id(fs->sb.builtin.id[i].b);
    if (!builtin_ok(&fs->sb.builtin))
        return GSFS_ERR_BAD_VOLUME;

    /* Clear the map, then mark the header and map blocks as used. */
    memset(fs->bmap, 0, GSFS_BLOCK_SIZE);
    for (u64 i = 0; i < bitmap_blocks; i++)
        if (write_blocks(fs, GSFS_BITMAP_START + i, 1, fs->bmap))
            return GSFS_ERR_IO;
    int err = mark_run(fs, 0, reserved, true);
    if (err)
        return err;

    /* The root folder: named after the volume, one block of entries. */
    u64 start;
    if ((err = alloc_run(fs, 1, 0, &start)) || (err = zero_blocks(fs, start, 1)))
        return err;

    struct gsfs_entry *root = &fs->sb.root;
    root->flags = GSFS_F_USED | GSFS_F_FOLDER;
    root->permissions = GSFS_A_NEW_FOLDER;
    set_name(root, name, len);
    set_type(root, "DIR");
    root->created = root->modified = now(fs);
    new_id(root->id);
    owned_by_system(fs, root);
    root->data.size = GSFS_BLOCK_SIZE;
    root->data.extent_count = 1;
    root->data.extents[0] = (struct gsfs_extent){ start, 1 };

    /* The index, with the root folder in it. */
    static const u8 none[16];
    ix_setup(fs);
    if ((err = btree_create(&fs->ix, &fs->ix_store, NULL, NULL)))
        return err == BTREE_ERR_NO_SPACE ? GSFS_ERR_NO_SPACE : GSFS_ERR_IO;
    fs->ix_open = true;
    index_entry(fs, none, GSFS_IX_ROOT, NULL, root);
    if (fs->ix_bad)
        return GSFS_ERR_IO;
    return commit(fs);
}

/* Rename the volume: its root folder's name, so every full path changes
 * with it ("/Main Drive/Apps" becomes "/Main Drive/Apps"). */
int gsfs_rename_volume(struct gsfs *fs, const char *name)
{
    usize len = strlen(name);
    if (!name_ok(name, len))
        return GSFS_ERR_BAD_NAME;
    set_name(&fs->sb.root, name, len);
    fs->sb.root.modified = now(fs);
    return commit(fs);
}

/* The crash area (gsfs_format.h): set aside `blocks` blocks the volume
 * keeps back, if it has none yet, and clear them. Done by mkvol only:
 * the kernel never changes the layout. A disk that already has an area
 * keeps it (and any report waiting in it). */
int gsfs_crash_area(struct gsfs *fs, u64 blocks)
{
    if (fs->sb.crash_blocks)
        return GSFS_OK;
    u64 start;
    int err = alloc_run(fs, blocks, fs->sb.total_blocks - blocks, &start);
    if (err)
        return err;
    memset(fs->block, 0, GSFS_BLOCK_SIZE);
    for (u64 i = 0; i < blocks; i++)
        if (write_blocks(fs, start + i, 1, fs->block))
            return GSFS_ERR_IO;
    fs->sb.crash_start = start;
    fs->sb.crash_blocks = blocks;
    return commit(fs);
}

/* The caller serialises volume changes. Persist the bitmap before
 * publishing the swap area so a restart cannot expose free swap blocks. */
int gsfs_swap_area(struct gsfs *fs, u64 blocks)
{
    if (fs->sb.swap_blocks)
        return GSFS_OK;
    if (!blocks || blocks > fs->sb.total_blocks)
        return GSFS_ERR_NO_SPACE;

    u64 start;
    int err = alloc_run(fs, blocks, fs->sb.total_blocks - blocks, &start);
    if (err)
        return err;
    if ((err = bmap_flush(fs)))
        return err;
    fs->sb.swap_start = start;
    fs->sb.swap_blocks = blocks;
    err = commit(fs);
    if (err) {
        /* The bitmap is already on disk. Keep the blocks reserved even
         * if we cannot tell whether the header write reached the disk. */
        fs->sb.swap_start = 0;
        fs->sb.swap_blocks = 0;
    }
    return err;
}

int gsfs_mount(struct gsfs *fs, struct block_device *dev, u64 (*clock)(void))
{
    void (*new_id)(u8 id[16]) = fs->new_id;     /* set by the caller, if writing */
    memset(fs, 0, sizeof(*fs));
    fs->new_id = new_id;
    fs->dev = dev;
    fs->now = clock;
    fs->bmap_index = -1;

    if (read_block(fs, GSFS_SUPER_BLOCK, fs->block))
        return GSFS_ERR_IO;
    memcpy(&fs->sb, fs->block, sizeof(fs->sb));

    if (memcmp(fs->sb.magic, GSFS_MAGIC, 8) != 0 ||
        fs->sb.version > GSFS_VERSION || fs->sb.block_size != GSFS_BLOCK_SIZE)
        return GSFS_ERR_BAD_VOLUME;
    /* No upgrading, in the kernel or anywhere (Paul's choice, 6 Dec 2026):
     * while the format is still settling, an older disk is rebuilt. */
    if (fs->sb.version < GSFS_VERSION)
        return GSFS_ERR_OLD_VOLUME;
    if (!builtin_ok(&fs->sb.builtin))
        return GSFS_ERR_BAD_VOLUME;

    /* The index. The disk mounts whatever state it's in: the index is
     * only a quicker way to the folders, and can be built again. */
    u64 blocks = fs->sb.index.size / GSFS_BLOCK_SIZE;
    ix_setup(fs);
    fs->ix_pages = (u32)blocks;
    fs->ix_bad = !ix_fork_ok(fs) || btree_open(&fs->ix, &fs->ix_store, NULL, NULL) != BTREE_OK ||
                 fs->ix.pages > blocks;
    if (!fs->ix_bad)
        fs->ix_pages = fs->ix.pages;
    fs->ix_open = !fs->ix_bad;
    if (fs->ix_bad || fs->sb.index_changing) {
        /* Cut short last time, or unreadable: build it again if this
         * mount may write; a read-only one (the boot loader) doesn't use it. */
        u64 dups;
        fs->ix_open = false;
        fs->ix_bad = true;
        if (fs->new_id && gsfs_index_rebuild(fs, &fs->ix_items, &dups) == GSFS_OK)
            fs->ix_rebuilt = true;
    }
    return GSFS_OK;
}

const char *gsfs_volume_name(struct gsfs *fs) { return fs->sb.root.name; }
u64 gsfs_free_bytes(struct gsfs *fs)  { return fs->sb.free_blocks * GSFS_BLOCK_SIZE; }
u64 gsfs_total_bytes(struct gsfs *fs) { return fs->sb.total_blocks * GSFS_BLOCK_SIZE; }
const struct gs_builtin_ids *gsfs_builtin(struct gsfs *fs) { return &fs->sb.builtin; }

/* ---- Finding things ---- */

void gsfs_root(struct gsfs *fs, struct gsfs_node *out)
{
    out->e = fs->sb.root;
    out->block = GSFS_SUPER_BLOCK;
    out->index = GSFS_ROOT_INDEX;
    out->goal = folder_goal(out);
    out->parent_block = 0;
    out->parent_index = 0;
    memset(out->folder, 0, sizeof(out->folder));
    out->slot = GSFS_IX_ROOT;
}

int gsfs_reload(struct gsfs *fs, struct gsfs_node *node)
{
    if (node->index == GSFS_ROOT_INDEX) {
        node->e = fs->sb.root;
        return GSFS_OK;
    }
    if (read_block(fs, node->block, fs->block))
        return GSFS_ERR_IO;
    const struct gsfs_entry *e = (const void *)(fs->block + node->index * GSFS_ENTRY_SIZE);
    if (!(e->flags & GSFS_F_USED) || !name_is(e, node->e.name, node->e.name_length))
        return GSFS_ERR_NOT_FOUND;
    memcpy(&node->e, e, GSFS_ENTRY_SIZE);
    return GSFS_OK;
}

/* Walk a folder's slots, looking for used ones (or empty ones). */
static int slot_next(struct gsfs *fs, const struct gsfs_node *folder, u64 *pos,
                     struct gsfs_node *out, bool want_free)
{
    u64 slots = folder->e.data.size / GSFS_ENTRY_SIZE;
    bool loaded = false;
    for (; *pos < slots; (*pos)++) {
        u64 b = folder_block(&folder->e.data, *pos / GSFS_ENTRIES_PER_BLOCK);
        if (!b)
            return GSFS_ERR_IO;
        if (!loaded || *pos % GSFS_ENTRIES_PER_BLOCK == 0) {
            if (read_block(fs, b, fs->block))
                return GSFS_ERR_IO;
            loaded = true;
        }
        u32 idx = (u32)(*pos % GSFS_ENTRIES_PER_BLOCK);
        const struct gsfs_entry *e = (const void *)(fs->block + idx * GSFS_ENTRY_SIZE);
        bool used = e->flags & GSFS_F_USED;
        if (used != want_free) {
            memcpy(&out->e, e, GSFS_ENTRY_SIZE);
            out->block = b;
            out->index = idx;
            out->goal = folder_goal(folder);
            out->parent_block = folder->block;
            out->parent_index = folder->index;
            memcpy(out->folder, folder->e.id, sizeof(out->folder));
            out->slot = *pos;
            (*pos)++;
            return 1;
        }
    }
    return 0;
}

int gsfs_folder_next(struct gsfs *fs, const struct gsfs_node *folder, u64 *pos,
                     struct gsfs_node *out)
{
    if (!(folder->e.flags & GSFS_F_FOLDER))
        return GSFS_ERR_NOT_FOLDER;
    return slot_next(fs, folder, pos, out, false);
}

int gsfs_find(struct gsfs *fs, const struct gsfs_node *folder, const char *name,
              usize len, struct gsfs_node *out)
{
    u64 pos = 0;
    int r;
    while ((r = gsfs_folder_next(fs, folder, &pos, out)) == 1)
        if (name_is(&out->e, name, len))
            return GSFS_OK;
    return r < 0 ? r : GSFS_ERR_NOT_FOUND;
}

int gsfs_lookup(struct gsfs *fs, const char *path, struct gsfs_node *out)
{
    struct gsfs_node cur;
    gsfs_root(fs, &cur);

    const char *p = path;
    if (*p == '/') {
        /* The first part of an absolute path is the volume name. */
        p++;
        const char *end = p;
        while (*end && *end != '/')
            end++;
        if (!name_is(&cur.e, p, (usize)(end - p)))
            return GSFS_ERR_NOT_FOUND;
        p = end;
    }

    for (;;) {
        while (*p == '/')
            p++;
        if (!*p)
            break;
        const char *end = p;
        while (*end && *end != '/')
            end++;
        if (!(cur.e.flags & GSFS_F_FOLDER))
            return GSFS_ERR_NOT_FOLDER;
        struct gsfs_node next;
        int err = gsfs_find(fs, &cur, p, (usize)(end - p), &next);
        if (err)
            return err;
        cur = next;
        p = end;
    }

    *out = cur;
    return GSFS_OK;
}

/* ---- Finding things by id ----
 * The index gives each item's folder id and slot. Following folder ids
 * up to the root gives every folder above it; then the walk comes back
 * down from the root, reading each entry at its slot, so every step is
 * checked against the folders themselves. An entry without the id the
 * index promised means the index is wrong: it's built again. */

#define IX_WRONG 1                    /* found_by_id: the index is wrong */

/* The item in slot `slot` of `folder`, which must be in use. */
static int slot_at(struct gsfs *fs, const struct gsfs_node *folder, u64 slot,
                   struct gsfs_node *out)
{
    if (!(folder->e.flags & GSFS_F_FOLDER) || slot >= folder->e.data.size / GSFS_ENTRY_SIZE)
        return GSFS_ERR_NOT_FOUND;
    u64 b = folder_block(&folder->e.data, slot / GSFS_ENTRIES_PER_BLOCK);
    if (!b)
        return GSFS_ERR_IO;
    if (read_block(fs, b, fs->block))
        return GSFS_ERR_IO;
    u32 idx = (u32)(slot % GSFS_ENTRIES_PER_BLOCK);
    const struct gsfs_entry *e = (const void *)(fs->block + idx * GSFS_ENTRY_SIZE);
    if (!(e->flags & GSFS_F_USED))
        return GSFS_ERR_NOT_FOUND;
    memcpy(&out->e, e, GSFS_ENTRY_SIZE);
    out->block = b;
    out->index = idx;
    out->goal = folder_goal(folder);
    out->parent_block = folder->block;
    out->parent_index = folder->index;
    memcpy(out->folder, folder->e.id, sizeof(out->folder));
    out->slot = slot;
    return GSFS_OK;
}

static bool path_add(char *path, usize size, usize *len, const char *name, usize n)
{
    if (!path)
        return true;
    if (*len + 1 + n >= size)
        return false;
    path[(*len)++] = '/';
    memcpy(path + *len, name, n);
    *len += n;
    path[*len] = '\0';
    return true;
}

/* Each item's id and where the index says it is, the item first, its
 * folder next, up to the root. */
static struct { u8 id[16]; struct gsfs_ix_place place; } ix_chain[GSFS_IX_DEPTH + 1];

static int found_by_id(struct gsfs *fs, const u8 id[16], struct gsfs_node *out,
                       gsfs_folder_fn check, void *ctx, char *path, usize size)
{
    static const u8 none[16];
    u32 n = 0;
    const u8 *cur = id;
    for (;;) {
        if (n > GSFS_IX_DEPTH)
            return IX_WRONG;            /* a loop, or deeper than any walk */
        int err = gsfs_index_place(fs, cur, &ix_chain[n].place);
        if (err == GSFS_ERR_NOT_FOUND)
            return n ? IX_WRONG : err;  /* a folder above it must be there */
        if (err == GSFS_ERR_BAD_VOLUME)
            return IX_WRONG;
        if (err)
            return err;
        memcpy(ix_chain[n].id, cur, 16);
        if (ix_chain[n].place.slot == GSFS_IX_ROOT)
            break;
        cur = ix_chain[n].place.folder;
        n++;
    }
    if (memcmp(ix_chain[n].place.folder, none, 16) || memcmp(ix_chain[n].id, fs->sb.root.id, 16))
        return IX_WRONG;

    /* Back down. The check sees each folder as soon as it's confirmed, but
     * its answer only counts once the item itself is: if the index is
     * wrong below, the folders it named aren't the item's at all. */
    struct gsfs_node node;
    gsfs_root(fs, &node);
    usize len = 0;
    if (path && size)
        path[0] = '\0';
    bool fits = path_add(path, size, &len, node.e.name, node.e.name_length);
    int refused = GSFS_OK;
    while (n--) {
        if (check && !refused)
            refused = check(ctx, &node);
        struct gsfs_node next;
        int err = slot_at(fs, &node, ix_chain[n].place.slot, &next);
        if (err == GSFS_ERR_NOT_FOUND)
            return IX_WRONG;
        if (err)
            return err;
        if (memcmp(next.e.id, ix_chain[n].id, 16) || (n && !(next.e.flags & GSFS_F_FOLDER)))
            return IX_WRONG;
        fits = fits && path_add(path, size, &len, next.e.name, next.e.name_length);
        node = next;
    }
    if (refused)
        return refused;
    if (!fits)
        return GSFS_ERR_BAD_NAME;
    *out = node;
    return GSFS_OK;
}

int gsfs_find_id(struct gsfs *fs, const u8 id[16], struct gsfs_node *out,
                 gsfs_folder_fn check, void *ctx, char *path, usize size)
{
    int err = found_by_id(fs, id, out, check, ctx, path, size);
    if (err != IX_WRONG)
        return err;
    /* The folders always win: build the index again from them. */
    u64 dups;
    fs->ix_bad = true;
    if (!fs->new_id || gsfs_index_rebuild(fs, &fs->ix_items, &dups) != GSFS_OK)
        return GSFS_ERR_BAD_VOLUME;
    fs->ix_rebuilt = true;
    err = found_by_id(fs, id, out, check, ctx, path, size);
    return err == IX_WRONG ? GSFS_ERR_BAD_VOLUME : err;
}

/* ---- Everything one person owns ----
 * The index's owner (or group) records, in id order. Each is checked
 * against the folders: an item that isn't there, or isn't theirs, means
 * the index is wrong, so it's built again and the walk carries on from
 * the same place. */

static int ix_rebuild_now(struct gsfs *fs)
{
    u64 dups;
    fs->ix_bad = true;
    if (!fs->new_id || gsfs_index_rebuild(fs, &fs->ix_items, &dups) != GSFS_OK)
        return GSFS_ERR_BAD_VOLUME;
    fs->ix_rebuilt = true;
    return GSFS_OK;
}

int gsfs_held_next(struct gsfs *fs, int kind, const u8 who[16], u8 cursor[16], bool first,
                   struct gsfs_node *out)
{
    static const u8 none[16];
    if (kind != GSFS_IX_OWNER && kind != GSFS_IX_GROUP)
        return GSFS_ERR_BAD_NAME;
    for (int tries = 0; tries < 3; tries++) {
        if ((!fs->ix_open || fs->ix_bad) && ix_rebuild_now(fs))
            return GSFS_ERR_BAD_VOLUME;
        u8 key[33];
        ix_key(key, (u8)kind, who, first ? none : cursor);
        int err = btree_seek(&fs->ix, key, 33, !first, &fs->ix_item);
        if (err == BTREE_ERR_NOT_FOUND)
            return GSFS_ERR_NOT_FOUND;
        if (err) {
            fs->ix_bad = true;
            continue;
        }
        const u8 *k = fs->ix_item.key;
        if (fs->ix_item.key_len != 33 || k[0] != kind || memcmp(k + 1, who, 16))
            return GSFS_ERR_NOT_FOUND;              /* past this person's records */
        u8 id[16];
        memcpy(id, k + 17, 16);
        err = gsfs_find_id(fs, id, out, NULL, NULL, NULL, 0);
        const gs_id *held = kind == GSFS_IX_OWNER ? &out->e.owner : &out->e.group;
        if (err == GSFS_OK && !memcmp(held->b, who, 16)) {
            memcpy(cursor, id, 16);
            return GSFS_OK;
        }
        if (err && err != GSFS_ERR_NOT_FOUND)
            return err;
        fs->ix_bad = true;                          /* a record the folders don't back */
    }
    return GSFS_ERR_BAD_VOLUME;
}

/* ---- Reading and writing ---- */

i64 gsfs_read(struct gsfs *fs, const struct gsfs_node *node, int fork,
              u64 offset, void *buf, u64 len)
{
    const struct gsfs_fork *f = fork == GSFS_RESOURCE ? &node->e.resource : &node->e.data;
    if (offset >= f->size || len == 0)
        return 0;
    if (len > f->size - offset)
        len = f->size - offset;

    u64 first_b = offset / GSFS_BLOCK_SIZE;
    u64 last_b = (offset + len - 1) / GSFS_BLOCK_SIZE;
    u8 *out = buf;
    u64 done = 0, fb = 0;

    struct run_iter it;
    struct gsfs_extent run;
    int r = 0;
    iter_start(&it, f);
    while (fb <= last_b && (r = run_next(fs, &it, &run)) == 1) {
        if (fb + run.count <= first_b) {
            fb += run.count;
            continue;
        }
        for (u64 j = 0; j < run.count && fb <= last_b; j++, fb++) {
            if (fb < first_b)
                continue;
            if (read_block(fs, run.start + j, fs->block))
                return GSFS_ERR_IO;
            u64 within = (fb == first_b) ? offset % GSFS_BLOCK_SIZE : 0;
            u64 chunk = GSFS_BLOCK_SIZE - within;
            if (chunk > len - done)
                chunk = len - done;
            memcpy(out + done, fs->block + within, chunk);
            done += chunk;
        }
    }
    if (r < 0)
        return r;
    return (i64)done;
}

/* ---- Saving safely: the writer ----
 *
 * A file's new contents go into free space a piece at a time, while the
 * old contents stay untouched. Only when the whole file is written does
 * its entry switch to the new pieces, and only then is the old space
 * freed (as Defrag does). If anything fails on the way, the new pieces
 * are freed and the old file is still whole. So a file can be as big as
 * the free space allows, as long as there's room for both copies while
 * it's saved. (Paul's decision, 5 Dec 2026: no size limit but the disk.)
 *
 * Each piece goes just after the one before where it can, so a file
 * written in pieces still usually ends up in one run. */

void gsfs_writer_start(struct gsfs_writer *w, u64 goal)
{
    memset(w, 0, sizeof(*w));
    w->goal = goal;
}

int gsfs_writer_add(struct gsfs *fs, struct gsfs_writer *w, const void *data, u64 len)
{
    if (w->ended)
        return GSFS_ERR_IO;          /* only the last piece may end mid-block */
    if (len == 0)
        return GSFS_OK;
    u64 blocks = (len + GSFS_BLOCK_SIZE - 1) / GSFS_BLOCK_SIZE;
    struct run_builder b = { &w->f, w->tail, w->goal, 0 };
    int err = take_blocks(fs, &b, blocks, w->next ? w->next : w->goal, data, len);
    int fin = builder_finish(fs, &b);    /* the last overflow block, to disk */
    w->tail = b.tail;
    if (b.end)
        w->next = b.end;
    if (!err)
        err = fin;
    if (!err) {
        w->bytes += len;
        w->ended = len % GSFS_BLOCK_SIZE != 0;
    }
    return err;
}

void gsfs_writer_abort(struct gsfs *fs, struct gsfs_writer *w)
{
    free_fork(fs, &w->f);
    commit(fs);
    memset(w, 0, sizeof(*w));
}

int gsfs_writer_finish(struct gsfs *fs, struct gsfs_writer *w, struct gsfs_node *node, int fork)
{
    int err = GSFS_OK;
    if (node->e.flags & GSFS_F_LOCKED)
        err = GSFS_ERR_LOCKED;
    else if ((node->e.flags & GSFS_F_FOLDER) && fork == GSFS_DATA)
        err = GSFS_ERR_NOT_FOLDER;
    if (err) {
        gsfs_writer_abort(fs, w);
        return err;
    }

    struct gsfs_fork *f = pick_fork(&node->e, fork);
    struct gsfs_fork old = *f;
    *f = w->f;
    f->size = w->bytes;
    u64 was_modified = node->e.modified;
    node->e.modified = now(fs);
    if ((err = save_entry(fs, node))) {      /* not switched: keep the old */
        *f = old;
        node->e.modified = was_modified;
        gsfs_writer_abort(fs, w);
        return err;
    }
    memset(w, 0, sizeof(*w));                /* the new pieces are the file's now */
    err = free_fork(fs, &old);
    int c = commit(fs);
    return err ? err : c;
}

/* Replace a fork's whole contents, safely. The whole size is known first,
 * so the file is placed in one run where possible (the benefit of ext4's
 * delayed allocation). */
int gsfs_write_all(struct gsfs *fs, struct gsfs_node *node, int fork,
                   const void *data, u64 len)
{
    if (node->e.flags & GSFS_F_LOCKED)
        return GSFS_ERR_LOCKED;
    if ((node->e.flags & GSFS_F_FOLDER) && fork == GSFS_DATA)
        return GSFS_ERR_NOT_FOLDER;
    struct gsfs_writer w;
    gsfs_writer_start(&w, node->goal);
    int err = gsfs_writer_add(fs, &w, data, len);
    if (err) {
        gsfs_writer_abort(fs, &w);
        return err;
    }
    return gsfs_writer_finish(fs, &w, node, fork);
}

/* ---- Creating and deleting ---- */

/* Make room in a full folder by doubling it (see grow_fork). Folders
 * never use overflow blocks, so they stay quick to search. */
static int grow_folder(struct gsfs *fs, struct gsfs_node *folder)
{
    int err = grow_fork(fs, &folder->e.data, folder_goal(folder));
    if (err)
        return err == GSFS_ERR_NO_SPACE ? GSFS_ERR_FOLDER_FULL : err;
    return save_entry(fs, folder);
}

/* Find an empty slot in a folder, growing it if it's full. */
static int take_slot(struct gsfs *fs, struct gsfs_node *folder, struct gsfs_node *slot)
{
    u64 pos = 0;
    int r = slot_next(fs, folder, &pos, slot, true);
    if (r < 0)
        return r;
    if (r == 0) {
        u64 slots = folder->e.data.size / GSFS_ENTRY_SIZE;
        int err = grow_folder(fs, folder);
        if (err)
            return err;
        slot->block = folder_block(&folder->e.data, slots / GSFS_ENTRIES_PER_BLOCK);
        slot->index = 0;
        slot->slot = slots;
        memset(&slot->e, 0, sizeof(slot->e));
    }
    memcpy(slot->folder, folder->e.id, sizeof(slot->folder));
    slot->goal = folder_goal(folder);
    slot->parent_block = folder->block;
    slot->parent_index = folder->index;
    return GSFS_OK;
}

int gsfs_create(struct gsfs *fs, struct gsfs_node *folder, const char *name,
                const char *type, u32 flags, struct gsfs_node *out)
{
    usize len = strlen(name);
    if (!name_ok(name, len))
        return GSFS_ERR_BAD_NAME;
    if (!(folder->e.flags & GSFS_F_FOLDER))
        return GSFS_ERR_NOT_FOLDER;

    struct gsfs_node slot;
    if (gsfs_find(fs, folder, name, len, &slot) == GSFS_OK)
        return GSFS_ERR_EXISTS;
    if (!fs->new_id)
        return GSFS_ERR_LOCKED;                 /* mounted read only */
    int err = take_slot(fs, folder, &slot);
    if (err)
        return err;

    memset(&slot.e, 0, sizeof(slot.e));
    fs->new_id(slot.e.id);
    owned_by_system(fs, &slot.e);
    slot.e.flags = GSFS_F_USED | (flags & ~GSFS_F_USED);
    /* What a new item starts with: see gsfs_format.h. */
    bool app = type && strlen(type) == 3 && !memcmp(type, "APP", 3);
    bool program = type && strlen(type) == 3 &&
                   (!memcmp(type, "BIN", 3) || !memcmp(type, "SYS", 3));
    if (flags & GSFS_F_FOLDER)
        slot.e.permissions = app ? GSFS_A_NEW_APP : GSFS_A_NEW_FOLDER;
    else
        slot.e.permissions = program ? GSFS_A_NEW_PROGRAM : GSFS_A_NEW_FILE;
    set_name(&slot.e, name, len);
    /* Folders are DIR, unless they're a package such as an APP. */
    set_type(&slot.e, (flags & GSFS_F_FOLDER) && !(type && type[0]) ? "DIR" : type);
    slot.e.created = slot.e.modified = now(fs);

    if (flags & GSFS_F_FOLDER) {
        /* A new folder's first block goes near its parent. */
        u64 start;
        if ((err = alloc_run(fs, 1, slot.goal, &start)) || (err = zero_blocks(fs, start, 1)))
            return err;
        slot.e.data.size = GSFS_BLOCK_SIZE;
        slot.e.data.extent_count = 1;
        slot.e.data.extents[0] = (struct gsfs_extent){ start, 1 };
    }

    if ((err = save_entry(fs, &slot)) || (err = touch_folder(fs, folder)))
        return err;
    if (out)
        *out = slot;
    return commit(fs);
}

/* Rename, or move to another folder. The file's contents don't move:
 * only its entry does. */
int gsfs_move(struct gsfs *fs, struct gsfs_node *node, struct gsfs_node *to_folder,
              const char *name_in)
{
    /* A copy: the new name may be the node's own (moving it as it is),
     * which set_name would clear before copying. */
    char new_name[GSFS_NAME_MAX + 1];
    usize len = strlen(name_in);
    if (!name_ok(name_in, len))
        return GSFS_ERR_BAD_NAME;
    memcpy(new_name, name_in, len + 1);
    if (node->index == GSFS_ROOT_INDEX)
        return GSFS_ERR_BAD_NAME;
    if (node->e.flags & GSFS_F_LOCKED)
        return GSFS_ERR_LOCKED;
    if (!(to_folder->e.flags & GSFS_F_FOLDER))
        return GSFS_ERR_NOT_FOLDER;

    struct gsfs_node other;
    if (gsfs_find(fs, to_folder, new_name, len, &other) == GSFS_OK &&
        !(other.block == node->block && other.index == node->index))
        return GSFS_ERR_EXISTS;

    int err;
    if (folder_goal(to_folder) == node->goal) {
        /* Same folder: just a new name. */
        set_name(&node->e, new_name, len);
        if ((err = save_entry(fs, node)) || (err = touch_folder(fs, to_folder)))
            return err;
        return commit(fs);
    }

    struct gsfs_node slot;
    if ((err = take_slot(fs, to_folder, &slot)))
        return err;
    slot.e = node->e;
    set_name(&slot.e, new_name, len);
    if ((err = note_move(fs, slot.e.id, slot.folder, slot.slot)) ||
        (err = save_entry(fs, &slot)))
        return err;

    /* The old entry may have shifted if the folder was refreshed. */
    if ((err = gsfs_reload(fs, node)) == GSFS_OK) {
        node->e.flags = 0;
        err = save_entry(fs, node);
    }
    /* Both folders have changed. */
    if (!err)
        err = touch_parent(fs, node);
    if (!err)
        err = touch_folder(fs, to_folder);
    *node = slot;
    if (err)
        return err;
    return commit(fs);
}

int gsfs_save(struct gsfs *fs, struct gsfs_node *node)
{
    if (node->index == GSFS_ROOT_INDEX)
        return save_root(fs, &node->e);
    int err = save_entry(fs, node);
    return err ? err : commit(fs);
}

int gsfs_set_type(struct gsfs *fs, struct gsfs_node *node, const char *type)
{
    set_type(&node->e, type);
    return gsfs_save(fs, node);
}

int gsfs_set_flags(struct gsfs *fs, struct gsfs_node *node, u32 set, u32 clear)
{
    u32 allowed = GSFS_F_LOCKED | GSFS_F_INVISIBLE;
    node->e.flags = (node->e.flags | (set & allowed)) & ~(clear & allowed);
    int err;
    if (node->index == GSFS_ROOT_INDEX)
        return save_root(fs, &node->e);
    if ((err = save_entry(fs, node)))
        return err;
    return commit(fs);
}

int gsfs_create_path(struct gsfs *fs, const char *path, const char *type,
                     u32 flags, struct gsfs_node *out)
{
    /* Split "a/b/name" into the folder "a/b" and "name". */
    usize len = strlen(path);
    usize cut = len;
    while (cut > 0 && path[cut - 1] != '/')
        cut--;

    struct gsfs_node folder;
    if (cut <= 1) {
        gsfs_root(fs, &folder);
    } else {
        char parent[1024];
        if (cut >= sizeof(parent))
            return GSFS_ERR_BAD_NAME;
        memcpy(parent, path, cut - 1);
        parent[cut - 1] = '\0';
        int err = gsfs_lookup(fs, parent, &folder);
        if (err)
            return err;
    }
    return gsfs_create(fs, &folder, path + cut, type, flags, out);
}

int gsfs_delete(struct gsfs *fs, struct gsfs_node *node)
{
    if (node->index == GSFS_ROOT_INDEX)
        return GSFS_ERR_BAD_NAME;
    if (node->e.flags & GSFS_F_LOCKED)
        return GSFS_ERR_LOCKED;
    if (node->e.flags & GSFS_F_FOLDER) {
        u64 pos = 0;
        struct gsfs_node child;
        int r = gsfs_folder_next(fs, node, &pos, &child);
        if (r < 0)
            return r;
        if (r == 1)
            return GSFS_ERR_NOT_EMPTY;
    }

    int err;
    if ((err = free_fork(fs, &node->e.data)) || (err = free_fork(fs, &node->e.resource)))
        return err;
    node->e.flags = 0;
    if ((err = save_entry(fs, node)) || (err = touch_parent(fs, node)))
        return err;
    return commit(fs);
}

/* ---- Fragmentation ---- */

int gsfs_pieces(struct gsfs *fs, const struct gsfs_node *node, int fork, u64 *pieces)
{
    const struct gsfs_fork *f = fork == GSFS_RESOURCE ? &node->e.resource : &node->e.data;
    struct run_iter it;
    struct gsfs_extent run;
    int r = 0;
    *pieces = 0;
    iter_start(&it, f);
    while ((r = run_next(fs, &it, &run)) == 1)
        (*pieces)++;
    return r < 0 ? r : GSFS_OK;
}

/* Rewrite one fork as a single run. If there's no single gap big
 * enough, the file is left as it is: nothing is lost. */
int gsfs_defrag(struct gsfs *fs, struct gsfs_node *node, int fork)
{
    if (node->e.flags & GSFS_F_FOLDER)
        return GSFS_OK;
    struct gsfs_fork *f = pick_fork(&node->e, fork);

    u64 pieces;
    int err = gsfs_pieces(fs, node, fork, &pieces);
    if (err || pieces <= 1)
        return err;

    u64 blocks = (f->size + GSFS_BLOCK_SIZE - 1) / GSFS_BLOCK_SIZE;
    u64 start;
    if ((err = alloc_run(fs, blocks, node->goal, &start)))
        return err == GSFS_ERR_NO_SPACE ? GSFS_ERR_NO_GAP : err;

    /* Copy first, then switch the entry over, then free the old runs, so
     * the file is never in a half-moved state on disk. */
    struct run_iter it;
    struct gsfs_extent run;
    u64 dest = start;
    int r = 0;
    iter_start(&it, f);
    while ((r = run_next(fs, &it, &run)) == 1) {
        for (u64 j = 0; j < run.count && dest < start + blocks; j++, dest++) {
            if (read_block(fs, run.start + j, fs->block) ||
                write_blocks(fs, dest, 1, fs->block))
                return GSFS_ERR_IO;
        }
    }
    if (r < 0)
        return r;

    struct gsfs_fork old = *f;
    u64 size = f->size;
    memset(f, 0, sizeof(*f));
    f->size = size;
    f->extent_count = 1;
    f->extents[0] = (struct gsfs_extent){ start, blocks };

    if ((err = save_entry(fs, node)) || (err = free_fork(fs, &old)))
        return err;
    return commit(fs);
}

/* ---- Folder compaction ---- */

int gsfs_folder_usage(struct gsfs *fs, const struct gsfs_node *folder,
                      u64 *items, u64 *blocks)
{
    struct gsfs_node child;
    u64 pos = 0;
    int r;
    *items = 0;
    *blocks = folder->e.data.size / GSFS_BLOCK_SIZE;
    while ((r = gsfs_folder_next(fs, folder, &pos, &child)) == 1)
        (*items)++;
    return r < 0 ? r : GSFS_OK;
}

static u64 blocks_needed(u64 items)
{
    u64 b = (items + GSFS_ENTRIES_PER_BLOCK - 1) / GSFS_ENTRIES_PER_BLOCK;
    return b ? b : 1;
}

bool gsfs_wants_compact(struct gsfs *fs, const struct gsfs_node *folder)
{
    u64 items, blocks;
    if (!(folder->e.flags & GSFS_F_FOLDER))
        return false;
    if (gsfs_folder_usage(fs, folder, &items, &blocks))
        return false;
    return blocks > 1 && blocks_needed(items) * 2 <= blocks;
}

/* Slide every item to the front of the folder, then free the empty
 * blocks at the end. Items keep their contents; only their place in the
 * folder changes. */
int gsfs_compact_folder(struct gsfs *fs, struct gsfs_node *folder, u64 *freed_blocks)
{
    struct gsfs_fork *f = &folder->e.data;
    u64 slots = f->size / GSFS_ENTRY_SIZE;
    u64 dst = 0;
    struct gsfs_entry moving, was;
    int err;

    *freed_blocks = 0;
    if (!(folder->e.flags & GSFS_F_FOLDER))
        return GSFS_ERR_NOT_FOLDER;
    if ((err = ix_mark(fs)))
        return err;

    for (u64 src = 0; src < slots; src++) {
        u64 sb = folder_block(f, src / GSFS_ENTRIES_PER_BLOCK);
        u32 si = (u32)(src % GSFS_ENTRIES_PER_BLOCK);
        if (!sb || read_block(fs, sb, fs->block))
            return GSFS_ERR_IO;
        struct gsfs_entry *e = (void *)(fs->block + si * GSFS_ENTRY_SIZE);
        if (!(e->flags & GSFS_F_USED))
            continue;
        if (src != dst) {
            /* Put the item in its new slot first, then clear the old one,
             * so it's never missing from the folder. */
            memcpy(&moving, e, sizeof(moving));
            u64 db = folder_block(f, dst / GSFS_ENTRIES_PER_BLOCK);
            u32 di = (u32)(dst % GSFS_ENTRIES_PER_BLOCK);
            if ((err = note_move(fs, moving.id, folder->e.id, dst)) ||
                read_block(fs, db, fs->block))
                return err ? err : GSFS_ERR_IO;
            memcpy(&was, fs->block + di * GSFS_ENTRY_SIZE, GSFS_ENTRY_SIZE);
            memcpy(fs->block + di * GSFS_ENTRY_SIZE, &moving, GSFS_ENTRY_SIZE);
            if (write_blocks(fs, db, 1, fs->block))
                return GSFS_ERR_IO;
            index_entry(fs, folder->e.id, dst, &was, &moving);
            if (read_block(fs, sb, fs->block))
                return GSFS_ERR_IO;
            memset(fs->block + si * GSFS_ENTRY_SIZE, 0, GSFS_ENTRY_SIZE);
            if (write_blocks(fs, sb, 1, fs->block))
                return GSFS_ERR_IO;
            index_entry(fs, folder->e.id, src, &moving, NULL);
        }
        dst++;
    }

    /* Keep just enough blocks for the items, and free the rest. */
    u64 keep = blocks_needed(dst);
    u64 old_blocks = slots / GSFS_ENTRIES_PER_BLOCK;
    if (keep >= old_blocks)
        return commit(fs);               /* ends the change: clears the mark */

    u64 left = keep;
    u32 runs = 0;
    for (u32 i = 0; i < f->extent_count; i++) {
        struct gsfs_extent *run = &f->extents[i];
        if (left >= run->count) {
            left -= run->count;
            runs++;
            continue;
        }
        if ((err = mark_run(fs, run->start + left, run->count - left, false)))
            return err;
        run->count = left;
        if (left)
            runs++;
        left = 0;
    }
    for (u32 i = runs; i < GSFS_INLINE_EXTENTS; i++)
        f->extents[i] = (struct gsfs_extent){ 0, 0 };
    f->extent_count = runs;
    f->size = keep * GSFS_BLOCK_SIZE;
    *freed_blocks = old_blocks - keep;

    if ((err = save_entry(fs, folder)))
        return err;
    return commit(fs);
}

const char *gsfs_error(int err)
{
    switch (err) {
    case GSFS_OK:              return "OK";
    case GSFS_ERR_IO:          return "Disk error";
    case GSFS_ERR_NOT_FOUND:   return "Not found";
    case GSFS_ERR_EXISTS:      return "Already exists";
    case GSFS_ERR_NO_SPACE:    return "Disk full";
    case GSFS_ERR_NOT_FOLDER:  return "Not a folder";
    case GSFS_ERR_BAD_NAME:    return "Bad name";
    case GSFS_ERR_NOT_EMPTY:   return "Folder not empty";
    case GSFS_ERR_LOCKED:      return "Locked";
    case GSFS_ERR_BAD_VOLUME:  return "Not a GS/OS 64 volume";
    case GSFS_ERR_TOO_SMALL:   return "Disk too small";
    case GSFS_ERR_FOLDER_FULL: return "Folder can't grow: disk too full";
    case GSFS_ERR_NO_GAP:      return "No single gap big enough yet";
    case GSFS_ERR_OLD_VOLUME:  return "Made by an older GS/OS 64: make a new disk (make new-disk)";
    default:                   return "Unknown error";
    }
}
