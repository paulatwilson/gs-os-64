/* Disk housekeeping, shared by the Tidy start-up item and the defrag
 * command. Walks a folder tree, making fragmented files whole and giving
 * back wasted folder space, using only the public system calls. */
#ifndef HOUSEKEEP_H
#define HOUSEKEEP_H

#include "gs.h"

struct hk_options {
    u64  min_pieces;      /* make files whole if in more pieces than this */
    u64  max_size;        /* ...and no bigger than this (0 = any size) */
    u64  pause_ms;        /* rest between items, to stay out of the way */
    bool verbose;         /* print each thing done */
};

struct hk_report {
    u64 files_checked;
    u64 files_fixed;
    u64 files_left;       /* no single gap big enough yet */
    u64 folders_compacted;
    u64 bytes_given_back;
};

void housekeep(const char *path, const struct hk_options *opt, struct hk_report *report);

#endif
