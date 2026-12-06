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
 *   after that    folders and file data
 *
 * All numbers are little-endian. */
#ifndef GSFS_FORMAT_H
#define GSFS_FORMAT_H

#include <stdint.h>
#include "gs_id.h"

#define GSFS_MAGIC            "GSOS64FS"
#define GSFS_VERSION          4        /* 4: owners and groups are ids, each disk has its own
                                           built-in ids; 3: every entry has an id;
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
    uint8_t  reserved[464 - sizeof(struct gs_builtin_ids)];
    struct gsfs_entry root;                         /* the volume's root folder */
};

_Static_assert(sizeof(struct gsfs_fork) == 88, "fork size");
_Static_assert(sizeof(struct gsfs_entry) == GSFS_ENTRY_SIZE, "entry size");
_Static_assert(sizeof(struct gsfs_super) == 1024, "super size");
_Static_assert(sizeof(struct gsfs_overflow) == GSFS_BLOCK_SIZE, "overflow size");

#endif
