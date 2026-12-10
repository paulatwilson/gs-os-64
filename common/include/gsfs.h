/* GS/OS 64 filesystem.
 * One implementation, shared by the kernel, the boot loader and the
 * Mac disk tool. It needs only a block device and a clock. */
#ifndef GSFS_H
#define GSFS_H

#include "types.h"
#include "block.h"
#include "gsfs_format.h"
#include "btree.h"

enum {
    GSFS_OK            =  0,
    GSFS_ERR_IO        = -1,
    GSFS_ERR_NOT_FOUND = -2,
    GSFS_ERR_EXISTS    = -3,
    GSFS_ERR_NO_SPACE  = -4,
    GSFS_ERR_NOT_FOLDER= -5,
    GSFS_ERR_BAD_NAME  = -6,
    GSFS_ERR_NOT_EMPTY = -7,
    GSFS_ERR_LOCKED    = -8,
    GSFS_ERR_BAD_VOLUME= -9,
    GSFS_ERR_TOO_SMALL = -10,
    GSFS_ERR_FOLDER_FULL = -11,
    GSFS_ERR_NO_GAP    = -12,   /* defrag: no single gap big enough */
    GSFS_ERR_OLD_VOLUME= -13,   /* made by an older GS/OS 64: build a new disk */
};

#define GSFS_ROOT_INDEX 0xffffffffu

struct gsfs {
    struct block_device *dev;
    struct gsfs_super sb;
    u64 (*now)(void);                 /* current time, seconds since 1970 */
    void (*new_id)(u8 id[16]);        /* a new file id (gsfs_make_id); NULL: read only */
    u8  block[GSFS_BLOCK_SIZE] __attribute__((aligned(16)));   /* scratch */
    u8  bmap[GSFS_BLOCK_SIZE] __attribute__((aligned(16)));    /* cached map block */
    u8  runs[GSFS_BLOCK_SIZE] __attribute__((aligned(16)));    /* cached overflow block */
    i64 bmap_index;
    bool bmap_dirty;
    u64 runs_block;                   /* which overflow block is cached, 0 = none */
    /* The index (gsfs_format.h): open once the disk is mounted. If a
     * change to it fails, ix_bad says it no longer matches the folders. */
    struct btree ix;
    struct btree_store ix_store;
    bool ix_open, ix_bad;
    u32 ix_pages;                     /* pages the index has handed out */
    bool ix_marked;                   /* index_changing is set on the disk */
    bool ix_rebuilt;                  /* mounting rebuilt it */
    u64 ix_items;                     /* ...with this many items */
    struct gsfs_fork ix_old;          /* its old blocks after it moved: freed
                                         once the header no longer points there */
    struct btree_item ix_item;        /* a record read from it */
};

/* A file or folder, plus where its entry lives on disk. */
struct gsfs_node {
    struct gsfs_entry e;
    u64 block;                        /* where the entry is stored */
    u32 index;
    u64 goal;                         /* where its data would ideally go: near its folder */
    /* Where its folder's entry is stored, so the folder's date can change
     * when this item is deleted or moved. In memory only. 0 = no folder. */
    u64 parent_block;
    u32 parent_index;
    /* Its folder's id and its slot there (GSFS_IX_ROOT for the root), as
     * the index records them. */
    u8  folder[16];
    u64 slot;
};

/* Volumes */
int  gsfs_format(struct gsfs *fs, struct block_device *dev, const char *name, u64 (*now)(void));
int  gsfs_mount(struct gsfs *fs, struct block_device *dev, u64 (*now)(void));
/* Lays out a version 7 UUID: 48 bits of milliseconds since 1970, then
 * 74 random bits (from `random`, 10 bytes), with the version and
 * variant bits set. Whoever mounts the disk for writing gives
 * gsfs.new_id, built on this with its own clock and random source. */
void gsfs_make_id(u8 id[16], u64 ms, const u8 random[10]);
const char *gsfs_volume_name(struct gsfs *fs);
int  gsfs_rename_volume(struct gsfs *fs, const char *name);
/* Set aside the crash area if the disk has none (mkvol only). */
int  gsfs_crash_area(struct gsfs *fs, u64 blocks);
int  gsfs_swap_area(struct gsfs *fs, u64 blocks);
u64  gsfs_free_bytes(struct gsfs *fs);
u64  gsfs_total_bytes(struct gsfs *fs);
/* The ids this disk made for the system and the built-in groups. */
const struct gs_builtin_ids *gsfs_builtin(struct gsfs *fs);

/* Finding things. Paths are "/Volume Name/Folder/File" or relative
 * to the root: "Folder/File". Names are case sensitive. */
void gsfs_root(struct gsfs *fs, struct gsfs_node *out);
/* Re-read a node's entry from disk, in case it has changed.
 * Returns GSFS_ERR_NOT_FOUND if it has since been deleted. */
int  gsfs_reload(struct gsfs *fs, struct gsfs_node *node);
int  gsfs_lookup(struct gsfs *fs, const char *path, struct gsfs_node *out);
int  gsfs_find(struct gsfs *fs, const struct gsfs_node *folder, const char *name,
               usize name_len, struct gsfs_node *out);
/* List a folder: start *pos at 0. Returns 1 for an entry, 0 at the end. */
int  gsfs_folder_next(struct gsfs *fs, const struct gsfs_node *folder, u64 *pos,
                      struct gsfs_node *out);

/* Reading and writing */
i64  gsfs_read(struct gsfs *fs, const struct gsfs_node *node, int fork,
               u64 offset, void *buf, u64 len);
int  gsfs_write_all(struct gsfs *fs, struct gsfs_node *node, int fork,
                    const void *data, u64 len);

/* Saving a fork a piece at a time, safely (see gsfs.c): start, add pieces
 * (each a whole number of blocks except the last), then finish, which
 * switches the file over and frees the old contents; or abort, which
 * frees the new pieces and leaves the file as it was. The fork's goal is
 * where to place it (a node's `goal`). */
struct gsfs_writer {
    struct gsfs_fork f;     /* the new contents, so far */
    u64 tail;               /* its last overflow block, 0 = none */
    u64 goal;               /* near where it should go */
    u64 next;               /* the block after the last piece, 0 = none yet */
    u64 bytes;              /* written so far */
    bool ended;             /* the last piece ended mid-block */
};
void gsfs_writer_start(struct gsfs_writer *w, u64 goal);
int  gsfs_writer_add(struct gsfs *fs, struct gsfs_writer *w, const void *data, u64 len);
int  gsfs_writer_finish(struct gsfs *fs, struct gsfs_writer *w, struct gsfs_node *node, int fork);
void gsfs_writer_abort(struct gsfs *fs, struct gsfs_writer *w);

/* Creating and deleting */
int  gsfs_create(struct gsfs *fs, struct gsfs_node *folder, const char *name,
                 const char *type, u32 flags, struct gsfs_node *out);
int  gsfs_create_path(struct gsfs *fs, const char *path, const char *type,
                      u32 flags, struct gsfs_node *out);
int  gsfs_delete(struct gsfs *fs, struct gsfs_node *node);
int  gsfs_move(struct gsfs *fs, struct gsfs_node *node, struct gsfs_node *to_folder,
               const char *new_name);
int  gsfs_set_flags(struct gsfs *fs, struct gsfs_node *node, u32 set, u32 clear);
/* Save changes made directly to a node's entry (owner, permissions). */
int  gsfs_save(struct gsfs *fs, struct gsfs_node *node);
int  gsfs_set_type(struct gsfs *fs, struct gsfs_node *node, const char *type);

/* Fragmentation */
int  gsfs_pieces(struct gsfs *fs, const struct gsfs_node *node, int fork, u64 *pieces);
int  gsfs_defrag(struct gsfs *fs, struct gsfs_node *node, int fork);

/* Folders grow by doubling. When at least half of a folder is wasted
 * space, compacting slides its items to the front and gives the empty
 * blocks back. */
int  gsfs_folder_usage(struct gsfs *fs, const struct gsfs_node *folder,
                       u64 *items, u64 *blocks);
bool gsfs_wants_compact(struct gsfs *fs, const struct gsfs_node *folder);
int  gsfs_compact_folder(struct gsfs *fs, struct gsfs_node *folder, u64 *freed_blocks);

/* The index. Where an item's entry is, from its id: GSFS_ERR_NOT_FOUND
 * if no item has it; GSFS_ERR_BAD_VOLUME if the index can't be used. */
int  gsfs_index_place(struct gsfs *fs, const u8 id[16], struct gsfs_ix_place *out);
/* Find an item by its id: the index says where, and each step down from
 * the root is checked against the folders. `check`, if given, is shown
 * each folder above the item, the root first, and gives GSFS_OK or an
 * error (below 0), which stops the search and is returned; it must only
 * look. `path`, if given, gets "/Volume/Folder/Name" (GSFS_ERR_BAD_NAME
 * if it's longer than `size`). An index found wrong is built again (if
 * the disk is writable, setting ix_rebuilt) and the search tried once
 * more; GSFS_ERR_BAD_VOLUME if that can't be done. */
typedef int (*gsfs_folder_fn)(void *ctx, const struct gsfs_node *folder);
int  gsfs_find_id(struct gsfs *fs, const u8 id[16], struct gsfs_node *out,
                  gsfs_folder_fn check, void *ctx, char *path, usize size);
/* Everything one person owns (kind GSFS_IX_OWNER) or one group has
 * (GSFS_IX_GROUP), one item at a time in id order: `first` true for the
 * first, then false with `cursor` as it was left. Each is checked against
 * the folders (a wrong index is built again, if the disk is writable).
 * GSFS_ERR_NOT_FOUND after the last. Safe to change or delete the item
 * found before asking for the next. */
int  gsfs_held_next(struct gsfs *fs, int kind, const u8 who[16], u8 cursor[16], bool first,
                    struct gsfs_node *out);
/* Build the index again from every folder. Mounting does this by itself
 * when the last change to it didn't finish, or it can't be opened.
 * Folders deeper than GSFS_IX_DEPTH stop it (GSFS_ERR_BAD_VOLUME). Two
 * items with the same id: the first found keeps it; `dups` counts them. */
#define GSFS_IX_DEPTH 256
int  gsfs_index_rebuild(struct gsfs *fs, u64 *items, u64 *dups);

const char *gsfs_error(int err);

#endif
