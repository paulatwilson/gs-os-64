/* Log Viewer (System/Utilities/Log Viewer, short name log): reads the
 * system log and the crash reports (docs/system-log-spec.md). A Toolbox
 * app, so typing log in a shell opens it in text, and on the desktop it's
 * a window (Paul's choices, 7 Dec 2026: the name, and the app in place
 * of a log command).
 *
 *   - This Boot: this start-up's log, newest at the bottom, following new
 *     lines as they come (View > Pause stops that). The lines logkeeper
 *     has already saved come from System/Logs/System Log, the rest from
 *     the kernel's ring.
 *   - The earlier logs: System Log.1 to .3.
 *   - Crash Logs: the reports saved when the kernel stopped, or a program
 *     did (docs/system-log-spec.md, "Programs that stop"). Return opens
 *     one. If there's one of the kernel's no admin has seen yet, the app
 *     opens on it; given a report's path (a Stop alert's Show Report) it
 *     opens on that one.
 *   - Filter: one program, or the kernel only. Find, and Copy to the Scrap.
 * Each line shows the time since start-up, where it came from and the
 * text. Warnings (!) and crashes (!!) are marked, and coloured.
 *
 * Reading the log needs the system or an admin with admin on: on the
 * desktop it asks for the password and opens again as admin
 * (gs_reopen_as_admin); in a shell, addo log.
 * Everything works from the keyboard (Toolbox rule 4): Shift with the
 * arrows picks several lines. */

#include "toolbox.h"
#include "systemlog.h"
#include "date.h"
#include <string.h>

/* ---- The lines ---- */

struct entry {
    u64  ms;
    u8   kind;
    bool app;
    char from[24];
    char *text;
};

static struct entry *entries;
static int entry_count, entry_room;
static int *shown;                 /* entries passing the filter, in order: the list's rows */
static int shown_count, shown_room;

enum { SOURCE_LIVE, SOURCE_FILE };
static int  source = SOURCE_LIVE;
static int  file_number;           /* SOURCE_FILE: 1 to 3 */
static bool paused;
static u64  next_number = 1;       /* SOURCE_LIVE: the next ring record wanted */
static u64  file_until_ms;         /* SOURCE_LIVE: lines up to here came from the file */
static bool file_had_lines;

enum { FILTER_ALL, FILTER_KERNEL, FILTER_PROGRAM };
static int  filter = FILTER_ALL;
static char filter_name[24];

/* ---- The windows ---- */

static tb_window *win, *crash_win, *report_win;
static tb_control *list, *crash_list;
static tb_text *report;
static tb_menu *menus[4];
static int item_close;
static int item_copy, item_all, item_find, item_again;
static int item_boot, item_old[GS_LOG_KEEP + 1], item_crashes, item_pause;
static int item_every, item_kernel, item_program;
static tb_window *find_dlg, *program_win;
static tb_control *find_field, *program_list;
static char program_names[64][24];
static int program_count;
static char find_what[256];

#define CRASHES_MAX 64
static char crash_names[CRASHES_MAX][96];
static int  crash_count;

static void free_entries(void)
{
    for (int i = 0; i < entry_count; i++)
        free(entries[i].text);
    entry_count = 0;
    shown_count = 0;
}

static bool passes(const struct entry *e)
{
    if (filter == FILTER_KERNEL)
        return strcmp(e->from, "kernel") == 0 && !e->app;
    if (filter == FILTER_PROGRAM)
        return strcmp(e->from, filter_name) == 0;
    return true;
}

static void show_row(int row)
{
    const struct entry *e = &entries[shown[row]];
    char t[24], cells[GS_LOG_TEXT_MAX + 80];
    gs_log_time(e->ms, t, sizeof(t));
    const char *mark = e->kind == GS_LOG_CRASHED ? "!!" : e->kind == GS_LOG_WARNING ? "!" : "";
    snprintf(cells, sizeof(cells), "%s|%s|%s%s|", t, mark, e->from, e->app ? " (app)" : "");
    usize at = strlen(cells);
    /* The list keeps | between its cells: one in the text shows as ¦. */
    for (const char *p = e->text; *p && at + 3 < sizeof(cells); p++) {
        if (*p == '|') {
            memcpy(cells + at, "\xc2\xa6", 2);
            at += 2;
        } else {
            cells[at++] = *p;
        }
    }
    cells[at] = 0;
    tb_list_set_row(list, row, cells);
    int colour = e->kind == GS_LOG_CRASHED ? TB_RED : e->kind == GS_LOG_WARNING ? TB_YELLOW : 0;
    for (int c = 0; c < 4; c++)
        tb_list_set_colour(list, row, c, c == 0 && !colour ? TB_GREY : colour);
}

/* Add a line; shown at once if it passes the filter. */
static void add_entry(u64 ms, int kind, bool app, const char *from, const char *text)
{
    if (entry_count == entry_room) {
        int room = entry_room ? entry_room * 2 : 512;
        struct entry *more = realloc(entries, (usize)room * sizeof(*more));
        if (!more)
            return;
        entries = more;
        entry_room = room;
    }
    char *copy = malloc(strlen(text) + 1);
    if (!copy)
        return;
    memcpy(copy, text, strlen(text) + 1);
    struct entry *e = &entries[entry_count];
    e->ms = ms;
    e->kind = (u8)kind;
    e->app = app;
    strlcpy(e->from, from, sizeof(e->from));
    e->text = copy;
    entry_count++;
    if (!passes(e))
        return;
    if (shown_count == shown_room) {
        int room = shown_room ? shown_room * 2 : 512;
        int *more = realloc(shown, (usize)room * sizeof(*more));
        if (!more)
            return;
        shown = more;
        shown_room = room;
    }
    shown[shown_count] = entry_count - 1;
    tb_list_set_count(list, shown_count + 1);
    show_row(shown_count++);
}

/* The filter changed: build the list again. */
static void refilter(void)
{
    tb_list_set_count(list, 0);
    shown_count = 0;
    int keep = entry_count;
    entry_count = 0;
    for (int i = 0; i < keep; i++) {
        entry_count = i + 1;
        if (!passes(&entries[i]))
            continue;
        if (shown_count == shown_room) {
            int room = shown_room ? shown_room * 2 : 512;
            int *more = realloc(shown, (usize)room * sizeof(*more));
            if (!more)
                break;
            shown = more;
            shown_room = room;
        }
        shown[shown_count] = i;
        tb_list_set_count(list, shown_count + 1);
        show_row(shown_count++);
    }
    entry_count = keep;
    if (shown_count)
        tb_set_value(list, shown_count - 1);
}

/* ---- Reading ---- */

static char *read_whole(const char *path, i64 *len)
{
    struct gs_file_info info;
    int err = gs_info(path, &info);
    if (err) {
        *len = err;
        return NULL;
    }
    char *buf = malloc(info.size + 1);
    if (!buf) {
        *len = GS_ERR_NO_MEMORY;
        return NULL;
    }
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0) {
        free(buf);
        *len = fd;
        return NULL;
    }
    i64 n = gs_read(fd, buf, info.size);
    gs_close(fd);
    if (n < 0) {
        free(buf);
        *len = n;
        return NULL;
    }
    buf[n] = 0;
    *len = n;
    return buf;
}

/* A log file's lines into the list. Returns the header's start-up time
 * (0 if it has none). */
static u64 load_file(char *buf)
{
    u64 started = 0;
    for (char *line = buf; line && *line;) {
        char *next = strchr(line, '\n');
        if (next)
            *next++ = 0;
        if (!strncmp(line, GS_LOG_HEADER, strlen(GS_LOG_HEADER))) {
            const char *open = strchr(line, '(');
            for (const char *p = open ? open + 1 : ""; *p >= '0' && *p <= '9'; p++)
                started = started * 10 + (u64)(*p - '0');
        }
        struct gs_log_entry e;
        if (gs_log_parse(line, &e)) {
            add_entry(e.ms, e.kind, e.app, e.from, e.text);
            file_until_ms = e.ms;
            file_had_lines = true;
        }
        line = next;
    }
    return started;
}

static u8 ring_buf[16 * 1024];

/* New lines from the kernel's ring. Returns how many were added. */
static int read_ring(void)
{
    int added = 0;
    for (;;) {
        i64 n = gs_log_read(ring_buf, sizeof(ring_buf), next_number);
        if (n <= 0)
            break;
        for (i64 at = 0; at < n;) {
            const struct gs_log_line *r = (const void *)(ring_buf + at);
            if (r->size < sizeof(*r))
                break;
            next_number = r->number + 1;
            if (!file_had_lines || r->ms > file_until_ms) {
                struct gs_log_entry e;
                gs_log_entry_of(r, &e);
                add_entry(e.ms, e.kind, e.app, e.from, e.text);
                added++;
            }
            at += r->size;
        }
    }
    file_had_lines = false;      /* from here on every record is new */
    return added;
}

static void update_info(void)
{
    char info[160], what[80];
    if (source == SOURCE_LIVE)
        strlcpy(what, "This boot", sizeof(what));
    else
        snprintf(what, sizeof(what), "%s.%d", GS_LOG_FILE, file_number);
    const char *f = filter == FILTER_KERNEL ? " \xc2\xb7 kernel only" : "";
    char fbuf[48];
    if (filter == FILTER_PROGRAM) {
        snprintf(fbuf, sizeof(fbuf), " \xc2\xb7 only %s", filter_name);
        f = fbuf;
    }
    snprintf(info, sizeof(info), "%s \xc2\xb7 %d line%s%s%s", what, shown_count,
             shown_count == 1 ? "" : "s", f,
             source != SOURCE_LIVE ? "" : paused ? " \xc2\xb7 paused" : " \xc2\xb7 following");
    tb_set_info(win, info);
}

static void set_ticks(void)
{
    tb_set_item(menus[2], item_boot, source == SOURCE_LIVE ? TB_ITEM_TICKED : 0);
    for (int i = 1; i <= GS_LOG_KEEP; i++)
        tb_set_item(menus[2], item_old[i], source == SOURCE_FILE && file_number == i ? TB_ITEM_TICKED : 0);
    tb_set_item(menus[2], item_pause, (paused ? TB_ITEM_TICKED : 0) |
                                      (source == SOURCE_LIVE ? 0 : TB_ITEM_DISABLED));
    tb_set_item(menus[3], item_every, filter == FILTER_ALL ? TB_ITEM_TICKED : 0);
    tb_set_item(menus[3], item_kernel, filter == FILTER_KERNEL ? TB_ITEM_TICKED : 0);
    tb_set_item(menus[3], item_program, filter == FILTER_PROGRAM ? TB_ITEM_TICKED : 0);
}

static void show_only(tb_window *w)
{
    tb_window *all[4] = { win, crash_win, report_win, program_win };
    for (int i = 0; i < 4; i++)
        if (all[i] != w)
            tb_close_window(all[i]);
    tb_show_window(w);
}

/* This boot: what logkeeper has saved, then the ring. */
static void open_live(void)
{
    free_entries();
    tb_list_set_count(list, 0);
    source = SOURCE_LIVE;
    paused = false;
    next_number = 1;
    file_until_ms = 0;
    file_had_lines = false;
    char path[512];
    gs_log_path(GS_LOG_FILE, path, sizeof(path));
    i64 len;
    char *buf = read_whole(path, &len);
    if (buf) {
        /* Only if it's this start-up's (logkeeper may not have moved
         * the last one aside yet, early on). */
        u64 started = gs_time() - gs_uptime() / 1000;
        char *copy = buf;
        u64 file_started = 0;
        const char *open = strchr(buf, '(');
        if (!strncmp(buf, GS_LOG_HEADER, strlen(GS_LOG_HEADER)) && open)
            for (const char *p = open + 1; *p >= '0' && *p <= '9'; p++)
                file_started = file_started * 10 + (u64)(*p - '0');
        if (file_started + 2 >= started && file_started <= started + 2)
            load_file(copy);
        free(buf);
    }
    read_ring();
    if (shown_count)
        tb_set_value(list, shown_count - 1);
    tb_set_title(win, "Log Viewer");
    set_ticks();
    update_info();
    show_only(win);
}

static void open_old(int n)
{
    char name[48], path[512];
    snprintf(name, sizeof(name), "%s.%d", GS_LOG_FILE, n);
    gs_log_path(name, path, sizeof(path));
    i64 len;
    char *buf = read_whole(path, &len);
    if (!buf) {
        char m[160];
        if (len == GS_ERR_NOT_FOUND)
            snprintf(m, sizeof(m), "There's no %s yet: GS/OS 64 keeps the logs of the last %d start-ups.",
                     name, GS_LOG_KEEP);
        else
            snprintf(m, sizeof(m), "%s couldn't be read: %s", name, gs_error_text((int)len));
        tb_alert(TB_NOTE, m, "OK");
        return;
    }
    free_entries();
    tb_list_set_count(list, 0);
    source = SOURCE_FILE;
    file_number = n;
    file_had_lines = false;
    u64 started = load_file(buf);
    free(buf);
    char title[120];
    if (started) {                 /* which start-up it was */
        static const char *months[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
        struct date_time d;
        date_from_seconds(started, &d);
        snprintf(title, sizeof(title), "%s, started %d %s %d, %02d:%02d", name, d.day,
                 months[d.month - 1], d.year, d.hour, d.minute);
    } else {
        strlcpy(title, name, sizeof(title));
    }
    tb_set_title(win, title);
    if (shown_count)
        tb_set_value(list, shown_count - 1);
    set_ticks();
    update_info();
    show_only(win);
}

/* ---- Crash logs ---- */

static int by_name_newest(const void *a, const void *b)
{
    return -strcmp((const char *)a, (const char *)b);
}

static void list_crashes(void)
{
    char folder[512];
    gs_log_path(NULL, folder, sizeof(folder));
    crash_count = 0;
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd >= 0) {
        struct gs_file_info info;
        usize plen = strlen(GS_LOG_CRASH_NAME);
        while (gs_read_folder(fd, &info) == 1 && crash_count < CRASHES_MAX)
            if (!strncmp(info.name, GS_LOG_CRASH_NAME, plen) && info.name[plen] == ' ')
                strlcpy(crash_names[crash_count++], info.name, sizeof(crash_names[0]));
        gs_close(fd);
    }
    /* Their names end with the date and time, so newest first is Z to A. */
    for (int i = 1; i < crash_count; i++)
        for (int j = i; j > 0 && by_name_newest(crash_names[j - 1], crash_names[j]) > 0; j--) {
            char t[96];
            strlcpy(t, crash_names[j], sizeof(t));
            strlcpy(crash_names[j], crash_names[j - 1], sizeof(t));
            strlcpy(crash_names[j - 1], t, sizeof(t));
        }
    tb_list_set_count(crash_list, crash_count);
    for (int i = 0; i < crash_count; i++) {
        /* "Crash Log 2026-12-09 14.30.05 Points" shows as "2026-12-09 14:30:05"
         * and "Points"; the kernel's own, with no name, as "GS/OS 64". */
        char cells[160], when[64];
        strlcpy(when, crash_names[i] + strlen(GS_LOG_CRASH_NAME) + 1, sizeof(when));
        const char *what = "GS/OS 64";
        char *space = strchr(when, ' ');
        char *after = space ? strchr(space + 1, ' ') : NULL;
        if (after) {
            *after = 0;
            what = after + 1;
        }
        if (space && strlen(space) == 9) {
            space[3] = ':';
            space[6] = ':';
        }
        snprintf(cells, sizeof(cells), "%s|%s", when, what);
        tb_list_set_row(crash_list, i, cells);
    }
    tb_set_info(crash_win, crash_count ? "Return opens a report" :
                "No crash reports: nothing has stopped since this disk was made.");
}

static void open_crashes(void)
{
    list_crashes();
    if (crash_count)
        tb_set_value(crash_list, 0);
    show_only(crash_win);
    tb_focus(crash_list);
}

/* No longer unseen: out of the hidden list (gone once it's empty). */
static void seen(const char *name)
{
    char path[512];
    gs_log_path(GS_LOG_UNSEEN, path, sizeof(path));
    i64 len;
    char *buf = read_whole(path, &len);
    if (!buf)
        return;
    char *out = malloc((usize)len + 1);
    usize o = 0;
    for (char *line = buf; out && line && *line;) {
        char *next = strchr(line, '\n');
        if (next)
            *next++ = 0;
        if (*line && strcmp(line, name) != 0) {
            usize l = strlen(line);
            memcpy(out + o, line, l);
            out[o + l] = '\n';
            o += l + 1;
        }
        line = next;
    }
    if (out && o == 0) {
        gs_delete(path);
    } else if (out) {
        int fd = gs_open(path, GS_OPEN_WRITE, "TXT");
        if (fd >= 0) {
            gs_write(fd, out, o);
            gs_close(fd);
        }
    }
    free(out);
    free(buf);
}

static void open_report(const char *name)
{
    char path[512];
    gs_log_path(name, path, sizeof(path));
    i64 len;
    char *buf = read_whole(path, &len);
    if (!buf) {
        char m[200];
        snprintf(m, sizeof(m), "\xe2\x80\x9c%s\xe2\x80\x9d couldn't be read: %s", name, gs_error_text((int)len));
        tb_alert(TB_STOP, m, "OK");
        return;
    }
    tb_text_set(report, buf, (usize)len);
    free(buf);
    tb_set_title(report_win, name);
    tb_set_info(report_win, "Esc goes back to the list of crash logs");
    seen(name);
    show_only(report_win);
    tb_text_go_to_line(report, 1);
}

/* A report given by its path (a Stop alert's Show Report, through the
 * argument or TB_EVENT_OPEN): only ever one in System/Logs, by its name. */
static void open_report_at(const char *path)
{
    const char *slash = strrchr(path, '/');
    open_report(slash ? slash + 1 : path);
}

/* An unseen report waiting? Open on the newest. */
static bool open_unseen(void)
{
    char path[512];
    gs_log_path(GS_LOG_UNSEEN, path, sizeof(path));
    i64 len;
    char *buf = read_whole(path, &len);
    if (!buf)
        return false;
    char last[96] = "";
    for (char *line = buf; line && *line;) {
        char *next = strchr(line, '\n');
        if (next)
            *next++ = 0;
        if (*line)
            strlcpy(last, line, sizeof(last));
        line = next;
    }
    free(buf);
    if (!last[0])
        return false;
    list_crashes();
    open_report(last);
    return true;
}

/* ---- Edit ---- */

static void copy_lines(void)
{
    tb_window *front = tb_front_window();
    if (front == report_win) {
        tb_text_copy(report);
        return;
    }
    if (front != win)
        return;
    usize size = 0;
    for (int r = 0; r < shown_count; r++)
        if (tb_list_picked(list, r))
            size += strlen(entries[shown[r]].text) + 64;
    if (!size)
        return;
    char *text = malloc(size + 1);
    if (!text)
        return;
    usize at = 0;
    for (int r = 0; r < shown_count; r++) {
        if (!tb_list_picked(list, r))
            continue;
        const struct entry *e = &entries[shown[r]];
        char t[24];
        gs_log_time(e->ms, t, sizeof(t));
        at += (usize)snprintf(text + at, size + 1 - at, "%s\t%s\t%s%s\t%s\n", t,
                              e->kind == GS_LOG_CRASHED ? "!!" : e->kind == GS_LOG_WARNING ? "!" : "-",
                              e->from, e->app ? " (app)" : "", e->text);
    }
    struct gs_scrap_kind k;
    memset(&k, 0, sizeof(k));
    strlcpy(k.type, "TXT", sizeof(k.type));
    k.data = text;
    k.length = at;
    int err = gs_scrap_put(&k, 1);
    free(text);
    if (err) {
        char m[160];
        snprintf(m, sizeof(m), "The lines couldn't be copied: %s", gs_error_text(err));
        tb_alert(TB_STOP, m, "OK");
    }
}

static void select_all(void)
{
    tb_window *front = tb_front_window();
    if (front == report_win) {
        tb_text_select_all(report);
        return;
    }
    if (front != win || !shown_count)
        return;
    for (int r = 0; r < shown_count; r++)
        tb_list_pick(list, r, true);
}

static bool contains(const char *hay, const char *needle)
{
    usize n = strlen(needle);
    for (; *hay; hay++) {
        usize i = 0;
        for (; i < n; i++) {
            char a = hay[i], b = needle[i];
            if (!a)
                return false;
            if (a >= 'A' && a <= 'Z') a += 32;
            if (b >= 'A' && b <= 'Z') b += 32;
            if (a != b)
                break;
        }
        if (i == n)
            return true;
    }
    return false;
}

static void find_next(void)
{
    if (!find_what[0])
        return;
    tb_window *front = tb_front_window();
    if (front == report_win) {
        if (!tb_text_find(report, find_what, 0))
            goto none;
        return;
    }
    if (front != win || !shown_count)
        goto none;
    int start = tb_get_value(list);
    for (int k = 1; k <= shown_count; k++) {
        int r = (start + k) % shown_count;
        const struct entry *e = &entries[shown[r]];
        if (contains(e->text, find_what) || contains(e->from, find_what)) {
            paused = source == SOURCE_LIVE;   /* stay on it: don't follow away */
            tb_set_value(list, r);
            set_ticks();
            update_info();
            return;
        }
    }
none:;
    char m[320];
    snprintf(m, sizeof(m), "\xe2\x80\x9c%s\xe2\x80\x9d wasn't found.", find_what);
    tb_alert(TB_NOTE, m, "OK");
}

static void find(void)
{
    tb_set_text(find_field, find_what);
    tb_focus(find_field);
    if (tb_run_dialog(find_dlg) != 1)
        return;
    tb_get_text(find_field, find_what, sizeof(find_what));
    find_next();
}

/* Filter > One Program…: a small window listing the programs in the
 * lines loaded. Return shows only that one's lines; Esc leaves it. */
static void choose_program(void)
{
    program_count = 0;
    for (int i = 0; i < entry_count && program_count < 64; i++) {
        bool have = false;
        for (int j = 0; j < program_count && !have; j++)
            have = !strcmp(program_names[j], entries[i].from);
        if (!have)
            strlcpy(program_names[program_count++], entries[i].from, sizeof(program_names[0]));
    }
    tb_list_set_count(program_list, program_count);
    int current = 0;
    for (int i = 0; i < program_count; i++) {
        tb_list_set_row(program_list, i, program_names[i]);
        if (filter == FILTER_PROGRAM && !strcmp(program_names[i], filter_name))
            current = i;
    }
    tb_set_value(program_list, current);
    tb_show_window(program_win);
    tb_focus(program_list);
}

static void program_chosen(void)
{
    tb_close_window(program_win);
    if (!program_count)
        return;
    strlcpy(filter_name, program_names[tb_get_value(program_list)], sizeof(filter_name));
    filter = FILTER_PROGRAM;
    refilter();
    set_ticks();
    update_info();
}

/* ---- Setting up ---- */

static void make_menus(void)
{
    menus[0] = tb_new_menu("File");
    item_close = tb_add_item(menus[0], "Close", 'W', 0);

    menus[1] = tb_new_menu("Edit");
    item_copy = tb_add_item(menus[1], "Copy", 'C', 0);
    item_all = tb_add_item(menus[1], "Select All", 'A', 0);
    tb_add_separator(menus[1]);
    item_find = tb_add_item(menus[1], "Find\xe2\x80\xa6", 'F', 0);
    item_again = tb_add_item(menus[1], "Find Again", 'G', 0);

    menus[2] = tb_new_menu("View");
    item_boot = tb_add_item(menus[2], "This Boot", 'B', 0);
    for (int i = 1; i <= GS_LOG_KEEP; i++) {
        char name[32];
        snprintf(name, sizeof(name), "%s.%d", GS_LOG_FILE, i);
        item_old[i] = tb_add_item(menus[2], name, 0, 0);
    }
    item_crashes = tb_add_item(menus[2], "Crash Logs", 'R', 0);
    tb_add_separator(menus[2]);
    item_pause = tb_add_item(menus[2], "Pause", 'P', 0);

    menus[3] = tb_new_menu("Filter");
    item_every = tb_add_item(menus[3], "All Programs", 'U', 0);
    item_kernel = tb_add_item(menus[3], "Kernel Only", 'K', 0);
    item_program = tb_add_item(menus[3], "One Program\xe2\x80\xa6", 'O', 0);
}

static void make_windows(void)
{
    static const int widths[] = { 10, 3, 16, 0 };    /* the last column takes the rest */
    win = tb_new_window("Log Viewer", 0, 0, TB_WINDOW_CLOSE);
    tb_set_key_bar(win, "^P Pause  ^F Find  ^C Copy  ^R Crash Logs  ^Q Quit");
    list = tb_new_list(win, 0, 0, 0, 0, "Time| |From|Line", widths);
    tb_list_pick_several(list, true);
    tb_set_menu_bar(win, menus, 4);

    static const int cwidths[] = { 24, 0 };
    crash_win = tb_new_window("Crash Logs", 0, 0, TB_WINDOW_CLOSE);
    tb_set_key_bar(crash_win, "Return Open  Esc Back  ^B This Boot  ^Q Quit");
    crash_list = tb_new_list(crash_win, 0, 0, 0, 0, "When|What stopped", cwidths);
    tb_set_menu_bar(crash_win, menus, 4);

    report_win = tb_new_window("Crash Log", 0, 0, TB_WINDOW_CLOSE);
    tb_set_key_bar(report_win, "Esc Back  ^F Find  ^C Copy  ^Q Quit");
    report = tb_new_text(report_win, 0, 0, 0, 0, TB_TEXT_READ_ONLY);
    tb_set_menu_bar(report_win, menus, 4);

    find_dlg = tb_new_dialog("Find", 1, 44);
    find_field = tb_new_field(find_dlg, 0, 0, 44, "");
    tb_new_button(find_dlg, TB_BUTTON_ROW, 0, "Cancel", 0);
    tb_new_button(find_dlg, TB_BUTTON_ROW, 0, "Find", TB_BUTTON_DEFAULT);

    static const int pwidths[] = { 0 };
    program_win = tb_new_window("Show Lines From", 12, 30, TB_WINDOW_FLOATING | TB_WINDOW_CLOSE);
    tb_set_key_bar(program_win, "Return Show  Esc Cancel");
    program_list = tb_new_list(program_win, 0, 0, 12, 30, NULL, pwidths);
    tb_close_window(program_win);     /* shown only when asked for */
}

/* Esc or Close: from a report back to the list, from the list back to
 * the log; on the log itself, Close quits. */
static void back(void)
{
    tb_window *front = tb_front_window();
    if (front == report_win)
        open_crashes();
    else if (front == crash_win)
        show_only(win);
    else
        tb_quit();
}

int main(void)
{
    if (!tb_start())
        return 1;

    /* Reading needs the system, or an admin with admin on. On the desktop
     * the system's password box asks, then it opens again as admin; in a
     * shell, addo is how. */
    i64 r = gs_log_read(ring_buf, sizeof(ring_buf), 1);
    if (r == GS_ERR_DENIED) {
        if (!gs_on_desktop() || gs_reopen_as_admin("Log Viewer wants to read the system log.") != GS_OK)
            tb_alert(TB_NOTE, "The system log can only be read by admins, with admin turned on. "
                              "In a shell, type: addo log", "OK");
        tb_end();
        return 1;
    }

    make_menus();
    make_windows();
    open_live();
    tb_focus(list);
    if (gs_argc > 1)
        open_report_at(gs_argv[1]);  /* a report's path: that report (a Stop alert's Show Report) */
    else
        open_unseen();

    tb_set_timer(500, true);
    tb_event e;
    while (tb_next_event(&e, TB_FOREVER)) {
        switch (e.kind) {
        case TB_EVENT_TIMER:
            if (source == SOURCE_LIVE && !paused) {
                /* Follow: the highlight moves on with new lines, if it
                 * was on the last one and only one line is picked. */
                int was_last = shown_count - 1;
                bool follow = tb_get_value(list) >= was_last && tb_list_picked_count(list) <= 1;
                if (read_ring()) {
                    if (follow && shown_count)
                        tb_set_value(list, shown_count - 1);
                    update_info();
                }
            }
            break;
        case TB_EVENT_OPEN:
            open_report_at(e.path);
            break;
        case TB_EVENT_CONTROL:
            if (e.control == crash_list && crash_count)
                open_report(crash_names[tb_get_value(crash_list)]);
            else if (e.control == program_list)
                program_chosen();
            break;
        case TB_EVENT_KEY:
            /* Esc goes back from a report or the crash list; on the log
             * itself it does nothing (^W or ^Q quit). */
            if (e.key == GS_KEY_ESCAPE && tb_front_window() != win)
                back();
            break;
        case TB_EVENT_CLOSE:
            if (e.window == program_win)
                tb_close_window(program_win);
            else
                back();
            break;
        case TB_EVENT_MENU:
            if (e.menu == menus[0]) {
                if (e.item == item_close)
                    back();
            } else if (e.menu == menus[1]) {
                if (e.item == item_copy)
                    copy_lines();
                else if (e.item == item_all)
                    select_all();
                else if (e.item == item_find)
                    find();
                else if (e.item == item_again)
                    find_what[0] ? find_next() : find();
            } else if (e.menu == menus[2]) {
                if (e.item == item_boot)
                    open_live();
                else if (e.item == item_crashes)
                    open_crashes();
                else if (e.item == item_pause && source == SOURCE_LIVE) {
                    paused = !paused;
                    if (!paused && read_ring() && shown_count)
                        tb_set_value(list, shown_count - 1);
                    set_ticks();
                    update_info();
                } else
                    for (int i = 1; i <= GS_LOG_KEEP; i++)
                        if (e.item == item_old[i])
                            open_old(i);
            } else if (e.menu == menus[3]) {
                if (e.item == item_every || e.item == item_kernel) {
                    filter = e.item == item_every ? FILTER_ALL : FILTER_KERNEL;
                    refilter();
                    set_ticks();
                    update_info();
                    show_only(win);
                } else if (e.item == item_program) {
                    show_only(win);
                    choose_program();
                }
            }
            break;
        case TB_EVENT_QUIT:
            tb_quit();             /* nothing to save */
            break;
        }
    }
    tb_end();
    return 0;
}
