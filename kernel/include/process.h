/* GS/OS 64 programs: loading them from disk, their open files and
 * their place in the folder tree. */
#ifndef PROCESS_H
#define PROCESS_H

#include "types.h"
#include "gsfs.h"
#include "arch_frame.h"

#define MAX_FILES  16
#define PATH_LEN   512

enum fd_kind { FD_NONE = 0, FD_CONSOLE, FD_FILE, FD_FOLDER, FD_OWNED };

struct open_file {
    enum fd_kind kind;
    int mode;                      /* GS_OPEN_READ / GS_OPEN_WRITE */
    int fork;                      /* GSFS_DATA or GSFS_RESOURCE */
    char path[PATH_LEN];
    char type[8];                  /* writing: the type the program gave, or "" */
    struct gsfs_node node;
    u64 pos;
    u8 *buf;                       /* writes collect here, up to SAVE_PIECE */
    u64 buf_len;
    u64 buf_pages;
    u8 *head;                      /* the first page saved, once buf has gone to disk */
    u64 head_len;
    bool head_lost;                /* no room to keep it: the type goes by the name */
    struct gsfs_writer saver;      /* full pieces go to disk through this */
    int failed;                    /* a write failed: close keeps the old file */
    u8 held[16], cursor[16];       /* FD_OWNED: whose things, and the last given */
};

/* A block of memory a program asked for (GS_CALL_NEW_MEMORY), or memory
 * lent to it by the system (the screen), which isn't its to free. */
#define MAX_BLOCKS 512
struct mem_block {
    u64 start;                     /* program address */
    u64 pages;
    bool lent;                     /* not the program's to free: the system's, or a share */
    bool counted;                  /* counts in block_pages (its own, or a share it made) */
    bool share;                    /* a share's memory (share.c): only share.c takes it away */
};

struct process {
    u64 *space;
    struct mem_block blocks[MAX_BLOCKS];   /* kept in address order */
    int block_count;
    u64 block_pages;               /* materialised heap pages and counted shares */
    u64 base_pages;                /* its code, data, stack and this record, in pages */
    u64 gpu_us;                    /* time the GPU spent on its work (Task Manager) */
    char prefix[PATH_LEN];         /* current folder */
    char home[PATH_LEN];
    gs_id uid, gid;                /* who it acts as */
    gs_id real_uid;                /* who started it */
    bool admin_on;                 /* the admin group counts only with this on:
                                      set by addo, passed on to its children */
    u32 colour;
    char user_name[32];
    int console;                   /* which console it uses (0 = the system's;
                                      GS_CONSOLE_DESKTOP: none, launched on the desktop) */
    int kept;                      /* its slot for GS_SPAWN_KEEP_OUTPUT, or -1 */
    int starter;                   /* the task that kept its output, or 0 */
    u32 rights;                    /* RIGHT_...: what its package lets it do */
    u8  app_id[16];                /* which app it is: its APP folder's id, or a
                                      plain program's own (gs_task_info.app) */
    struct open_file files[MAX_FILES];
};

struct gs_identity;

/* Rights: powerful things a program may do because its package says so
 * ("rights = power" in package.info). Only a package the system owns can
 * give them (see find_program in process.c). The system itself (init,
 * login) needs none. */
#define RIGHT_POWER  (1u << 0)     /* shut down or restart */

/* Called once the disk is mounted. */
void process_init(const char *volume_name);
/* Drive 0 was renamed from old_root ("/Main Drive") to new_name: every
 * path the kernel keeps (each program's current folder, home and open
 * files) follows it. Call with the files lock held. */
void process_drive_renamed(const char *old_root, const char *new_name);

/* Starts a program (BIN) or application package (APP).
 * `path` is a full path. Returns the new task's id, or an error. */
int  process_spawn(struct process *parent, const char *path, int argc, const char *const *argv);
/* The same, but as another user (used by login), and with GS_SPAWN_
 * flags (see gs_api.h). */
int  process_spawn_as(struct process *parent, const char *path, int argc, const char *const *argv,
                      const struct gs_identity *who, int flags);
/* Ask a program to stop. It ends the next time it would run. */
int  process_stop(struct process *asker, int id);
i64  process_quit(struct process *p, u64 op, u64 arg);   /* GS_CALL_QUIT */
bool process_quit_asked(void);    /* should the current program's key reads say GS_ERR_QUIT? */
int  process_wait(int id);
struct frame *process_exit(struct frame *f, int code);
/* As process_exit, but for a crash or a stop: files being saved keep
 * their old contents. */
struct frame *process_abandon(struct frame *f, int code);

/* Turn a program's path (relative, "Home/...", "..") into a full path. */
int  path_resolve(struct process *p, const char *in, char *out);

/* Check ownership and permissions, including swapped mappings. */
bool user_range_ok(struct process *p, u64 addr, u64 len, bool write);

/* Copy through the kernel's physical map after checking access. Copies
 * may page in with IRQs enabled. With IRQs masked they use resident pages
 * only, so exception reports can safely read the available stack. */
int  copy_string_in(struct process *p, char *dst, u64 user_src, usize max);
int  copy_from_user(struct process *p, void *dst, u64 user_src, u64 len);
int  copy_to_user(struct process *p, u64 user_dst, const void *src, u64 len);

/* Permissions */
/* The system itself (no process means the kernel), and the system or
 * the admin group. See access.c. */
bool is_system(const struct process *p);
bool is_system_id(const gs_id *id);
bool is_admin(const struct process *p);
/* GS_WHO_... for an identity, as if admin were on: "could be admin". */
u32  who_bits(const gs_id *uid, const gs_id *gid);
/* GS_WHO_... for a running program: admin only with admin on, plus
 * GS_WHO_CAN_ADMIN for anyone in the admin group. */
u32  process_who(const struct process *p);
bool may(const struct process *p, const struct gsfs_entry *e, int want);
/* Finds a path, checking the program may pass through every folder on
 * the way and, if `want` is set, may read/write/run the item itself. */
int  checked_lookup(struct process *p, struct gsfs *fs, const char *path, int want,
                    struct gsfs_node *out);
/* The same for an item found by its id (through the index): R on every
 * folder above it, `want` on the item itself. `path` gets where it is. */
int  checked_find_id(struct process *p, struct gsfs *fs, const u8 id[16], int want,
                     struct gsfs_node *out, char path[PATH_LEN]);
/* Checks the program may add to or remove from the folder holding `path`. */
/* The folder a path is in, checking R (and `want`) on it. */
int  checked_parent(struct process *p, struct gsfs *fs, const char *path, int want,
                    struct gsfs_node *out);
/* Sticky folders: only an item's owner (or an admin) may remove it. */

/* Memory blocks (memory.c). They are all given back when the program
 * ends, with the rest of its map. */
i64  memory_new(struct process *p, u64 bytes);      /* -> address, or an error */
bool memory_lazy_contains(const struct process *p, u64 va);
int  memory_fault_zero(struct process *p, u64 va);
int  memory_free(struct process *p, u64 address);
/* Lend the program `pages` pages of the system's own memory, starting at
 * physical address `pa` (the screen's framebuffer). Returns the program
 * address. Taking it back (memory_free, or the program ending) only
 * unmaps it: the pages stay the system's. */
i64  memory_lend(struct process *p, u64 pa, u64 pages);
/* Take back everything lent, before a program's map is freed. */
void memory_take_back_lent(struct process *p);
/* Shares (share.c): is there room for `pages` more pages of memory? */
bool memory_room(u64 pages);
/* Map a share's pages (listed in `pa`) into the program, writable or
 * not, counted in its memory or not. Returns the address, or an error. */
i64  memory_map_share(struct process *p, const u64 *pa, u64 pages, bool write, bool counted);
/* Take a share's block back out of the program's map (pages not freed). */
void memory_unmap_share(struct process *p, u64 address);

/* Files */
/* `keep_saves`: finish files being saved (an ordinary exit); false throws
 * the half-saves away and keeps the old files (a crash or a stop). */
void files_close_all(struct process *p, bool keep_saves);
int  file_close(struct process *p, int fd);

#endif
