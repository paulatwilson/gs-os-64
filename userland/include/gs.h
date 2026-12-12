/* libgs: the GS/OS 64 library for programs.
 *
 * Every GS/OS 64 program, including the shell and every command, talks to
 * the system only through these functions. Each one is a thin wrapper
 * around a system call (see gs_api.h), plus a few everyday helpers:
 * printing, strings and paths.
 *
 * A program is an ordinary C main():
 *
 *     #include "gs.h"
 *     int main(int argc, char **argv)
 *     {
 *         printf("Hello from GS/OS 64\n");
 *         return 0;
 *     }
 */
#ifndef GS_H
#define GS_H

#include <stdarg.h>
#include "types.h"
#include "gs_api.h"
#include "date.h"

/* ---- Colours (the six GS/OS 64 rainbow colours) ---- */
#define C_GREEN   "\x1b[38;5;70m"
#define C_YELLOW  "\x1b[38;5;214m"
#define C_ORANGE  "\x1b[38;5;208m"
#define C_RED     "\x1b[38;5;160m"
#define C_PURPLE  "\x1b[38;5;91m"
#define C_BLUE    "\x1b[38;5;38m"
#define C_GREY    "\x1b[38;5;245m"
#define C_WHITE   "\x1b[97m"
#define C_RESET   "\x1b[0m"

/* ---- Programs ---- */
void gs_exit(int code) __attribute__((noreturn));
/* Give up: end this program as stopped, with its reason ("out of memory
 * (line 38 of Points)"). The kernel keeps a crash report, and a program
 * opened on the desktop is named in a Stop alert. It prints nothing: say
 * it yourself first if there's a terminal to say it on. For bugs and
 * running out of something, not for a command that only failed (that's
 * gs_exit(1)). */
void gs_give_up(const char *reason) __attribute__((noreturn));
int  gs_spawn(const char *path, int argc, char **argv);   /* start, don't wait */
/* Start it in the GUI (the `open` command): it has no console, and the
 * Toolbox gives it windows. Don't wait for it. A person has one copy of
 * each app on the desktop: if it's already running for them, it's handed
 * the files instead (gs_hand_over) and its task id is returned. */
int  gs_spawn_on_desktop(const char *path, int argc, char **argv);
/* Start it on the desktop, keeping what it prints for me alone to read
 * with gs_read_kept (GS_SPAWN_KEEP_OUTPUT): how Tinker Workshop runs a
 * program. gs_read_kept never waits: bytes read, 0 for nothing new yet,
 * or GS_ERR_NO_TASK once it has ended and all of it was read. */
int  gs_spawn_kept(const char *path, int argc, char **argv);
int  gs_read_kept(int task_id, char *buf, int len);
/* main's argc and argv, kept by the start-up code for libraries. */
extern int gs_argc;
extern char **gs_argv;
/* Was I launched in the GUI? (My console is GS_CONSOLE_DESKTOP.) */
bool gs_on_desktop(void);
/* An app on the desktop that needs admin (docs/addo-spec.md): starts
 * addo, which shows the system's password box with `reason` ("Log Viewer
 * wants to read the system log.") and, on OK, opens this app again, with
 * the same arguments and admin on. GS_OK if addo started: then quit
 * straight away. On Cancel nothing opens. */
int  gs_reopen_as_admin(const char *reason);
int  gs_wait(int task_id);                                 /* its exit code */
int  gs_run(const char *path, int argc, char **argv);     /* start and wait */
void gs_sleep(u64 ms);
u64  gs_time(void);                    /* seconds since 1970 */
u64  gs_uptime(void);                  /* milliseconds since start-up */
int  gs_tasks(struct gs_task_info *list, int max);
int  gs_tasks_with_swap(struct gs_task_info *list, int max, u64 *swapped_bytes);
int  gs_swap_info(struct gs_swap_info *info);
i64  gs_swap_area(u64 mib);    /* zero queries, otherwise reserves for the next boot */
int  gs_power(int what);               /* GS_POWER_SHUTDOWN / GS_POWER_RESTART */
int  gs_system(struct gs_system_info *info);
int  gs_stop(int task_id);             /* ask a task to stop */
i64  gs_quit(int what, int arg);       /* GS_QUIT_... (see gs_api.h) */
/* Politely asks programs to quit, one at a time, before logout or
 * shutdown (quit.c). Programs that listen are asked: while one asks the
 * user (Save changes?) it has as long as it needs; one that goes quiet
 * for 5 seconds is stopped. If none says Cancel, the programs that don't
 * listen are then stopped, and the result is GS_OK. If one says Cancel,
 * nothing more is asked or stopped, its name and shell go in `who`, and
 * the result is GS_ERR_QUIT. Programs on the caller's own console are
 * left alone (they're waiting for it), and so is the system itself.
 * `everyone`: all users' programs (needs admin); otherwise just mine. */
int  gs_quit_programs(bool everyone, char *who, usize max);
int  gs_secure_random(void *buf, u64 len);
int  gs_random(void *buf, u64 len);

/* ---- Users ---- */
int  gs_get_user(struct gs_user_info *info);
int  gs_spawn_as(const char *path, int argc, char **argv, const struct gs_identity *who);
int  gs_set_owner(const char *path, const gs_id *owner, const gs_id *group);
void gs_new_id(gs_id *id);                /* a fresh id (gs_id.h) */
int  gs_set_access(const char *path, u32 permissions);
int  gs_set_type(const char *path, const char *type);   /* needs U; see filetype */
/* "I'm using this file, wait your turn": only one program at a time may
 * claim a file (needs U on it). wait: try again until it's free; else
 * GS_ERR_BUSY at once. Freed by gs_release, or when the program ends. */
int  gs_claim(const char *path, bool wait);
/* The task id of the program holding a claim on the file, 0 if none. */
int  gs_claim_holder(const char *path);
/* gs_error_text, but for GS_ERR_BUSY it names the program holding the
 * file: "In use by GS Edit" (or "In use by another program" if it isn't
 * one of yours). The text is kept until the next call. */
const char *gs_error_about(const char *path, int err);
int  gs_release(const char *path);

/* ---- Keyboard and screen ---- */
int  gs_console(int what, int arg);    /* GS_CONSOLE_... (see gs_api.h) */
int  gs_console_new(const gs_id *person);   /* login: a console for them */
int  gs_console_type(const void *keys, u32 len);   /* the window server: keys for the front console */
/* GS/Term in a window: give a shell console its own window and size (0, 0
 * ends it), read what's printed on it, type into it. See gs_api.h. */
int  gs_console_window(int console, int rows, int cols);
int  gs_console_window_read(int console, void *buf, u32 len);
int  gs_console_type_into(int console, const void *keys, u32 len);
int  gs_serial_quiet(const char *note);   /* say note on the serial line, then keep the consoles off it; system only */
int  gs_serial_loud(void);                /* the consoles on the serial line again; system only */
int  gs_console_key_bell(int bell);   /* ring this bell (0-31) when a key comes on my console; -1 for none */
int  gs_wait_hotkey(void);             /* waits for Ctrl-T: GS_HOTKEY_SERIAL, _SCREEN or _TERMINAL */
/* One byte from the keyboard, 0 to 255 (0 is Ctrl-Space), or
 * GS_ERR_NO_KEY if none came in time. Most programs want gs_get_key. */
int  gs_read_key(u64 timeout_ms);
/* Reads a line, with backspace. If `hidden`, nothing is shown (passwords).
 * Returns the length, or -1 if Ctrl-C was pressed. */
int  gs_read_line(char *buf, int max, bool hidden);

/* ---- Full-screen programs (screen.c) ----
 * Rows and columns count from 1, from the top left. */
int  gs_full_screen(bool on);          /* see GS_CONSOLE_FULL_SCREEN in gs_api.h */
void gs_screen_size(int *rows, int *columns);
void gs_move_to(int row, int column);
void gs_clear_screen(void);
void gs_clear_line(void);              /* from the cursor to the end of its line */
void gs_show_cursor(bool show);

/* A key, with special keys as one GS_KEY_ value each; 0 if none came in
 * time, or a negative error if the program is being stopped.
 * Shift, Ctrl and Alt held with a special key are added as the
 * GS_KEY_SHIFT, GS_KEY_CTRL and GS_KEY_ALT bits, so Shift-Left is
 * GS_KEY_LEFT | GS_KEY_SHIFT. GS_KEY_BASE() takes them off again.
 * (Terminals only say which were held for special keys, Tab and the
 * like; an ordinary letter typed with Shift just arrives as a capital.)
 * Ordinary keys are their character; Ctrl-A to Ctrl-Z are 1 to 26. */
int  gs_get_key(u64 timeout_ms);
#define GS_FOREVER          (~0UL)    /* wait for ever */

#define GS_KEY_BACKSPACE    8
#define GS_KEY_TAB          9
#define GS_KEY_RETURN       13
#define GS_KEY_ESCAPE       27
#define GS_KEY_UP           0x101
#define GS_KEY_DOWN         0x102
#define GS_KEY_LEFT         0x103
#define GS_KEY_RIGHT        0x104
#define GS_KEY_HOME         0x105
#define GS_KEY_END          0x106
#define GS_KEY_PAGE_UP      0x107
#define GS_KEY_PAGE_DOWN    0x108
#define GS_KEY_INSERT       0x109
#define GS_KEY_DELETE       0x10a  /* the forward delete key */
#define GS_KEY_CTRL_SPACE   0x10b  /* arrives as a 0 byte */
#define GS_KEY_SHIFT        0x1000
#define GS_KEY_ALT          0x2000
#define GS_KEY_CTRL         0x4000
#define GS_KEY_BASE(k)      ((k) & 0xfff)

/* The six user colours, 0 to 5 */
extern const char *const gs_colours[6];
extern const char *const gs_colour_names[6];

/* ---- Memory (memory.c) ----
 * malloc and friends work as in standard C. Big pieces (over 32 KB) go
 * back to the system when freed; small ones are kept for reuse. */
void *malloc(usize bytes);
void *calloc(usize count, usize size);
void *realloc(void *p, usize bytes);
void  free(void *p);
/* Whole blocks straight from the system, in 4 KB pages, zeroed. Most
 * programs should use malloc instead. NULL if there isn't room. */
void *gs_new_memory(u64 bytes);
int   gs_free_memory(void *block);

i64 gs_exchange(int op, void *bytes, u64 len);

/* ---- Files ---- */
int  gs_open(const char *path, int mode, const char *type);
int  gs_close(int fd);
i64  gs_read(int fd, void *buf, u64 len);
i64  gs_write(int fd, const void *buf, u64 len);
int  gs_info(const char *path, struct gs_file_info *info);
/* By the file's id (gs_file_info.id), wherever it is now: the same
 * checks as its path. Mode as gs_open's. */
int  gs_open_id(const u8 id[16], int mode);
/* Where an open file is now, and its info, following any move or rename
 * since it was opened. `path` (GS_PATH_MAX bytes) may be NULL. */
int  gs_info_open(int fd, struct gs_file_info *info, char *path);
/* This program's own package (APP folder), wherever it is now: its full
 * path, found by its id (see lib/self.c), so it survives moves and
 * renames. A plain program gets its own path. GS_ERR_NOT_FOUND for the
 * system's own tasks. */
int  gs_my_package(char *path, usize size);
/* Everything one person owns, anywhere: read it with gs_read_folder, and
 * gs_info_open gives the item just read and its path. An admin (admin
 * on), or the person themselves. */
int  gs_open_owned(const gs_id *person);
int  gs_read_folder(int fd, struct gs_file_info *info);   /* 1 = item, 0 = end */
int gs_real_path(const char *path, char *out, usize size);
int gs_jumplink(const char *target, const char *link);
int gs_readlink(const char *link, char *target, usize size);
int gs_entry_info(const char *path, struct gs_file_info *info);
int  gs_create(const char *path, const char *type);
int  gs_create_folder(const char *path);                      /* a plain folder, DIR */
/* A folder of a given type: DIR, or APP for a package (gs_make_package in
 * package.h sets one up). A file's type can't be used for a folder. */
int  gs_create_folder_type(const char *path, const char *type);
int  gs_delete(const char *path);
int  gs_rename(const char *from, const char *to);         /* rename or move */
int  gs_rename_in_folder(const char *path, const char *name); /* rename only */
/* gs_rename_in_folder("/Main Drive", "Paul's Drive") renames drive 0 itself:
 * admins and the system only. Booting never depends on its name, and the
 * kernel moves every program's current folder, home and open files with
 * it; a full path a program kept itself still has the old name. */
int  gs_lock(const char *path, bool locked);
int  gs_set_hidden(const char *path, bool hidden);   /* needs U; not the lock */
int  gs_volume(struct gs_volume_info *info);

/* ---- The screen (system programs only: see GS_CALL_SCREEN in gs_api.h) ----
 * Not the text screen (gs_screen_size and friends): the graphics card's.
 * gs_screen_open fills in where to draw; draw dots into info->pixels,
 * then gs_screen_show the area that changed. */
int  gs_screen_open(struct gs_screen_info *info);
int  gs_screen_show(u32 x, u32 y, u32 width, u32 height);
int  gs_screen_close(void);
int  gs_screen_tucked(int task, bool tucked);
/* The graphics screen's size and dots per point, for any program (no
 * pixels: those are the window server's). GS_ERR_NOT_FOUND with no screen. */
int  gs_display_size(struct gs_screen_info *info);
/* The pointer, drawn by the display on top of the screen (whoever holds
 * the keyboard and pointer, or the screen's owner if nobody does). gs_screen_pointer sets its picture, GS_POINTER_SIZE dots
 * square, and shows it; NULL hides it. gs_screen_pointer_at moves its
 * hot spot, in dots. */
int  gs_screen_pointer(const u32 *pixels, u32 hot_x, u32 hot_y);
int  gs_screen_pointer_at(u32 x, u32 y);

/* ---- Keyboard and pointer (system programs only: see GS_CALL_INPUT in gs_api.h) ----
 * The window server's: gs_input_collect waits up to wait_ms (GS_FOREVER
 * to wait as long as it takes) and gives how many events it filled in,
 * 0 if none came. Letters come from keyboard.h. */
int  gs_input_open(struct gs_input_info *info);
int  gs_input_collect(struct gs_input_event *events, int max, u64 wait_ms);
int  gs_input_close(void);
int  gs_input_bell(int bell);          /* ring this bell (0-31) when events come; -1 for none */

/* The network card's raw frames: netserver's only (system programs).
 * Everyone else uses connections, through netserver. gs_net_info is
 * anyone's: the card's address and its counts. */
int  gs_net_open(struct gs_net_info *info);
int  gs_net_close(void);
int  gs_net_send(const void *frame, u32 bytes);
int  gs_net_receive(void *buffer, u32 room);   /* the next frame's size, 0 if none; never waits */
int  gs_net_bell(int bell);            /* ring this bell (0-31) when frames come; -1 for none */
int  gs_net_info(struct gs_net_info *info);
int  gs_safe_mode(void);               /* 1 in safe mode (desktop-spec, "Safe mode"); the first asking decides; system only */
int  gs_screen_bell(int bell);         /* ring this bell once, when the screen is next given back */

/* ---- Bells: wait for any of several things (see GS_CALL_BELL in gs_api.h) ----
 * Give each thing a bell (gs_box_bell, gs_input_bell, gs_screen_bell),
 * then gs_bell_wait(GS_BELL(0) | GS_BELL(1), ms): it gives the bells that
 * rang (0 if none in time), and the program collects from those, without
 * waiting. GS_FOREVER waits as long as it takes. */
u32  gs_bell_wait(u32 bells, u64 wait_ms);
int  gs_bell_ring(int task_id, u32 bells);
/* Ring my bell (0-31) once, when task `task_id` ends; -1 stops watching.
 * GS_ERR_NO_TASK if it has ended already. */
int  gs_bell_on_end(int task_id, int bell);

/* ---- Letterboxes: messages between programs (see GS_CALL_LETTERBOX in gs_api.h) ----
 * gs_box_open gives a box number (or an error); gs_box_collect waits up to
 * `wait_ms` (GS_FOREVER to wait as long as it takes) and gives the
 * message's length, or GS_ERR_NO_MESSAGE. */
int  gs_box_open(const char *name, int who_may_post);
int  gs_box_close(int box);
int  gs_box_post(const char *to, const void *data, u32 length);
int  gs_box_collect(int box, struct gs_message *message, u64 wait_ms);
int  gs_box_bell(int box, int bell);   /* ring this bell (0-31) on each post; -1 for none */
int  gs_box_owner(const char *name);   /* the task id of the program that opened it */

/* The letterbox name for an app, for the person running this program:
 * PERSON/APP, each id as 32 lowercase hex digits (question 63). `app` is
 * the app's id (an APP folder's, or a plain program's own), or NULL for
 * this program's own app. A person has one letterbox an app, so whoever
 * opens it is that app's one copy (desktop-spec, step 5, bit 5). */
int  gs_app_box_name(char name[GS_BOX_NAME], const u8 *app);
/* The same for another person's copy of an app (login, handing GS/Term
 * its shells). */
void gs_app_box_name_for(char name[GS_BOX_NAME], const gs_id *person, const u8 *app);

/* Handing files to an app's running copy (step 5, bit 5). Each argument
 * after argv[0] that isn't an option ('-' first) is a file: one that
 * exists goes by its id, so it's still found if it moves before it's
 * opened (question 67); one that doesn't exist yet goes as its full path
 * (question 72). With no files the letter just says "come forward"
 * (question 68). Words that start with '-' (options) go first, in one
 * letter of their own, as they were given (desktop-spec, question 116:
 * "open GS/Term for shell 3" is `--shell=3`). Letters go to `box`, an
 * app's letterbox; the Toolbox takes them in (TB_EVENT_OPEN, and
 * TB_EVENT_OPTION for the words). GS_ERR_TOO_BIG for a path, or words,
 * that don't fit a letter. */
#define GS_HANDOVER_MAGIC  0x4e45504fu       /* "OPEN" */
#define GS_HANDOVER_FRONT  0                 /* no files: come forward */
#define GS_HANDOVER_IDS    1                 /* `count` files by id */
#define GS_HANDOVER_PATH   2                 /* one file that doesn't exist yet */
#define GS_HANDOVER_WORDS  3                 /* `count` options, in `path`, each ending in '\0' */
#define GS_HANDOVER_MAX_IDS 15
struct gs_handover {
    u32 magic;
    u32 kind;                                /* GS_HANDOVER_... */
    u32 count;
    union {
        u8   ids[GS_HANDOVER_MAX_IDS][16];
        char path[GS_HANDOVER_MAX_IDS * 16];
    };
};
int  gs_hand_over(const char *box, int argc, char **argv);
/* The program at `path` already running for this person: hands it argv
 * (gs_hand_over) and gives its task id; GS_ERR_NOT_FOUND if it isn't
 * running. gs_spawn_on_desktop starts it if it isn't. */
int  gs_hand_to_running(const char *path, int argc, char **argv);

/* ---- The Scrap: copy and paste between programs (desktop-spec, step 6) ----
 * Each person has one Scrap, kept in memory by System/Scrap, which login
 * starts for the session; logging out empties it. It holds one or more
 * kinds of the same thing, each labelled with a file type ("TXT"), up to
 * GS_SCRAP_KINDS of them and GS_SHARE_MAX bytes in all.
 *   gs_scrap_put replaces the whole Scrap (count 0 empties it). The Scrap
 *     keeps its own copy, so the data can go as soon as it returns.
 *     GS_ERR_TOO_BIG if it doesn't fit.
 *   gs_scrap_get gives a read-only look at one kind; GS_ERR_NOT_FOUND if
 *     the Scrap has none of it. Let go with gs_scrap_done.
 *   gs_scrap_list says which kinds are there and how big (data is NULL),
 *     and gives how many.
 * GS_ERR_NO_TASK means the Scrap isn't running; one that doesn't answer
 * within a second gives GS_ERR_NO_MESSAGE. */
#define GS_SCRAP_KINDS  8
struct gs_scrap_kind {
    char type[8];                            /* a file type, "TXT" */
    const void *data;
    u64  length;                             /* bytes */
};
struct gs_scrap {                            /* from gs_scrap_get */
    char type[8];
    const void *data;                        /* read only */
    u64  length;
    int  share;                              /* for gs_scrap_done */
};
int  gs_scrap_put(const struct gs_scrap_kind *kinds, int count);
int  gs_scrap_get(const char *type, struct gs_scrap *scrap);
void gs_scrap_done(struct gs_scrap *scrap);
int  gs_scrap_list(struct gs_scrap_kind *kinds, int max);

/* How libgs and System/Scrap talk (not for programs). The Scrap is a
 * share starting with a gs_scrap_table, the kinds after it. A request
 * names the letterbox to answer to; the answer always lists the kinds,
 * and for GET gives the Scrap's share, read only. */
#define GS_SCRAP_MAGIC  0x50524353u          /* "SCRP" */
#define GS_SCRAP_PUT    1                    /* share: the new Scrap, given read only (0: empty it) */
#define GS_SCRAP_LIST   2
#define GS_SCRAP_GET    3
struct gs_scrap_table {
    u32  magic;
    u32  count;
    struct {
        char type[8];
        u64  offset;                         /* from the start of the share */
        u64  length;
    } kinds[GS_SCRAP_KINDS];
};
struct gs_scrap_letter {
    u32  magic;
    u32  op;                                 /* GS_SCRAP_... */
    u32  serial;                             /* the answer carries it back */
    i32  share;
    char type[8];                            /* GET: the kind wanted */
    char reply[GS_BOX_NAME];
};
struct gs_scrap_answer {
    u32  magic;
    u32  op;
    u32  serial;
    i32  status;                             /* GS_OK or an error */
    i32  share;                              /* GET: the Scrap, read only */
    u32  count;
    struct {
        char type[8];
        u64  length;
    } kinds[GS_SCRAP_KINDS];
};

/* ---- GS/Bridge: the link to the host computer (docs/bridge-spec.md) ----
 * System/Startup/bridge owns the host channel and is the one way to the
 * host (Paul's choices, 12 Dec 2026). Ask it with gs_bridge_ask.
 *
 *   CLIP_PUT    a program copied: the text at offset/length in the share
 *               goes to the host's clipboard. No answer needed.
 *   CLIP_GET    the host's text in the answer's share if the host copied
 *               since; GS_ERR_NOT_FOUND if not; GS_OK with no share if it
 *               copied something that isn't text.
 *   HOST_TYPE   "mac", "linux"... in the answer's share.
 *   FILES_LIST  the share holds a folder (from the host's home; "" is the
 *               home): its listing in the answer's share.
 *   FILES_GET   the share holds a file's path: the file in the answer's.
 *   FILES_PUT   the share holds a path, its 0, then at offset/length the
 *               file. Won't write over a file.
 *   ALLOW       let `task` use the host's files until it ends (admins
 *               only: addo, for Scout).
 * Files need an admin, or a task an admin let in. Shares in answers are
 * given read only. `why` is the host's own words when it said no. */
#define GS_BRIDGE_BOX        "bridge"
#define GS_BRIDGE_MAGIC      0x47445242u     /* "BRDG" */
#define GS_BRIDGE_CLIP_PUT   1
#define GS_BRIDGE_CLIP_GET   2
#define GS_BRIDGE_HOST_TYPE  3
#define GS_BRIDGE_FILES_LIST 4
#define GS_BRIDGE_FILES_GET  5
#define GS_BRIDGE_FILES_PUT  6
#define GS_BRIDGE_ALLOW      7
#define GS_BRIDGE_WHY        128
struct gs_bridge_letter {
    u32  magic;
    u32  op;                                 /* GS_BRIDGE_... */
    u32  serial;                             /* the answer carries it back */
    i32  share;                              /* given to GS/Bridge read only */
    u64  offset;                             /* the data in the share */
    u64  length;
    i32  task;                               /* ALLOW */
    char reply[GS_BOX_NAME];                 /* "" for no answer */
};
struct gs_bridge_answer {
    u32  magic;
    u32  op;
    u32  serial;
    i32  status;
    i32  share;
    u32  reserved;
    u64  length;                             /* the bytes in the answer's share */
    char why[GS_BRIDGE_WHY];
};
struct gs_bridge_request {
    u32  op;
    i32  share;                              /* 0 for none */
    u64  offset, length;
    i32  task;
};
/* Asks GS/Bridge. `answer` NULL: just tells it. `wait_ms` GS_FOREVER waits
 * as long as GS/Bridge is running (big files take a while). Open the
 * answer's share with gs_share_open and drop it when done.
 * GS_ERR_NO_TASK: GS/Bridge isn't running (no host). */
int  gs_bridge_ask(const struct gs_bridge_request *request, u64 wait_ms,
                   struct gs_bridge_answer *answer);

/* ---- Shares: memory programs can both see (see GS_CALL_SHARE in gs_api.h) ----
 * gs_share_make gives a share number and fills in where it is in your
 * memory. gs_share_give(number, task, flags) lets another program open it
 * (GS_SHARE_READ_ONLY: it can only read); tell it the number by letterbox.
 * gs_share_open maps a share given to you; gs_share_drop lets go of it.
 * Its memory goes back when everyone has dropped it or ended. */
int  gs_share_make(u64 bytes, struct gs_share_info *info);
int  gs_share_give(int share, int task, int flags);
int  gs_share_open(int share, struct gs_share_info *info);
int  gs_share_drop(int share);

/* ---- The GPU (see GS_CALL_GPU in gs_api.h; docs/gpu-spec.md) ----
 * Foundry uses these; most programs will use Foundry instead.
 * gs_gpu_picture makes a picture from a share and returns its number;
 * gs_gpu_submit hands over a command list in the card's own language. */
int  gs_gpu_info(struct gs_gpu_info *info);
int  gs_gpu_open(void);
int  gs_gpu_picture(const struct gs_gpu_picture *picture);
int  gs_gpu_drop(int picture);
int  gs_gpu_upload(int picture, const struct gs_rect *area);
int  gs_gpu_download(int picture, const struct gs_rect *area);
int  gs_gpu_submit(const void *list, u32 bytes, int flags);
int  gs_gpu_show(int picture, const struct gs_rect *area);   /* the screen's owner only */

/* ---- The system log (see GS_CALL_LOG in gs_api.h; docs/system-log-spec.md) ----
 * gs_log adds a line to the log; gs_log_warning a warning line. Lines from
 * a program that isn't a system program are marked as an app's.
 * gs_log_printf prints exactly as printf does and logs the same line too,
 * with its colour codes, spaces and any "[name] " tag at the start taken
 * out: so a service's warnings stay on screen byte for byte and are kept.
 * Reading (gs_log_read, gs_log_crash) needs a system program or an admin
 * with admin on; libgs's systemlog.h turns records into text. */
int  gs_log(const char *fmt, ...);
int  gs_log_warning(const char *fmt, ...);
int  gs_log_printf(int kind, const char *fmt, ...);        /* kind: GS_LOG_INFO, GS_LOG_WARNING */
int  gs_log_line(int kind, const char *text, usize len);
i64  gs_log_read(void *buffer, usize size, u64 from);
i64  gs_log_crash(void *buffer, usize size);
int  gs_log_take(void);                                    /* system programs only */
int  gs_log_crash_test(void);                              /* system programs only: stops GS/OS */
/* Programs that stop (gs_api.h): the next kept report numbered `from` or
 * after (struct gs_stop_report, then its text) -> bytes, 0 if none; and a
 * bell rung when one is added (-1 to stop). System programs only. */
i64  gs_log_stops(void *buffer, usize size, u64 from);
int  gs_log_stops_bell(int bell);

/* ---- Sound (see GS_CALL_SOUND in gs_api.h; system programs only) ----
 * gs_sound_play starts 16-bit samples playing and returns at once;
 * gs_sound_add is the same, for streaming: the samples follow your
 * sound playing now with no gap (GS_SOUND_MORE). GS_ERR_BUSY means
 * enough is waiting: try again a little later.
 * gs_sound_left says how many ms are still to play (0 when quiet).
 * gs_play_sound reads a WAV file (16-bit PCM, mono or stereo) and plays
 * it, filling in *ms with how long it lasts (ms may be NULL). It checks
 * the file before trusting anything in it; a file it can't play gives
 * GS_ERR_BAD_FILE or GS_ERR_BAD_FORMAT. */
int  gs_sound_play(const void *samples, u32 bytes, u32 rate, u32 channels);
int  gs_sound_add(const void *samples, u32 bytes, u32 rate, u32 channels);
i64  gs_sound_left(void);
int  gs_sound_stop(void);
int  gs_play_sound(const char *path, u64 *ms);
/* The same reader for a WAV already in memory: where its samples are. */
int  gs_wav_parse(const u8 *file, u64 size, const u8 **samples, u32 *bytes, u32 *rate, u32 *channels);

/* ---- Housekeeping ---- */
int  gs_defrag_file(const char *path);
i64  gs_compact(const char *path);                         /* bytes given back */

/* ---- Where you are ---- */
int  gs_set_prefix(const char *path);
int  gs_get_prefix(char *buf, u64 len);
int  gs_get_home(char *buf, u64 len);

/* ---- Text ---- */
int  printf(const char *fmt, ...);
int  eprintf(const char *fmt, ...);    /* to the error output */
int  snprintf(char *buf, usize size, const char *fmt, ...);   /* into memory, always ended */
int  vsnprintf(char *buf, usize size, const char *fmt, va_list ap);
void print(const char *s);
const char *gs_error_text(int err);

/* ---- Strings and memory ---- */
usize strlen(const char *s);
int   strcmp(const char *a, const char *b);
int   strncmp(const char *a, const char *b, usize n);
char *strchr(const char *s, int c);
void  strlcpy(char *dst, const char *src, usize size);
void  strlcat(char *dst, const char *src, usize size);
void *memcpy(void *dst, const void *src, usize n);
void *memset(void *dst, int c, usize n);
void *memmove(void *dst, const void *src, usize n);   /* may overlap */
int   memcmp(const void *a, const void *b, usize n);

/* ---- Paths ---- */
void path_join(char *out, usize size, const char *folder, const char *name);
const char *path_name(const char *path);           /* last part */

#endif
