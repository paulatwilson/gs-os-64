/* help: list the commands.
 *
 * The commands and their short names come from System/Names (the shell
 * brings it up to date first); what each does, from the "description ="
 * line in its package.info. If the list can't be read, the packages in
 * System/Commands and System/Utilities are read instead. The shell's built-ins have their own
 * lines here. See docs/names-spec.md.
 *
 * Its package.info (read by the Makefile):
 *   aliases = hel
 *   description = This list
 */

#include "gs.h"
#include "names.h"

#define MAX_COMMANDS 96

struct command {
    char id[GSNAMES_ID_MAX];
    char path[GSNAMES_PATH_MAX];
    char name[40];
    char shorts[40];
    char text[160];
};

static struct command commands[MAX_COMMANDS];
static int count;

static const char *built_in[][3] = {
    { "prefix", "pre", "Change folder (built into the shell)" },
    { "home",   "hom", "Go to your home folder (built into the shell)" },
    { "exit",   "",    "Close this shell (built into the shell)" },
    { "logout", "bye", "Log out, closing every shell (built into the shell)" },
};

static struct command *find(const char *id)
{
    for (int i = 0; i < count; i++)
        if (!strcmp(commands[i].id, id))
            return &commands[i];
    if (count == MAX_COMMANDS)
        return NULL;
    struct command *c = &commands[count++];
    memset(c, 0, sizeof(*c));
    strlcpy(c->id, id, sizeof(c->id));
    return c;
}

static void add_short(struct command *c, const char *alias)
{
    if (c->shorts[0])
        strlcat(c->shorts, ", ", sizeof(c->shorts));
    strlcat(c->shorts, alias, sizeof(c->shorts));
}

static void from_list(void *ctx, const struct gs_names_entry *e)
{
    (void)ctx;
    if (e->place != GSNAMES_COMMANDS && e->place != GSNAMES_UTILITIES)
        return;
    struct command *c = find(e->id);
    if (!c)
        return;
    strlcpy(c->path, e->path, sizeof(c->path));
    if (e->alias)
        add_short(c, e->name);
    else
        strlcpy(c->name, e->name, sizeof(c->name));
}

/* Without System/Names: each package's own names, unchecked. */
static void from_place(const char *folder, int place)
{
    struct gsnames_package *pkgs = NULL;
    usize n = 0;
    gs_names_read_place(folder, place, &pkgs, &n, NULL);
    for (usize i = 0; i < n; i++) {
        struct command *c = find(pkgs[i].id);
        if (!c)
            break;
        strlcpy(c->path, pkgs[i].path, sizeof(c->path));
        strlcpy(c->name, pkgs[i].name, sizeof(c->name));
        for (int a = 0; a < pkgs[i].alias_count; a++)
            add_short(c, pkgs[i].aliases[a]);
    }
    free(pkgs);
}

static void from_folder(void)
{
    struct gs_names_where w;
    gs_names_where(&w);
    from_place(w.commands, GSNAMES_COMMANDS);
    from_place(w.utilities, GSNAMES_UTILITIES);
    from_place(w.control_panel, GSNAMES_UTILITIES);
}

int main(void)
{
    struct gs_names_trouble t;
    gs_names_list(from_list, NULL, &t);
    if (t.system_err) {
        count = 0;
        from_folder();
    }
    for (int i = 0; i < count; i++)
        gs_names_description(commands[i].path, commands[i].text, sizeof(commands[i].text));
    for (int i = 0; i < 4 && count < MAX_COMMANDS; i++) {
        struct command *c = &commands[count++];
        memset(c, 0, sizeof(*c));
        strlcpy(c->name, built_in[i][0], sizeof(c->name));
        strlcpy(c->shorts, built_in[i][1], sizeof(c->shorts));
        strlcpy(c->text, built_in[i][2], sizeof(c->text));
    }
    for (int i = 1; i < count; i++) {           /* by name: ~35 rows */
        struct command keep = commands[i];
        int j = i;
        for (; j > 0 && strcmp(keep.name, commands[j - 1].name) < 0; j--)
            commands[j] = commands[j - 1];
        commands[j] = keep;
    }

    printf("\n" C_GREY "  %-10s %-6s %s" C_RESET "\n", "Command", "Short", "What it does");
    if (t.system_err)
        printf(C_GREY "  (Can't read System/Names: %s. Read from System/Commands and Utilities.)" C_RESET
               "\n", gs_error_text(t.system_err));
    for (int i = 0; i < count; i++)
        if (commands[i].name[0])
            printf("  " C_BLUE "%-10s" C_RESET " %-6s %s\n", commands[i].name,
                   commands[i].shorts, commands[i].text);
    printf("\n  Names with spaces go in quotes:  " C_WHITE "type \"Read Me\"" C_RESET "\n");
    printf("  Apps in the Apps folder run by name too, such as " C_WHITE "\"GS Edit\"" C_RESET
           ". " C_WHITE "names -a" C_RESET " lists them.\n\n");
    printf("  Typing:  " C_WHITE "Tab" C_RESET "        finishes a name (twice lists the choices)\n");
    printf("           " C_WHITE "Up, Down" C_RESET "   earlier commands, kept after you log out\n");
    printf("           " C_WHITE "Ctrl-minus" C_RESET " find an earlier command in a list\n");
    printf("           " C_WHITE "Ctrl-C" C_RESET "     clears the line you're typing\n");
    printf("           A command starting with a space isn't kept.\n\n");
    printf("  Shells:  " C_WHITE "Ctrl-E" C_RESET "     a new shell\n");
    printf("           " C_WHITE "Ctrl-N" C_RESET "     the next shell\n");
    printf("           " C_WHITE "Ctrl-T" C_RESET "     the task menu: your programs and shells (Tab for its tabs)\n\n");
    printf("  In programs:  " C_WHITE "Ctrl-Space" C_RESET " the menus    " C_WHITE "Ctrl-Q" C_RESET " quit\n\n");
    return 0;
}
