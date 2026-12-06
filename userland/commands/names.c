/* names: name clashes between commands and apps, and every name.
 *
 *   names      the clashes: a package that wants a name another has
 *   names -a   every name you can type too: full name, short names, where
 *
 * Reads System/Names and your Home/Settings/Names (docs/names-spec.md).
 * The shell brings both up to date before it runs this. The facts come
 * from libgs names.h, so the Finder can show the same ones later.
 *
 * Its package.info (read by the Makefile):
 *   aliases = nam
 *   description = Show name clashes; -a lists every command and app name
 */

#include "gs.h"
#include "date.h"
#include "names.h"

static const char *place_text(int place)
{
    return place == GSNAMES_COMMANDS ? "System/Commands" :
           place == GSNAMES_UTILITIES ? "System/Utilities" :
           place == GSNAMES_APPS ? "/Apps" : "Home/Apps";
}

static const char *leaf(const char *path)
{
    const char *last = path;
    for (const char *p = path; *p; p++)
        if (*p == '/')
            last = p + 1;
    return last;
}

static void print_date(u64 secs)
{
    static const char *months[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    struct date_time d;
    date_from_seconds(secs, &d);
    printf("%d %s %d, %02d:%02d", d.day, months[d.month - 1], d.year, d.hour, d.minute);
}

static void trouble(const struct gs_names_trouble *t)
{
    if (t->system_err)
        printf(C_GREY "  Can't read System/Names: %s" C_RESET "\n",
               gs_error_text(t->system_err));
    if (t->home_err && t->home_err != GS_ERR_NOT_FOUND)
        printf(C_GREY "  Can't read your list of names: %s" C_RESET "\n",
               gs_error_text(t->home_err));
}

/* ---- The clashes ---- */

static bool show_clashes(bool heading)
{
    struct gs_names_where w;
    gs_names_where(&w);
    struct gs_names_clash *c;
    usize n;
    struct gs_names_trouble t;
    if (gs_names_clashes(&c, &n, &t) != GS_OK) {
        printf(C_RED "  names: out of memory" C_RESET "\n");
        return false;
    }
    printf("\n");
    if (heading)
        printf(C_GREY "  Clashes" C_RESET "\n");
    else
        trouble(&t);
    if (!n)
        printf("  No name clashes.\n");
    for (usize i = 0; i < n; i++) {
        printf("  " C_WHITE "%s" C_RESET "\n", c[i].name);
        printf("    Has it:    %s\n", c[i].has);
        printf("    Wants it:  %s\n", c[i].wants);
        /* Your app wanting an /Apps name: your answer decides. */
        /* A system command or utility always keeps its name. */
        usize cl = strlen(w.commands), ul = strlen(w.utilities);
        bool command = (strncmp(c[i].has, w.commands, cl) == 0 && c[i].has[cl] == '/') ||
                       (strncmp(c[i].has, w.utilities, ul) == 0 && c[i].has[ul] == '/');
        if (c[i].place == GSNAMES_HOME_APPS && !command &&
            strncmp(c[i].wants, w.home_apps, strlen(w.home_apps)) == 0 &&
            strncmp(c[i].has, w.home_apps, strlen(w.home_apps)) != 0) {
            if (!strcmp(c[i].mine, "yes"))
                printf("    You said yes, so yours runs for you.\n");
            else if (!strcmp(c[i].mine, "no"))
                printf("    You said no, so \"%s\" runs.\n", leaf(c[i].has));
            else
                printf("    Not asked yet: the shell asks before your next command.\n");
        }
        printf(C_GREY "    Found:     ");
        if (c[i].found)
            print_date(c[i].found);
        else
            printf("not known");
        printf(C_RESET "\n");
    }
    free(c);
    return true;
}

/* ---- Every name, one line per package ---- */

struct package {
    char id[GSNAMES_ID_MAX];
    char path[GSNAMES_PATH_MAX];
    char name[GSNAMES_NAME_MAX];
    char shorts[GSNAMES_ALIASES_MAX * (GSNAMES_ALIAS_MAX + 2) + 1];
    int  place;
};

struct table {
    struct package *p;
    usize n;
    bool failed;
};

static void add_entry(void *ctx, const struct gs_names_entry *e)
{
    struct table *t = ctx;
    if (t->failed)
        return;
    usize i = 0;
    while (i < t->n && strcmp(t->p[i].id, e->id) != 0)
        i++;
    if (i == t->n) {
        struct package *more = realloc(t->p, (t->n + 1) * sizeof(*t->p));
        if (!more) {
            t->failed = true;
            return;
        }
        t->p = more;
        memset(&t->p[i], 0, sizeof(t->p[i]));
        strlcpy(t->p[i].id, e->id, sizeof(t->p[i].id));
        strlcpy(t->p[i].path, e->path, sizeof(t->p[i].path));
        t->p[i].place = e->place;
        t->n++;
    }
    struct package *p = &t->p[i];
    if (!e->alias) {
        strlcpy(p->name, e->name, sizeof(p->name));
    } else {
        if (p->shorts[0])
            strlcat(p->shorts, ", ", sizeof(p->shorts));
        strlcat(p->shorts, e->name, sizeof(p->shorts));
    }
}

/* By place, then by name ignoring capitals. */
static int lower(int ch) { return ch >= 'A' && ch <= 'Z' ? ch + 32 : ch; }

static bool before(const struct package *a, const struct package *b)
{
    if (a->place != b->place)
        return a->place < b->place;
    const char *x = a->name, *y = b->name;
    while (*x && lower(*x) == lower(*y))
        x++, y++;
    return lower(*x) < lower(*y);
}

static bool show_all(void)
{
    struct table t = { NULL, 0, false };
    struct gs_names_trouble tr;
    gs_names_list(add_entry, &t, &tr);
    if (t.failed) {
        printf(C_RED "  names: out of memory" C_RESET "\n");
        free(t.p);
        return false;
    }
    /* A package whose full name is kept for the shell has only aliases. */
    int width = 4;
    for (usize i = 0; i < t.n; i++) {
        if (!t.p[i].name[0])
            strlcpy(t.p[i].name, leaf(t.p[i].path), sizeof(t.p[i].name));
        int len = (int)strlen(t.p[i].name);
        if (len > width)
            width = len < 24 ? len : 24;
    }
    for (usize i = 1; i < t.n; i++) {          /* insertion sort: ~100 rows */
        struct package keep = t.p[i];
        usize j = i;
        for (; j > 0 && before(&keep, &t.p[j - 1]); j--)
            t.p[j] = t.p[j - 1];
        t.p[j] = keep;
    }
    printf("\n");
    trouble(&tr);
    printf(C_GREY "  %-*s  %-14s %s" C_RESET "\n", width, "Name", "Short names", "Where");
    for (usize i = 0; i < t.n; i++)
        printf("  " C_BLUE "%-*s" C_RESET "  %-14s %s\n", width, t.p[i].name, t.p[i].shorts,
               place_text(t.p[i].place));
    free(t.p);
    return true;
}

int main(int argc, char **argv)
{
    bool all = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-a")) {
            all = true;
        } else {
            printf("  Usage: names [-a]\n");
            return 1;
        }
    }
    if (all && !show_all())
        return 1;
    if (!show_clashes(all))
        return 1;
    if (!all)
        printf(C_GREY "\n  names -a lists every command and app name." C_RESET "\n");
    printf("\n");
    return 0;
}
