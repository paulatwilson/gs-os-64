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

/* A program stopped (exceptions.c, program_stopped): build its report's
 * text in log_stop_text's place, then log_stop_add keeps it with its head
 * (number and time filled in here), logs the crash line and rings the
 * watchers. Interrupts off between the two. */
char *log_stop_text(usize *room);
void log_stop_add(const struct gs_stop_report *head, usize length);

/* A line from a program made fit for the log: up to the first 0,
 * newlines and tabs as spaces, no control codes, no trailing spaces.
 * Returns its new length. */
usize log_clean(char *text, usize len);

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
