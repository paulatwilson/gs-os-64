/* A B-tree: records found by a key, kept in order, a page at a time.
 * Shared by the filesystem's index (gsfs.c, in the kernel and mkvol) and,
 * later, libgs's databases (gsdb), so it uses no library calls.
 *
 * - The tree is a run of 4 KB pages: page 0 describes it, the rest are
 *   its nodes and spare pages. Whoever opens it says how to read, write
 *   and add a page (struct btree_store): blocks of a disk, or a file.
 * - Keys are 1 to BTREE_KEY_MAX bytes; a key and its value together are
 *   up to BTREE_RECORD_MAX bytes, so every page holds at least four.
 * - Order: the caller's compare function, or plain bytes (shorter first
 *   when one key starts the other) if none is given.
 * - Every page is checked as it's read: a damaged tree gives
 *   BTREE_ERR_DAMAGED, never a crash.
 *
 * Not safe against a cut-off write on its own: the filesystem marks its
 * index as being changed and rebuilds it if a change didn't finish. */
#ifndef BTREE_H
#define BTREE_H

#include "types.h"

#define BTREE_PAGE        4096
#define BTREE_KEY_MAX     255
#define BTREE_RECORD_MAX  1000      /* key + value */
#define BTREE_DEPTH_MAX   16

enum {
    BTREE_OK          =  0,
    BTREE_ERR_IO      = -1,         /* the same numbers as GS_ERR_... */
    BTREE_ERR_NOT_FOUND = -2,
    BTREE_ERR_EXISTS  = -3,
    BTREE_ERR_NO_SPACE = -4,        /* the store couldn't add a page */
    BTREE_ERR_DAMAGED = -23,        /* GS_ERR_BAD_FILE */
    BTREE_ERR_TOO_BIG = -28,        /* key or record too long, or empty key */
};

/* How to reach the pages. Each returns BTREE_OK or an error. */
struct btree_store {
    void *ctx;
    int (*read)(void *ctx, u32 page, void *buf);
    int (*write)(void *ctx, u32 page, const void *buf);
    int (*grow)(void *ctx, u32 *page);    /* a new page after the last */
};

/* < 0, 0 or > 0, as a is before, the same as, or after b. */
typedef int (*btree_compare)(void *ctx, const u8 *a, usize alen, const u8 *b, usize blen);

/* A record, as copied out of the tree. */
struct btree_item {
    u16 key_len, value_len;
    u8  key[BTREE_KEY_MAX];
    u8  value[BTREE_RECORD_MAX];
};

/* The open tree: about 18 KB, all of it working space, so nothing is
 * allocated and little stack is used. */
struct btree {
    const struct btree_store *store;
    btree_compare compare;
    void *compare_ctx;
    u32 root, free, pages, depth;
    u64 count;
    u8  page[3][BTREE_PAGE] __attribute__((aligned(16)));
    u8  work[BTREE_PAGE + BTREE_RECORD_MAX + 16];   /* a split's records */
    u16 at[BTREE_PAGE / 5 + 2];                     /* ...and where each is */
    u8  sep[BTREE_KEY_MAX];                         /* a key going up */
};

/* Make a new, empty tree in an empty store (it adds pages 0 and 1). */
int  btree_create(struct btree *t, const struct btree_store *store,
                  btree_compare compare, void *compare_ctx);
/* Open a tree made before. BTREE_ERR_DAMAGED if page 0 isn't one. */
int  btree_open(struct btree *t, const struct btree_store *store,
                btree_compare compare, void *compare_ctx);
u64  btree_count(const struct btree *t);

/* How btree_put treats a key that's there already, or isn't. */
#define BTREE_ADD     1             /* new keys only: else BTREE_ERR_EXISTS */
#define BTREE_REPLACE 2             /* existing keys only: else BTREE_ERR_NOT_FOUND */
#define BTREE_SET     3             /* either */

int  btree_put(struct btree *t, const void *key, usize key_len,
               const void *value, usize value_len, int how);
int  btree_delete(struct btree *t, const void *key, usize key_len);
/* The record with exactly this key. */
int  btree_get(struct btree *t, const void *key, usize key_len, struct btree_item *out);
/* The first record at or after the key (after it, if `after`), for going
 * through in order: start with no key (key_len 0), then pass each key
 * found with after = true. BTREE_ERR_NOT_FOUND at the end. */
int  btree_seek(struct btree *t, const void *key, usize key_len, bool after,
                struct btree_item *out);

/* Checks the whole tree: every page well formed, every key in order and
 * between its neighbours above, every leaf as deep, the count right, and
 * every page used once (in the tree or on the spare list). For tests and
 * mkvol; `seen` is working space of at least pages / 8 + 1 bytes. */
int  btree_check(struct btree *t, u8 *seen, usize seen_size);

#endif
