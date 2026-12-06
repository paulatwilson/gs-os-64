/* A package's run list ("run people" or "run groups" in package.info):
 * ids only, separated by commas, all on one line. Read by the kernel,
 * written by mkvol, access and System Settings. */
#ifndef GS_RUN_IDS_H
#define GS_RUN_IDS_H

#include "gs_id.h"

#define GS_RUN_IDS_MAX 32          /* as many as there can be accounts */
/* The longest value: every id, each after a comma and a space but the first. */
#define GS_RUN_VALUE_SIZE (GS_RUN_IDS_MAX * (GS_ID_TEXT_SIZE + 1))

struct gs_run_ids {
    unsigned count;
    gs_id id[GS_RUN_IDS_MAX];
};

/* False if anything in it isn't an id, or there are too many: then the
 * list can't be trusted at all. */
static inline bool gs_run_ids_parse(const char *s, struct gs_run_ids *out)
{
    out->count = 0;
    for (;;) {
        while (*s == ' ' || *s == ',' || *s == '\t' || *s == '\r')
            s++;
        if (!*s)
            return true;
        const char *begin = s;
        while (*s && *s != ' ' && *s != ',' && *s != '\t' && *s != '\r')
            s++;
        if (out->count == GS_RUN_IDS_MAX ||
            !gs_id_parse(begin, (usize)(s - begin), &out->id[out->count]) ||
            !gs_id_set(&out->id[out->count]))
            return false;
        out->count++;
    }
}

static inline bool gs_run_ids_has(const struct gs_run_ids *list, const gs_id *id)
{
    for (unsigned i = 0; i < list->count; i++)
        if (gs_id_same(&list->id[i], id))
            return true;
    return false;
}

#endif
