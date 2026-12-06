/* Disk housekeeping: see housekeep.h. */

#include "housekeep.h"

#define MAX_DEPTH 12

/* At least half of a folder wasted? (Folders grow by doubling.) */
static bool folder_wasteful(const struct gs_file_info *f)
{
    u64 needed = (f->items + 7) / 8;
    if (needed == 0)
        needed = 1;
    return f->blocks > 1 && needed * 2 <= f->blocks;
}

static void walk(const char *path, const struct hk_options *opt, struct hk_report *r, int depth)
{
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return;

    struct gs_file_info item;
    while (gs_read_folder(fd, &item) == 1) {
        char child[512];
        path_join(child, sizeof(child), path, item.name);

        if (item.flags & GS_FLAG_FOLDER) {
            if (depth < MAX_DEPTH)
                walk(child, opt, r, depth + 1);
            continue;
        }

        r->files_checked++;
        if (item.pieces > opt->min_pieces && (!opt->max_size || item.size <= opt->max_size)) {
            int err = gs_defrag_file(child);
            if (err == GS_OK) {
                r->files_fixed++;
                if (opt->verbose)
                    printf("  %s: %lu pieces made whole\n", child, item.pieces);
            } else {
                r->files_left++;
                if (opt->verbose)
                    printf("  %s: left as it is (%s)\n", child, gs_error_about(child, err));
            }
        }
        if (opt->pause_ms)
            gs_sleep(opt->pause_ms);
    }
    gs_close(fd);

    /* Now that we've finished reading it, tidy the folder itself. */
    struct gs_file_info self;
    if (gs_info(path, &self) == GS_OK && folder_wasteful(&self)) {
        i64 back = gs_compact(path);
        if (back > 0) {
            r->folders_compacted++;
            r->bytes_given_back += (u64)back;
            if (opt->verbose)
                printf("  %s: %lu KB given back\n", path, (u64)back / 1024);
        }
    }
}

void housekeep(const char *path, const struct hk_options *opt, struct hk_report *report)
{
    memset(report, 0, sizeof(*report));
    walk(path, opt, report, 0);
}
