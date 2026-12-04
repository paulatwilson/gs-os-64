/* GS/OS 64 console: the shared keyboard and screen. */
#ifndef CONSOLE_H
#define CONSOLE_H

#include "types.h"

void console_poll(void);                    /* from the heartbeat */
i64  console_read(u8 *buf, u64 len);        /* waits for at least one key */
int  console_read_key(u64 timeout_ms);      /* a key, or 0 after the timeout */
i64  console_write(const u8 *buf, u64 len);
int  console_grab(void);
void console_release(void);
void console_release_for(int task_id);
void console_wait_hotkey(void);

#endif
