/* GS/OS 64 programs: loading them from disk, their open files and
 * their place in the folder tree. */
#ifndef PROCESS_H
#define PROCESS_H

#include "types.h"
#include "gsfs.h"
#include "arch_frame.h"

#define MAX_FILES  16
#define PATH_LEN   512

enum fd_kind { FD_NONE = 0, FD_CONSOLE, FD_FILE, FD_FOLDER };

struct open_file {
    enum fd_kind kind;
    int mode;                      /* GS_OPEN_READ / GS_OPEN_WRITE */
    char path[PATH_LEN];
    char type[8];
    struct gsfs_node node;
    u64 pos;
    u8 *buf;                       /* writes collect here until close */
    u64 buf_len;
    u64 buf_pages;
};

struct process {
    u64 *space;
    char prefix[PATH_LEN];         /* current folder */
    char home[PATH_LEN];
    u32 uid, gid;                  /* who it acts as */
    u32 real_uid;                  /* who started it */
    u32 colour;
    char user_name[32];
    struct open_file files[MAX_FILES];
};

struct gs_identity;

/* Called once the disk is mounted. */
void process_init(const char *volume_name);

/* Starts a program (BIN) or application package (APP).
 * `path` is a full path. Returns the new task's id, or an error. */
int  process_spawn(struct process *parent, const char *path, int argc, const char *const *argv);
/* The same, but as another user (used by login). */
int  process_spawn_as(struct process *parent, const char *path, int argc, const char *const *argv,
                      const struct gs_identity *who);
/* Ask a program to stop. It ends the next time it would run. */
int  process_stop(struct process *asker, int id);
int  process_wait(int id);
struct frame *process_exit(struct frame *f, int code);

/* Turn a program's path (relative, "Home/...", "..") into a full path. */
int  path_resolve(struct process *p, const char *in, char *out);

/* Safe access to a program's memory from the kernel. */
bool user_range_ok(struct process *p, u64 addr, u64 len, bool write);
int  copy_string_in(struct process *p, char *dst, u64 user_src, usize max);

/* Permissions */
bool is_admin(const struct process *p);
bool may(const struct process *p, const struct gsfs_entry *e, int want);
/* Finds a path, checking the program may pass through every folder on
 * the way and, if `want` is set, may read/write/run the item itself. */
int  checked_lookup(struct process *p, struct gsfs *fs, const char *path, int want,
                    struct gsfs_node *out);
/* Checks the program may add to or remove from the folder holding `path`. */
/* The folder a path is in, checking R (and `want`) on it. */
int  checked_parent(struct process *p, struct gsfs *fs, const char *path, int want,
                    struct gsfs_node *out);
/* Sticky folders: only an item's owner (or an admin) may remove it. */

/* Files */
void files_close_all(struct process *p);
int  file_close(struct process *p, int fd);

#endif
