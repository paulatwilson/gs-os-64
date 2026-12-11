/* Debugging a Tinker program from Tinker Workshop (docs/workshop-spec.md,
 * step 5).
 *
 * Only a program built with `tinker -debug` uses this. Its made code
 * calls tk_rt_debug_line before each statement, tk_rt_debug_enter and
 * tk_rt_debug_leave as each function starts and ends (a shadow call
 * stack), and tk_rt_debug_start first of all, with tables of its
 * variables (gen.c). No new kernel call: the program opens a letterbox,
 * PERSON/tinker-TASK, and takes orders only from the program that
 * started it (gs_task_info.starter, stamped on each message by the
 * kernel). It reports back on its print output, as hidden lines the
 * Workshop reads (Tab, then workshop-...), as Live's picks are.
 *
 * Orders (one a message, plain text):
 *   go              run on (also the first order, after the stop points)
 *   in, over, out   step: into calls, over them, or out of this function
 *   pause           stop at the next line run
 *   stops\tF\tL...  the stop points, in place of any before (F a file as
 *                   Tinker names it, L its line); stops+ adds more
 *   once\tF\tL      stop there just once (Run to this line), then forget it
 * Reports, each a line:
 *   \tworkshop-stopped\tFILE\tLINE\tWHY     WHY: stop, step, pause, crash
 *   \tworkshop-frame\tNAME\tFILE\tLINE      the call stack, innermost first
 *   \tworkshop-value\tlocal|global\tNAME\tVALUE
 *   \tworkshop-shown                        the end of one report */

#include "runtime.h"
#include "gs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* gen.c's tables, in the program's read-only data: a function's (or the
 * globals') name and file, then its variables. Names are offsets into
 * the data, as C strings. */
struct dbg_var {
    i64 name, kind, where, slot, line, type;   /* type: gen.c's debug_type, as text */
};
struct dbg_table {
    i64 name, file, count;
    struct dbg_var vars[];
};
enum { K_OTHER, K_INT, K_FLOAT, K_BOOL, K_STRING, K_LIST, K_RECORD, K_HANDLE, K_FUNCTION };
enum { W_GLOBAL, W_FRAME, W_BOXED, W_CAPTURED };   /* W_CAPTURED: slot is where the arrow is, box number << 32 */

struct frame {
    const struct dbg_table *table;
    u64 fp;
    const char *file;
    i64 line;
};

#define MOST_FRAMES 256
#define MOST_STOPS  128
#define FILE_NAME   64

static bool on;
static const char *data;                 /* the read-only data's start */
static u8 *globals;
static const struct dbg_table *global_table;
static struct frame frames[MOST_FRAMES];
static int depth;                        /* frames in use (more than MOST_FRAMES are counted, not kept) */
static int box = -1;
static int starter;
static struct { char file[FILE_NAME]; i64 line; } stops[MOST_STOPS];
static int stop_count;
static struct { char file[FILE_NAME]; i64 line; } once;   /* line 0: none */
static enum { RUN, STEP_IN, STEP_OVER, STEP_OUT, PAUSE } mode;
static int step_depth;
static u32 ticks;

static const char *at_data(i64 offset)
{
    return offset < 0 ? "" : data + offset;
}

static void say(const char *s)
{
    gs_write(GS_STDOUT, s, strlen(s));
}

/* ---- Values, as text ---- */

/* Tabs and newlines would break a report's line: shown as spaces. */
static void put_clean(char *out, usize room, const char *s, usize len)
{
    usize n = 0;
    for (usize i = 0; i < len && n + 4 < room; i++)
        out[n++] = s[i] == '\t' || s[i] == '\n' || s[i] == '\r' ? ' ' : s[i];
    if (len > n && n + 4 <= room) {
        memcpy(out + n, "...", 3);
        n += 3;
    }
    out[n] = '\0';
}

static void decimal_text(char *out, usize room, double d)
{
    bool minus = d < 0;
    if (minus)
        d = -d;
    i64 whole = (i64)d;
    i64 part = (i64)((d - (double)whole) * 1000.0 + 0.5);
    if (part >= 1000) {
        whole++;
        part -= 1000;
    }
    int tail = 3;
    while (tail > 1 && part % 10 == 0) {
        part /= 10;
        tail--;
    }
    snprintf(out, room, "%s%ld.%0*ld", minus ? "-" : "", (long)whole, tail, (long)part);
}

/* ---- Inside lists and records, by the type gen.c wrote ---- */

struct shown {
    char *out;
    usize room, n;
};

static void put(struct shown *s, const char *text)
{
    while (*text && s->n + 1 < s->room)
        s->out[s->n++] = *text++;
    s->out[s->n] = '\0';
}

/* Past one type in the text. */
static void skip_type(const char **d)
{
    char c = **d;
    if (!c)
        return;
    (*d)++;
    if (c == '[' || c == 'B') {
        skip_type(d);
    } else if (c == '{') {
        while (**d && **d != '}') {
            while (**d && **d != ':')
                (*d)++;
            if (**d == ':')
                (*d)++;
            skip_type(d);
            if (**d == ',')
                (*d)++;
        }
        if (**d == '}')
            (*d)++;
    }
}

static void show_value(struct shown *s, const char **d, i64 v, int depth);

static void show_list(struct shown *s, const char **d, const struct tk_list *l, int depth)
{
    const char *item = *d;
    skip_type(d);
    if (!l) {
        put(s, "none");
        return;
    }
    put(s, "[");
    for (i64 i = 0; i < l->len; i++) {
        if (s->n + 24 >= s->room || depth >= 3) {
            char more[32];
            snprintf(more, sizeof(more), "%s… %ld more", i ? ", " : "", (long)(l->len - i));
            put(s, more);
            break;
        }
        if (i)
            put(s, ", ");
        const char *t = item;
        show_value(s, &t, l->items[i], depth + 1);
    }
    put(s, "]");
}

static void show_record(struct shown *s, const char **d, const struct tk_record *r, int depth)
{
    put(s, "{ ");
    i64 i = 0;
    bool cut = false;
    while (**d && **d != '}') {
        char name[48];
        usize k = 0;
        while (**d && **d != ':') {
            if (k + 1 < sizeof(name))
                name[k++] = **d;
            (*d)++;
        }
        name[k] = '\0';
        if (**d == ':')
            (*d)++;
        if (!cut && (s->n + 24 >= s->room || depth >= 3)) {
            put(s, "…");
            cut = true;
        }
        if (cut) {
            skip_type(d);
        } else {
            if (i)
                put(s, ", ");
            put(s, name);
            put(s, ": ");
            show_value(s, d, r->shape && i < r->shape->count ? r->fields[i] : 0, depth + 1);
        }
        if (**d == ',')
            (*d)++;
        i++;
    }
    if (**d == '}')
        (*d)++;
    put(s, " }");
}

static void value_text(char *out, usize room, i64 kind, i64 v);

static void show_value(struct shown *s, const char **d, i64 v, int depth)
{
    char c = **d, one[480];
    switch (c) {
    case '[':
        (*d)++;
        show_list(s, d, (const struct tk_list *)v, depth);
        return;
    case 'B': {                          /* kept in a box, or none */
        (*d)++;
        const struct tk_box *b = (const struct tk_box *)v;
        if (!b) {
            skip_type(d);
            put(s, "none");
            return;
        }
        show_value(s, d, b->value, depth);
        return;
    }
    case '{':
        if (!v) {
            skip_type(d);                /* past its fields */
            put(s, "none");
            return;
        }
        (*d)++;
        show_record(s, d, (const struct tk_record *)v, depth);
        return;
    default:
        if (c)
            (*d)++;
        value_text(one, sizeof(one), c == 'i' ? K_INT : c == 'f' ? K_FLOAT : c == 'b' ? K_BOOL : c == 's' ? K_STRING
                   : c == 'h' ? K_HANDLE : c == 'F' ? K_FUNCTION : K_OTHER, v);
        put(s, one);
    }
}

static void value_text(char *out, usize room, i64 kind, i64 v)
{
    char inner[400];
    switch (kind) {
    case K_INT:
        snprintf(out, room, "%ld", (long)v);
        return;
    case K_BOOL:
        snprintf(out, room, "%s", v ? "true" : "false");
        return;
    case K_FLOAT: {
        double d;
        memcpy(&d, &v, sizeof(d));
        decimal_text(out, room, d);
        return;
    }
    case K_STRING: {
        const struct tk_string *s = (const struct tk_string *)v;
        if (!s) {
            snprintf(out, room, "none");
            return;
        }
        put_clean(inner, sizeof(inner), s->bytes, (usize)s->len);
        snprintf(out, room, "\"%s\"", inner);
        return;
    }
    case K_LIST: {
        const struct tk_list *l = (const struct tk_list *)v;
        if (!l)
            snprintf(out, room, "none");
        else
            snprintf(out, room, "[%ld item%s]", (long)l->len, l->len == 1 ? "" : "s");
        return;
    }
    case K_RECORD:
        snprintf(out, room, v ? "{ ... }" : "none");
        return;
    case K_HANDLE:
        snprintf(out, room, v ? "(made by the Toolbox)" : "none");
        return;
    case K_FUNCTION:
        snprintf(out, room, v ? "(a function)" : "none");
        return;
    default:
        snprintf(out, room, "...");
        return;
    }
}

/* Where a variable's value is kept, in a frame at fp (or the globals). */
static const i64 *place_of(const struct dbg_var *v, u64 fp)
{
    if (v->where == W_GLOBAL)
        return (const i64 *)(globals + v->slot);
    if (v->where == W_CAPTURED) {        /* from around an arrow: in its boxes */
        const struct tk_function *f = *(const struct tk_function **)(fp + (u64)(v->slot & 0xffffffff));
        i64 i = v->slot >> 32;
        if (!f || i >= f->box_count || !f->boxes[i])
            return NULL;
        return &f->boxes[i]->value;
    }
    const i64 *slot = (const i64 *)(fp + (u64)v->slot);
    if (v->where == W_BOXED) {
        const struct tk_box *b = (const struct tk_box *)*slot;
        return b ? &b->value : NULL;
    }
    return slot;
}

static void report_vars(const struct dbg_table *t, u64 fp, const char *which, i64 upto)
{
    char line[1100], value[1000];
    for (i64 i = 0; t && i < t->count; i++) {
        const struct dbg_var *v = &t->vars[i];
        if (upto && v->line > upto)
            continue;                    /* not made yet */
        const i64 *p = place_of(v, fp);
        const char *type = at_data(v->type);
        if (p && (type[0] == '[' || type[0] == '{' || type[0] == 'B')) {
            struct shown s = { value, sizeof(value), 0 };
            value[0] = '\0';
            show_value(&s, &type, *p, 0);
        } else if (p)
            value_text(value, sizeof(value), v->kind, *p);
        else
            snprintf(value, sizeof(value), "none");
        snprintf(line, sizeof(line), "\tworkshop-value\t%s\t%s\t%s\n", which, at_data(v->name), value);
        say(line);
    }
}

static void report(const char *why)
{
    char line[256];
    const struct frame *top = depth > 0 ? &frames[(depth > MOST_FRAMES ? MOST_FRAMES : depth) - 1] : NULL;
    snprintf(line, sizeof(line), "\tworkshop-stopped\t%s\t%ld\t%s\n", tk_rt_where.file, (long)tk_rt_where.line, why);
    say(line);
    for (int i = (depth > MOST_FRAMES ? MOST_FRAMES : depth) - 1; i >= 0; i--) {
        const struct frame *f = &frames[i];
        const char *name = f->table ? at_data(f->table->name) : "";
        snprintf(line, sizeof(line), "\tworkshop-frame\t%s\t%s\t%ld\n", name[0] ? name : "(the program)",
                 f->file ? f->file : "", (long)f->line);
        say(line);
    }
    if (top && top->table && top->table != global_table)
        report_vars(top->table, top->fp, "local", top->line);
    report_vars(global_table, 0, "global", 0);
    say("\tworkshop-shown\n");
}

/* ---- Orders from the Workshop ---- */

static void take_stops(char *s, bool adding)
{
    if (!adding)
        stop_count = 0;
    char *file = strtok(s, "\t");
    while (file) {
        char *num = strtok(NULL, "\t");
        if (!num)
            break;
        if (stop_count < MOST_STOPS) {
            snprintf(stops[stop_count].file, FILE_NAME, "%s", file);
            stops[stop_count].line = atol(num);
            stop_count++;
        }
        file = strtok(NULL, "\t");
    }
}

/* One order; true if it lets a stopped program go on. */
static bool obey(char *order)
{
    if (strncmp(order, "once\t", 5) == 0) {
        char *file = order + 5, *tab = strchr(file, '\t');
        if (tab) {
            *tab = '\0';
            snprintf(once.file, FILE_NAME, "%s", file);
            once.line = atol(tab + 1);
        }
        return false;
    }
    if (strncmp(order, "stops", 5) == 0) {
        bool adding = order[5] == '+';
        char *rest = order + (adding ? 6 : 5);
        take_stops(*rest == '\t' ? rest + 1 : rest, adding);
        return false;
    }
    int now = depth;
    if (strcmp(order, "go") == 0) {
        mode = RUN;
        return true;
    }
    if (strcmp(order, "in") == 0) {
        mode = STEP_IN;
        return true;
    }
    if (strcmp(order, "over") == 0) {
        mode = STEP_OVER;
        step_depth = now;
        return true;
    }
    if (strcmp(order, "out") == 0) {
        mode = STEP_OUT;
        step_depth = now;
        return true;
    }
    if (strcmp(order, "pause") == 0) {
        mode = PAUSE;
        return false;
    }
    return false;
}

/* The next order, waiting up to ms; true if one came that lets it go on. */
static bool next_order(u64 ms, bool *came)
{
    struct gs_message m;
    *came = false;
    int n = gs_box_collect(box, &m, ms);
    if (n < 0)
        return false;
    if (m.from_task != starter)
        return false;                    /* only the program that started this one */
    *came = true;
    char order[GS_MESSAGE_MAX + 1];
    usize len = m.length < GS_MESSAGE_MAX ? m.length : GS_MESSAGE_MAX;
    memcpy(order, m.data, len);
    order[len] = '\0';
    return obey(order);
}

/* Stopped: report, then wait for go or a step. */
static void stop_here(const char *why)
{
    report(why);
    for (;;) {
        bool came;
        if (next_order(GS_FOREVER, &came))
            return;
    }
}

/* ---- Called by made code ---- */

/* The program that started this one, as the kernel's task list says. */
static int me;                           /* this program's task */

static int my_starter(void)
{
    struct gs_user_info u;
    if (gs_get_user(&u) != GS_OK)
        return 0;
    me = u.task;                         /* not getpid(): libc's is always 1 */
    int found = 0;
    struct gs_task_info *list = malloc(sizeof(*list) * 256);
    if (!list)
        return 0;
    int n = gs_tasks(list, 256);
    for (int i = 0; i < n; i++)
        if (list[i].id == me)
            found = list[i].starter;
    free(list);
    return found;
}

static void crashed(const char *file, i64 line)
{
    (void)file;
    (void)line;
    if (on && box >= 0)
        report("crash");
}

void tk_rt_debug_start(const struct dbg_table *table, u8 *globals_at, const char *data_at)
{
    data = data_at;
    globals = globals_at;
    global_table = table;
    starter = my_starter();
    if (!starter) {
        say("\tworkshop-debug\tfailed\tits starter isn't known\n");
        return;                          /* run as ever */
    }
    char name[GS_BOX_NAME], line[128];
    int err = gs_app_box_name(name, NULL);
    if (err != GS_OK) {
        snprintf(line, sizeof(line), "\tworkshop-debug\tfailed\tno letterbox name (%d)\n", err);
        say(line);
        return;
    }
    snprintf(name + 33, GS_BOX_NAME - 33, "tinker-%d", me);
    box = gs_box_open(name, GS_POST_SAME_USER);
    if (box < 0) {
        snprintf(line, sizeof(line), "\tworkshop-debug\tfailed\tcan't open its letterbox (%d)\n", box);
        say(line);
        return;
    }
    on = true;
    tk_rt_debug_crashed = crashed;
    say("\tworkshop-debug\tready\n");
    /* The stop points come first, then go (or in, to stop at once). Up to
     * 5 seconds, then it runs anyway. */
    u64 waited = 0;
    while (waited < 5000) {
        bool came;
        if (next_order(100, &came)) {
            snprintf(line, sizeof(line), "\tworkshop-debug\tgoing\t%d\t%s\t%s\n", stop_count,
                     stop_count ? stops[0].file : "", tk_rt_where.file ? tk_rt_where.file : "");
            say(line);
            return;
        }
        waited = came ? 0 : waited + 100;
    }
    say("\tworkshop-debug\tfailed\tno go from the Workshop\n");
}

/* Orders that came while running: new stop points, or pause. */
static void orders_waiting(void)
{
    bool came;
    do
        next_order(0, &came);
    while (came);
}

void tk_rt_debug_enter(const struct dbg_table *table, u64 fp)
{
    if (on && depth == 1)
        orders_waiting();                /* a handler, called from run(): the stop points may have changed */
    if (depth < MOST_FRAMES)
        frames[depth] = (struct frame){ table, fp, tk_rt_where.file, tk_rt_where.line };
    depth++;
}

void tk_rt_debug_leave(void)
{
    if (depth > 0)
        depth--;
}

/* A file's name without its folder: the Workshop and Tinker may name
 * one with or without it. */
static const char *last_part(const char *name)
{
    const char *slash = strrchr(name, '/');
    return slash ? slash + 1 : name;
}

static bool is_stop(const char *file, i64 line)
{
    if (once.line == line && strcmp(last_part(once.file), last_part(file)) == 0)
        return true;
    for (int i = 0; i < stop_count; i++)
        if (stops[i].line == line && strcmp(last_part(stops[i].file), last_part(file)) == 0)
            return true;
    return false;
}

void tk_rt_debug_line(void)
{
    if (!on)
        return;
    if (depth > 0 && depth <= MOST_FRAMES) {
        frames[depth - 1].file = tk_rt_where.file;
        frames[depth - 1].line = tk_rt_where.line;
    }
    if (++ticks % 64 == 0)
        orders_waiting();                /* a pause, or new stop points, in a long run of code */
    const char *why = NULL;
    if (mode == PAUSE)
        why = "pause";
    else if (mode == STEP_IN || (mode == STEP_OVER && depth <= step_depth) || (mode == STEP_OUT && depth < step_depth))
        why = "step";
    else if (is_stop(tk_rt_where.file, tk_rt_where.line))
        why = "stop";
    if (why) {
        mode = RUN;
        once.line = 0;                   /* any stop ends a Run to this line */
        stop_here(why);
    }
}
