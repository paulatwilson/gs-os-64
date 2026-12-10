/* GS/OS 64 filesystem: the on-disk format.
 * Shared, unchanged, by the kernel, the boot loader and the Mac tools.
 *
 * A modern take on the ProDOS volume:
 *   - The volume's name is the name of its root folder: /Main Drive
 *   - Like ProDOS, a folder holds each file's details directly
 *   - Every file has a type (up to 5 characters) instead of an extension
 *   - Every file has two forks: data, and resources (icons, menus...)
 *   - Files are stored in runs of blocks, placed near their folder
 *   - Owner, group and access (C R U D X) for multiple users
 *
 * Layout (4 KB blocks):
 *   block 0       reserved for a boot block
 *   block 1       volume header, including the root folder's entry
 *   block 2...    free-space map: one bit per block, 1 = in use
 *   after that    folders, file data, and the index (see below)
 *
 * All numbers are little-endian. */
#ifndef GSFS_FORMAT_H
#define GSFS_FORMAT_H

#include <stdint.h>
#include "gs_id.h"

#define GSFS_MAGIC            "GSOS64FS"
#define GSFS_VERSION          5        /* 5: the index; 4: owners and groups are ids, each
                                           disk has its own built-in ids; 3: every entry has an id;
                                           2: C R U D X access.
                                           Older disks are refused: build a new one. */
#define GSFS_BLOCK_SIZE       4096
#define GSFS_SUPER_BLOCK      1
#define GSFS_BITMAP_START     2
#define GSFS_NAME_MAX         251
#define GSFS_TYPE_MAX         5
#define GSFS_INLINE_EXTENTS   4
#define GSFS_ENTRY_SIZE       512
#define GSFS_ENTRIES_PER_BLOCK (GSFS_BLOCK_SIZE / GSFS_ENTRY_SIZE)

/* Entry flags */
#define GSFS_F_USED       0x01
#define GSFS_F_FOLDER     0x02
#define GSFS_F_INVISIBLE  0x04     /* hidden, like the GS/OS invisible flag */
#define GSFS_F_LOCKED     0x08     /* the ProDOS lock */

/* Access: what the owner, the group and everyone else may do.
 * Five letters for each, C R U D X:
 *   C create   add things inside a folder
 *   R read     open a file; look inside or go through a folder
 *   U update   change a file; rename an item
 *   D delete   delete the item
 *   X run      run a program or an APP package
 * Owner in bits 10-14, group in bits 5-9, everyone in bits 0-4. */
#define GSFS_A_CREATE   0x10
#define GSFS_A_READ     0x08
#define GSFS_A_UPDATE   0x04
#define GSFS_A_DELETE   0x02
#define GSFS_A_RUN      0x01
#define GSFS_A_OWNER(a) ((uint16_t)((a) << 10))
#define GSFS_A_GROUP(a) ((uint16_t)((a) << 5))
#define GSFS_A_ALL(a)   ((uint16_t)(a))
#define GSFS_A_RUN_AS_OWNER 0x8000      /* a program acts as its file's owner */

/* What new items start with. */
#define GSFS_A_R   GSFS_A_READ
#define GSFS_A_RX  (GSFS_A_READ | GSFS_A_RUN)
#define GSFS_A_NEW_FOLDER  (GSFS_A_OWNER(0x1e) | GSFS_A_GROUP(GSFS_A_R) | GSFS_A_ALL(GSFS_A_R))   /* CRUD- -R--- -R--- */
#define GSFS_A_NEW_FILE    (GSFS_A_OWNER(0x0e) | GSFS_A_GROUP(GSFS_A_R) | GSFS_A_ALL(GSFS_A_R))   /* -RUD- -R--- -R--- */
#define GSFS_A_NEW_PROGRAM (GSFS_A_OWNER(0x0f) | GSFS_A_GROUP(GSFS_A_RX) | GSFS_A_ALL(GSFS_A_RX)) /* -RUDX -R--X -R--X */
#define GSFS_A_NEW_APP     (GSFS_A_OWNER(0x1f) | GSFS_A_GROUP(GSFS_A_RX) | GSFS_A_ALL(GSFS_A_RX)) /* CRUDX -R--X -R--X */

/* Forks */
#define GSFS_DATA     0
#define GSFS_RESOURCE 1

/* A run of consecutive blocks */
struct gsfs_extent {
    uint64_t start;
    uint64_t count;
};

/* One fork's contents. The first 4 runs of blocks are stored here; if a
 * file needs more, "overflow" points to a chain of run blocks. */
struct gsfs_fork {
    uint64_t size;                                  /* in bytes */
    uint32_t extent_count;
    uint32_t reserved;
    struct gsfs_extent extents[GSFS_INLINE_EXTENTS];
    uint64_t overflow;
};

/* An overflow block: up to 255 more runs, and the next block in the chain. */
#define GSFS_OVERFLOW_MAGIC   "RUNS"
#define GSFS_OVERFLOW_RUNS    255

struct gsfs_overflow {
    char     magic[4];
    uint32_t count;
    uint64_t next;                                  /* 0 = end of chain */
    struct gsfs_extent extents[GSFS_OVERFLOW_RUNS];
};

/* A file or folder. Folders store an array of these in their data fork. */
struct gsfs_entry {
    uint32_t flags;
    uint16_t name_length;
    uint16_t permissions;
    char     type[8];                               /* e.g. "TXT", "SYS", "APP" */
    gs_id    owner;                                 /* a person (or the system) */
    gs_id    group;
    uint64_t created;                               /* seconds since 1970 */
    uint64_t modified;
    struct gsfs_fork data;
    struct gsfs_fork resource;
    uint32_t aux_type;                              /* ProDOS-style extra info */
    char     name[GSFS_NAME_MAX + 1];               /* UTF-8, case sensitive */
    /* The file's own id: a UUID (version 7: the time it was made, in
     * milliseconds, then random bits). Given when the file or folder is
     * made and never changed: renaming, moving and saving keep it; a copy
     * is a new file, so it gets a new one. */
    uint8_t  id[16];
};

/* Block 1: the volume header */
struct gsfs_super {
    char     magic[8];
    uint32_t version;
    uint32_t block_size;
    uint64_t total_blocks;
    uint64_t bitmap_start;
    uint64_t bitmap_blocks;
    uint64_t free_blocks;
    /* Made fresh by mkvol for each disk, never fixed in the code. A new
     * file belongs to the system until the kernel gives it an owner. */
    struct gs_builtin_ids builtin;
    /* The index: a B-tree (common/btree.c), its page n in the fork's
     * block n. In no folder, so no program can reach it. Never more than
     * GSFS_INLINE_EXTENTS runs: it grows like a folder (gsfs.c). */
    struct gsfs_fork index;
    /* 1 while a change that touches the index is under way: set before
     * the first entry is written, cleared by the header write that ends
     * the change. Found set at start-up, the index is rebuilt from the
     * folders (gsfs_index_rebuild). */
    uint32_t index_changing;
    uint32_t reserved0;
    /* An item being moved (between folders, or along one by compacting):
     * written with the mark, before either slot. Moving writes the new
     * slot, then clears the old one; cut short between the two, the item
     * is in both. The rebuild then keeps the copy at moving_folder,
     * moving_slot and clears the other: the move is finished. All zeros:
     * none. */
    uint8_t  moving[16];
    uint8_t  moving_folder[16];
    uint64_t moving_slot;
    /* The crash area (docs/system-log-spec.md): blocks the volume keeps
     * back, in no folder, so they never move. When the kernel stops, it
     * writes its crash report here with the polled disk driver; the next
     * start-up hands it to logkeeper. Set aside by mkvol (crash-area);
     * all zeros on a disk that has none. Paul's choice, 7 Dec 2026. */
    uint64_t crash_start;
    uint64_t crash_blocks;
    /* Contiguous blocks reserved by mkvol. Zero on volumes without swap. */
    uint64_t swap_start;
    uint64_t swap_blocks;
    uint8_t  reserved[464 - sizeof(struct gs_builtin_ids) - sizeof(struct gsfs_fork) - 80];
    struct gsfs_entry root;                         /* the volume's root folder */
};

/* The index's records (common/btree.c, plain byte order). Kept by
 * gsfs.c whenever an entry is written; the folders always win if the two
 * ever disagree.
 *   file:  GSFS_IX_FILE, the item's id    -> its folder's id, its slot
 *   owner: GSFS_IX_OWNER, owner id, item id   (no value)
 *   group: GSFS_IX_GROUP, group id, item id   (no value)
 * The slot is the entry's number in its folder (0 for the first), so a
 * folder moving to new blocks changes nothing here. The root folder's
 * folder id is all zeros and its slot GSFS_IX_ROOT. */
#define GSFS_IX_FILE   1
#define GSFS_IX_OWNER  2
#define GSFS_IX_GROUP  3
#define GSFS_IX_ROOT   0xffffffffffffffffull

struct gsfs_ix_place {
    uint8_t  folder[16];
    uint64_t slot;
} __attribute__((packed));

_Static_assert(sizeof(struct gsfs_fork) == 88, "fork size");
_Static_assert(sizeof(struct gsfs_entry) == GSFS_ENTRY_SIZE, "entry size");
_Static_assert(sizeof(struct gsfs_super) == 1024, "super size");
_Static_assert(sizeof(struct gsfs_overflow) == GSFS_BLOCK_SIZE, "overflow size");

/* The crash report at the start of the crash area. The text follows the
 * header, up to the end of the area. `count` is how many reports have been
 * written since one was last taken: more than 1 means it stopped again
 * before the last one was saved (only the newest is kept). */
#define GSFS_CRASH_MAGIC   "GSCRASH1"
#define GSFS_CRASH_BLOCKS  16           /* 64 KB */

struct gsfs_crash_head {
    char     magic[8];                  /* GSFS_CRASH_MAGIC while a report waits; zeros once taken */
    uint32_t count;
    uint32_t length;                    /* bytes of text after this header */
    uint64_t time;                      /* when it stopped, seconds since 1970 */
    uint64_t uptime_ms;                 /* how long it had been running */
    uint8_t  reserved[32];
};
_Static_assert(sizeof(struct gsfs_crash_head) == 64, "crash head size");

#endif
