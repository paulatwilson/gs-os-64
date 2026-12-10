/* GS/OS 64 console: the shared keyboard and screen. */
#ifndef CONSOLE_H
#define CONSOLE_H

#include "types.h"

void console_poll(void);                    /* from the heartbeat */
i64  console_read(u8 *buf, u64 len);        /* waits for at least one key */
int  console_read_key(u64 timeout_ms);      /* a key 0-255 (0 is Ctrl-Space), or GS_ERR_NO_KEY */
i64  console_write(const u8 *buf, u64 len);
int  console_grab(void);
void console_release(void);
void console_release_for(int task_id);
int  console_wait_hotkey(void);             /* GS_HOTKEY_SERIAL or _SCREEN */
void console_start(void);                   /* starts the task that redraws */
/* A system message about the current program (recorded; never waits). */
void console_note(const char *fmt, ...);

struct process;
i64  console_call(struct process *p, u64 op, u64 arg, u64 arg2);   /* GS_CALL_CONSOLE */
bool console_terminal(int task);
/* GS_SPAWN_KEEP_OUTPUT: a slot for a program `starter` is starting, or -1
 * if none is free; then console_kept_task names it once it has an id. */
int  console_kept_new(int starter);
void console_kept_task(int slot, int task);           /* holds a console's window (GS/Term) */

#endif
