/* Drag Test: tries the Toolbox's picking several and drag and drop
 * (desktop-spec, "Drag and drop", bit 2). Temporary, like Window Test.
 *
 * Two windows of pretend files: Left, an icon grid on "drive A", and
 * Right, a list on "drive B". Pick several with Shift-click and the
 * system key and a click, then drag them. Dropped on the other window
 * they copy (another drive), or move with the system key held; dropped
 * on a folder they go into it (it lights up); dropped back where they
 * came from, nothing happens (a "no" sign). Each window's info bar says
 * what happened. Nothing on the disk changes. */

#include "toolbox.h"
#include "ink.h"
#include "icons.h"

#define ITEMS 40

struct side {
    const char *name, *drive;
    tb_window *w;
    tb_control *list;
    char items[ITEMS][32];
    int count;
};
static struct side sides[2] = {
    { .name = "Left", .drive = "A" },
    { .name = "Right", .drive = "B" },
};
static const ink_picture *doc_icon, *folder_icon;

static bool is_folder(const char *name)
{
    usize n = strlen(name);
    return n >= 6 && strcmp(name + n - 6, "folder") == 0;
}

static void show(struct side *s)
{
    tb_list_set_count(s->list, s->count);
    for (int i = 0; i < s->count; i++) {
        tb_list_set_row(s->list, i, s->items[i]);
        tb_list_set_icon(s->list, i, is_folder(s->items[i]) ? folder_icon : doc_icon);
    }
}

static struct side *side_of(tb_window *w)
{
    return w == sides[0].w ? &sides[0] : w == sides[1].w ? &sides[1] : NULL;
}

/* "/A/Left/name": the drive, then the window. */
static void path_of(struct side *s, int i, char *out, usize max)
{
    snprintf(out, max, "/%s/%s/%s", s->drive, s->name, s->items[i]);
}

static void start_drag(struct side *s)
{
    const char *paths[ITEMS];
    char buf[ITEMS][64];
    int n = 0;
    for (int i = 0; i < s->count; i++)
        if (tb_list_picked(s->list, i)) {
            path_of(s, i, buf[n], sizeof(buf[n]));
            paths[n] = buf[n];
            n++;
        }
    if (n && !tb_start_drag(s->list, n, paths, NULL))
        tb_set_info(s->w, "the drag didn't start");
}

/* The drive and window of a path, "/A/Left/...". */
static bool from(const char *path, const char *drive, const char *window)
{
    char want[40];
    snprintf(want, sizeof(want), "/%s/%s/", drive, window);
    return strncmp(path, want, strlen(want)) == 0;
}

/* Move or copy (question 62): the same drive moves, another copies, the
 * system key flips it. Dropped where they already are: no. */
static int answer(struct side *s, const tb_event *e, int *row)
{
    *row = -1;
    const char *first = tb_drag_file(0, NULL);
    bool on_folder = e->control && e->item >= 0 && is_folder(s->items[e->item]);
    if (on_folder) {
        char mine[64];
        path_of(s, e->item, mine, sizeof(mine));
        for (int i = 0; i < tb_drag_count(); i++)
            if (strcmp(tb_drag_file(i, NULL), mine) == 0)
                return TB_DRAG_NO;              /* a folder into itself */
        *row = e->item;
    } else if (first && from(first, s->drive, s->name)) {
        return TB_DRAG_NO;                      /* where they already are */
    }
    bool same = !first || strncmp(first + 1, s->drive, 1) == 0;
    bool move = same != e->flip;
    return move ? TB_DRAG_MOVE : TB_DRAG_COPY;
}

static const char *last_part(const char *path)
{
    const char *last = path;
    for (const char *p = path; *p; p++)
        if (*p == '/')
            last = p + 1;
    return last;
}

static void dropped(struct side *s, const tb_event *e)
{
    char info[160];
    int n = tb_drag_count();
    const char *how = e->how == TB_DRAG_COPY ? "copied" : "moved";
    if (e->control && e->item >= 0 && is_folder(s->items[e->item])) {
        snprintf(info, sizeof(info), "%d %s into %s", n, how, s->items[e->item]);
    } else {
        for (int i = 0; i < n && s->count < ITEMS; i++)
            strlcpy(s->items[s->count++], last_part(tb_drag_file(i, NULL)), sizeof(s->items[0]));
        show(s);
        snprintf(info, sizeof(info), "%d %s here", n, how);
    }
    tb_set_info(s->w, info);
}

/* Our own drag ended: moved ones go from here (into a folder of this
 * window too: the folder holds them now). */
static void done(struct side *s, const tb_event *e)
{
    const char *what = e->how == TB_DRAG_MOVE ? "moved away" : e->how == TB_DRAG_COPY ? "copied"
                                                                                       : "nobody took it";
    if (e->how == TB_DRAG_MOVE) {
        int kept = 0;
        for (int i = 0; i < s->count; i++)
            if (!tb_list_picked(s->list, i))
                memmove(s->items[kept++], s->items[i], sizeof(s->items[0]));
        s->count = kept;
        show(s);
    }
    char info[80];
    snprintf(info, sizeof(info), "my last drag: %s", what);
    tb_set_info(s->w, info);
}

int main(void)
{
    if (!tb_start())
        return 1;
    if (!tb_has(TB_FEATURE_PICTURES)) {
        tb_end();
        printf("Drag Test runs on the desktop.\n");
        return 1;
    }
    char path[300], why[120];
    gs_standard_icon("Document Text", path, sizeof(path));
    doc_icon = ink_open_picture(path, why, sizeof(why));
    gs_standard_icon("Folder", path, sizeof(path));
    folder_icon = ink_open_picture(path, why, sizeof(why));

    for (int k = 0; k < 2; k++) {
        struct side *s = &sides[k];
        char title[40];
        snprintf(title, sizeof(title), "%s (drive %s)", s->name, s->drive);
        s->w = tb_new_window(title, 14, 52, TB_WINDOW_CLOSE);
        s->list = tb_new_list(s->w, 0, 0, 0, 0, NULL, NULL);
        tb_list_icons(s->list, true);
        tb_list_icon_grid(s->list, k == 0);
        tb_list_pick_several(s->list, true);
        tb_list_drags(s->list, true);
        tb_list_double_click(s->list, true);
        for (int i = 0; i < 6; i++)
            snprintf(s->items[s->count++], sizeof(s->items[0]), "%s note %d", s->name, i + 1);
        snprintf(s->items[s->count++], sizeof(s->items[0]), "%s folder", s->name);
        show(s);
        tb_set_info(s->w, "Shift-click or system-key-click to pick several; drag them");
    }

    tb_event e;
    while (tb_next_event(&e, TB_FOREVER)) {
        struct side *s = side_of(e.window);
        int row;
        switch (e.kind) {
        case TB_EVENT_CLOSE:
        case TB_EVENT_QUIT:
            tb_quit();
            break;
        case TB_EVENT_DRAG_START:
            if (s)
                start_drag(s);
            break;
        case TB_EVENT_DRAG_OVER:
            if (s) {
                int how = answer(s, &e, &row);
                tb_drag_answer(how, row);
            }
            break;
        case TB_EVENT_DROP:
            if (s)
                dropped(s, &e);
            break;
        case TB_EVENT_DRAG_DONE:
            if (s)
                done(s, &e);
            break;
        case TB_EVENT_SELECT:
            if (s) {
                char info[80];
                snprintf(info, sizeof(info), "%d picked", tb_list_picked_count(s->list));
                tb_set_info(s->w, info);
            }
            break;
        case TB_EVENT_KEY:
            if (e.key == 'q')
                tb_quit();
            break;
        }
    }
    tb_end();
    return 0;
}
