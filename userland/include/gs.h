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
int  gs_spawn(const char *path, int argc, char **argv);   /* start, don't wait */
int  gs_wait(int task_id);                                 /* its exit code */
int  gs_run(const char *path, int argc, char **argv);     /* start and wait */
void gs_sleep(u64 ms);
u64  gs_time(void);                    /* seconds since 1970 */
u64  gs_uptime(void);                  /* milliseconds since start-up */
int  gs_tasks(struct gs_task_info *list, int max);
int  gs_power(int what);               /* GS_POWER_SHUTDOWN / GS_POWER_RESTART */
int  gs_system(struct gs_system_info *info);
int  gs_stop(int task_id);             /* ask a task to stop */
int  gs_random(void *buf, u64 len);

/* ---- Users ---- */
int  gs_get_user(struct gs_user_info *info);
int  gs_spawn_as(const char *path, int argc, char **argv, const struct gs_identity *who);
int  gs_set_owner(const char *path, u32 uid, u32 group);
int  gs_set_access(const char *path, u32 permissions);

/* ---- Keyboard and screen ---- */
int  gs_console(int what);             /* GS_CONSOLE_GRAB / GS_CONSOLE_RELEASE */
int  gs_wait_hotkey(void);             /* waits for Ctrl-T */
int  gs_read_key(u64 timeout_ms);      /* a key, or 0 if none came in time */
/* Reads a line, with backspace. If `hidden`, nothing is shown (passwords).
 * Returns the length, or -1 if Ctrl-C was pressed. */
int  gs_read_line(char *buf, int max, bool hidden);

/* The six user colours, 0 to 5 */
extern const char *const gs_colours[6];
extern const char *const gs_colour_names[6];

/* ---- Files ---- */
int  gs_open(const char *path, int mode, const char *type);
int  gs_close(int fd);
i64  gs_read(int fd, void *buf, u64 len);
i64  gs_write(int fd, const void *buf, u64 len);
int  gs_info(const char *path, struct gs_file_info *info);
int  gs_read_folder(int fd, struct gs_file_info *info);   /* 1 = item, 0 = end */
int  gs_create(const char *path, const char *type);
int  gs_create_folder(const char *path);
int  gs_delete(const char *path);
int  gs_rename(const char *from, const char *to);         /* rename or move */
int  gs_lock(const char *path, bool locked);
int  gs_volume(struct gs_volume_info *info);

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
int   memcmp(const void *a, const void *b, usize n);

/* ---- Paths ---- */
void path_join(char *out, usize size, const char *folder, const char *name);
const char *path_name(const char *path);           /* last part */

#endif
