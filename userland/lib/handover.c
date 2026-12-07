/* One copy of an app per person (step 5, bit 5): handing files to the
 * copy that's already running, rather than starting another.
 *
 * An app's Toolbox opens the letterbox PERSON/APP (gs_app_box_name), so
 * whoever has that name open is the app's one copy for this person. The
 * launcher (gs_spawn_on_desktop) posts it the files; a copy started in a
 * race finds the name taken in tb_start and does the same, then quits. */

#include "gs.h"

static int post(const char *box, struct gs_handover *h)
{
    h->magic = GS_HANDOVER_MAGIC;
    int err = gs_box_post(box, h, sizeof(*h));
    h->count = 0;
    return err;
}

int gs_hand_over(const char *box, int argc, char **argv)
{
    struct gs_handover h;
    memset(&h, 0, sizeof(h));
    h.kind = GS_HANDOVER_IDS;
    int files = 0, err;
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (arg[0] == '-' || arg[0] == '\0')
            continue;                      /* an option, not a file */
        files++;
        struct gs_file_info info;
        if (gs_info(arg, &info) == GS_OK) {
            memcpy(h.ids[h.count++], info.id, 16);
            if (h.count == GS_HANDOVER_MAX_IDS && (err = post(box, &h)) != GS_OK)
                return err;
            continue;
        }
        /* Not there yet: its full path, after any ids before it. */
        if (h.count && (err = post(box, &h)) != GS_OK)
            return err;
        struct gs_handover p;
        memset(&p, 0, sizeof(p));
        p.kind = GS_HANDOVER_PATH;
        char full[GS_PATH_MAX];
        if (arg[0] == '/' || strcmp(arg, "Home") == 0 || strncmp(arg, "Home/", 5) == 0) {
            strlcpy(full, arg, sizeof(full));
        } else {
            char folder[GS_PATH_MAX];
            gs_get_prefix(folder, sizeof(folder));
            path_join(full, sizeof(full), folder, arg);
        }
        if (strlen(full) >= sizeof(p.path))
            return GS_ERR_TOO_BIG;
        strlcpy(p.path, full, sizeof(p.path));
        if ((err = post(box, &p)) != GS_OK)
            return err;
    }
    if (h.count)
        return post(box, &h);
    if (!files) {
        h.kind = GS_HANDOVER_FRONT;
        return post(box, &h);
    }
    return GS_OK;
}
