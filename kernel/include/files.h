/* GS/OS 64 files: the kernel's side of the filesystem. */
#ifndef FILES_H
#define FILES_H

#include "gsfs.h"

/* Finds the disk and mounts it. */
void files_start(void);
void files_enable_disk_irqs(void);   /* after boot disk reads, before IRQs are unmasked */
bool files_mounted(void);
const char *files_volume_name(void);
/* This disk's id for the system or a built-in group (all zeros if there's
 * no disk). */
const gs_id *files_builtin(enum gs_builtin which);

/* Every use of the filesystem by a task happens inside these. */
struct gsfs *files_lock(void);
void files_unlock(void);

/* Opens a file by path. Call with the files lock held. */
int file_open(const char *path, struct gsfs_node *out);

/* Claims (claim.c): "I'm using this file, wait your turn". */
struct process;
i64  claim_call(struct process *p, const char *path, u64 what);
void claim_release_all(int task);
/* GS_ERR_BUSY if another program has claimed the file (U and D refused). */
int  claim_busy(const struct gsfs_entry *e);


#endif
