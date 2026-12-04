/* GS/OS 64 system call API.
 *
 * This is the contract between programs and the kernel, shared by both.
 * Like ProDOS and GS/OS, a program never touches the disk or hardware
 * itself: it asks the system by call number, with its parameters.
 *
 * How a call is made (64-bit ARM, the same convention as Linux):
 *   x8 = call number, x0 to x5 = parameters, "svc #0", result in x0.
 *   A negative result is an error code (GS_ERR_...).
 *
 * Programs normally use libgs (gs.h), which wraps these as C functions. */
#ifndef GS_API_H
#define GS_API_H

#include "types.h"

/* ---- Call numbers ---- */
enum {
    GS_CALL_EXIT        = 0,    /* (code) */
    GS_CALL_WRITE       = 1,    /* (fd, buf, len) -> bytes */
    GS_CALL_READ        = 2,    /* (fd, buf, len) -> bytes */
    GS_CALL_OPEN        = 3,    /* (path, mode, type) -> fd */
    GS_CALL_CLOSE       = 4,    /* (fd) */
    GS_CALL_INFO        = 5,    /* (path, struct gs_file_info *) */
    GS_CALL_READ_FOLDER = 6,    /* (fd, struct gs_file_info *) -> 1 item, 0 end */
    GS_CALL_CREATE      = 7,    /* (path, type, is_folder) */
    GS_CALL_DELETE      = 8,    /* (path) */
    GS_CALL_RENAME      = 9,    /* (old path, new path): rename or move */
    GS_CALL_SET_LOCK    = 10,   /* (path, locked) */
    GS_CALL_SET_PREFIX  = 11,   /* (path) */
    GS_CALL_GET_PREFIX  = 12,   /* (buf, len) */
    GS_CALL_GET_HOME    = 13,   /* (buf, len) */
    GS_CALL_SPAWN       = 14,   /* (path, argc, argv) -> task id */
    GS_CALL_WAIT        = 15,   /* (task id) -> exit code */
    GS_CALL_SLEEP       = 16,   /* (milliseconds) */
    GS_CALL_TIME        = 17,   /* () -> seconds since 1970 */
    GS_CALL_UPTIME      = 18,   /* () -> milliseconds since start-up */
    GS_CALL_TASKS       = 19,   /* (struct gs_task_info *, max) -> count */
    GS_CALL_VOLUME      = 20,   /* (struct gs_volume_info *) */
    GS_CALL_DEFRAG_FILE = 21,   /* (path): rewrite a file as one piece */
    GS_CALL_POWER       = 22,   /* (GS_POWER_...) */
    GS_CALL_COMPACT     = 23,   /* (path) -> bytes given back by a folder */
    GS_CALL_SYSTEM      = 24,   /* (struct gs_system_info *): memory and CPU */
    GS_CALL_SPAWN_AS    = 25,   /* (path, argc, argv, struct gs_identity *): system only */
    GS_CALL_GET_USER    = 26,   /* (struct gs_user_info *) */
    GS_CALL_SET_OWNER   = 27,   /* (path, uid, group): admin only */
    GS_CALL_SET_ACCESS  = 28,   /* (path, permissions): owner or admin */
    GS_CALL_STOP        = 29,   /* (task id) */
    GS_CALL_RANDOM      = 30,   /* (buf, len) */
    GS_CALL_CONSOLE     = 31,   /* (GS_CONSOLE_GRAB / GS_CONSOLE_RELEASE) */
    GS_CALL_WAIT_HOTKEY = 32,   /* () waits for the task menu key, Ctrl-T */
    GS_CALL_READ_KEY    = 33,   /* (timeout ms) -> a key, or 0 if none came */
    GS_CALL_COUNT
};

/* ---- Standard file numbers ---- */
#define GS_STDIN   0
#define GS_STDOUT  1
#define GS_STDERR  2

/* ---- Open modes ---- */
#define GS_OPEN_READ   1
#define GS_OPEN_WRITE  2     /* contents are replaced when the file is closed */

/* ---- File flags (match the disk format) ---- */
#define GS_FLAG_FOLDER     0x02
#define GS_FLAG_INVISIBLE  0x04
#define GS_FLAG_LOCKED     0x08

/* ---- Users and groups ---- */
#define GS_UID_SYSTEM       0          /* the system itself: init, login, tidy */
#define GS_UID_FIRST_USER   1000
#define GS_GROUP_SYSTEM     0
#define GS_GROUP_ADMIN      1          /* can do everything */
#define GS_GROUP_USERS      2
#define GS_GROUP_GUEST      3

/* ---- Access: C R U D X for the owner, the group and everyone ----
 * (see gsfs_format.h). GS_PERM_ values are one person's five letters. */
#define GS_PERM_CREATE      0x10       /* folder: add things inside */
#define GS_PERM_READ        0x08       /* open; look inside a folder */
#define GS_PERM_UPDATE      0x04       /* change; rename */
#define GS_PERM_DELETE      0x02       /* delete it */
#define GS_PERM_RUN         0x01       /* run a program or APP */
#define GS_PERM_ALL         0x1f
#define GS_PERM_OWNER_SHIFT 10
#define GS_PERM_GROUP_SHIFT 5
#define GS_PERM_RUN_AS_OWNER 0x8000    /* program acts as its file's owner */
#define GS_ACCESS(owner, group, everyone) \
    (((owner) << GS_PERM_OWNER_SHIFT) | ((group) << GS_PERM_GROUP_SHIFT) | (everyone))

/* ---- Console ---- */
#define GS_CONSOLE_GRAB     1          /* only this task may use the screen */
#define GS_CONSOLE_RELEASE  2
#define GS_KEY_TASK_MENU    0x14       /* Ctrl-T */

/* ---- Power ---- */
#define GS_POWER_SHUTDOWN  1
#define GS_POWER_RESTART   2

/* ---- Errors ---- */
enum {
    GS_OK                =  0,
    GS_ERR_IO            = -1,
    GS_ERR_NOT_FOUND     = -2,
    GS_ERR_EXISTS        = -3,
    GS_ERR_NO_SPACE      = -4,
    GS_ERR_NOT_FOLDER    = -5,
    GS_ERR_BAD_NAME      = -6,
    GS_ERR_NOT_EMPTY     = -7,
    GS_ERR_LOCKED        = -8,
    GS_ERR_BAD_VOLUME    = -9,
    GS_ERR_TOO_SMALL     = -10,
    GS_ERR_FOLDER_FULL   = -11,
    GS_ERR_NO_GAP        = -12,
    GS_ERR_BAD_ADDRESS   = -20,
    GS_ERR_TOO_MANY      = -21,
    GS_ERR_NOT_PROGRAM   = -22,
    GS_ERR_BAD_FILE      = -23,
    GS_ERR_NO_MEMORY     = -24,
    GS_ERR_NO_TASK       = -25,
    GS_ERR_BAD_CALL      = -26,
    GS_ERR_IS_FOLDER     = -27,
    GS_ERR_TOO_BIG       = -28,
    GS_ERR_DENIED        = -29,
};

/* ---- Structures ---- */

struct gs_file_info {
    char name[256];
    char type[8];
    u32  flags;
    u16  permissions;
    u16  reserved;
    u32  owner;
    u32  group;
    u64  size;               /* data fork */
    u64  resource_size;
    u64  created;            /* seconds since 1970 */
    u64  modified;
    u64  pieces;             /* files: how many runs of blocks it's in */
    u64  items;              /* folders: how many items */
    u64  blocks;             /* folders: blocks it uses */
};

struct gs_task_info {
    int  id;
    u32  uid;                /* who it runs as (real user) */
    char name[24];
    char state[12];          /* "Active", "Background", "Waiting" */
    u64  ticks;              /* CPU used, in heartbeats */
    int  is_program;         /* 1 = a program, 0 = part of the system */
};

struct gs_identity {         /* for GS_CALL_SPAWN_AS */
    u32  uid;
    u32  group;
    u32  colour;             /* 0 to 5: green, yellow, orange, red, purple, blue */
    char name[32];
    char home[256];
};

struct gs_user_info {
    u32  uid;                /* who the program is acting as */
    u32  group;
    u32  real_uid;           /* who started it */
    u32  colour;
    char name[32];
    char home[256];
};

struct gs_system_info {
    u64  memory_total;       /* bytes */
    u64  memory_free;
    u64  ticks;              /* heartbeats since start-up (100 a second) */
    u64  idle_ticks;         /* of those, how many the CPU was idle */
    u32  task_count;
};

struct gs_volume_info {
    char name[256];
    u64  total_bytes;
    u64  free_bytes;
};


#endif
