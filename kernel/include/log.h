/* The system log, in memory (docs/system-log-spec.md). */
#ifndef LOG_H
#define LOG_H

#include "types.h"
#include "block.h"
#include "gs_api.h"

struct process;

/* kprintf hands every character here as well: lines are kept with their
 * colour codes taken out. A line coloured red, yellow or orange counts
 * as a warning. */
void log_kernel_putc(char c);

/* Add one line. `task` 0 is the kernel; `from` its name. */
void log_add(int kind, int flags, int task, const char *from, const char *text, usize len);

/* A program crashed (exceptions.c): its name, why, and the addresses. */
void log_program_crash(int task, const char *name, const char *why, u64 far, u64 elr);

/* GS_CALL_LOG. */
i64 log_call(struct process *p, u64 op, u64 a1, u64 a2, u64 a3);

/* The crash area (gsfs_format.h), once the disk is mounted: where it is.
 * Reads any report waiting there. */
void log_crash_setup(struct block_device *disk, u64 start_block, u64 blocks);

/* For panic_frame: the buffer to build the report's text in (after the
 * header), how much room it has, then save it to the disk. Safe with
 * interrupts off. Returns 0 if it was written. */
char *log_crash_text(usize *room);
int  log_crash_save(usize length);

/* The newest lines, up to `max` bytes of them, as text lines like those
 * in System/Logs/System Log. Returns the bytes written. */
usize log_tail_text(char *out, usize max);

#endif
