/* The GS/OS 64 shell.
 *
 * ProDOS-style, modernised:
 *   - The prompt shows where you are in colour, then a white ]
 *   - Names can have spaces: put them in quotes, "Old Ideas"
 *   - Every command is a separate program, except the three that change
 *     the shell itself: prefix and home (its folder) and logout
 *   - Every command also answers to its first three letters
 *   - Up and down arrows bring back earlier lines
 *   - Tab finishes command and file names
 */

#include "gs.h"

#define LINE_MAX     512
#define MAX_ARGS     32
#define HISTORY      16

static char volume_root[300];       /* "/Hard Disk" */
static char home[512];
static const char *prompt_colour = C_BLUE;
static char history[HISTORY][LINE_MAX];
static int history_count;

/* ---- The prompt ---- */

static void show_prompt(void)
{
    char prefix[512];
    gs_get_prefix(prefix, sizeof(prefix));
    usize hl = strlen(home);

    const char *shown = prefix;
    char buf[520];
    if (strcmp(prefix, home) == 0) {
        shown = "Home";
    } else if (strncmp(prefix, home, hl) == 0 && prefix[hl] == '/') {
        strlcpy(buf, "Home", sizeof(buf));
        strlcat(buf, prefix + hl, sizeof(buf));
        shown = buf;
    }
    printf("%s%s " C_WHITE "]" C_RESET " ", prompt_colour, shown);
}

/* ---- Tab completion ----
 *
 * Tab finishes the word you're typing. The first word is a command or
 * program; later words are file names. One match is filled in whole
 * (folders get a /, anything else a space). Several matches fill in what
 * they share; press Tab again to list them all. Names with spaces are
 * quoted for you.
 */

#define MAX_MATCHES 128

static void erase_back(int n);

static char matches[MAX_MATCHES][256];
static bool match_is_folder[MAX_MATCHES];
static int  match_count;

static void add_match(const char *name, bool folder)
{
    for (int i = 0; i < match_count; i++)
        if (strcmp(matches[i], name) == 0)
            return;
    if (match_count == MAX_MATCHES)
        return;
    strlcpy(matches[match_count], name, 256);
    match_is_folder[match_count] = folder;
    match_count++;
}

/* Adds the items in `folder` whose names start with `part`. */
static void match_folder(const char *folder, const char *part, bool programs_only)
{
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd < 0)
        return;
    usize pl = strlen(part);
    struct gs_file_info info;
    while (gs_read_folder(fd, &info) == 1) {
        if ((info.flags & GS_FLAG_INVISIBLE) && part[0] != '.')
            continue;
        if (strncmp(info.name, part, pl) != 0)
            continue;
        bool app = strcmp(info.type, "APP") == 0;
        bool folder_item = (info.flags & GS_FLAG_FOLDER) && !app;
        if (programs_only && !folder_item && !app && strcmp(info.type, "BIN") != 0)
            continue;
        add_match(info.name, folder_item);
    }
    gs_close(fd);
}

static void match_commands(const char *part)
{
    static const char *built_in[] = { "prefix", "home", "logout" };
    usize pl = strlen(part);
    for (int i = 0; i < 3; i++)
        if (strncmp(built_in[i], part, pl) == 0)
            add_match(built_in[i], false);

    static const char *places[] = { "System/Commands", "System", "Apps" };
    for (int i = 0; i < 3; i++) {
        char folder[512];
        path_join(folder, sizeof(folder), volume_root, places[i]);
        int before = match_count;
        match_folder(folder, part, true);
        /* Folders in System are places, not commands. */
        for (int m = before; m < match_count; m++)
            if (match_is_folder[m]) {
                match_count--;
                strlcpy(matches[m], matches[match_count], 256);
                match_is_folder[m] = match_is_folder[match_count];
                m--;
            }
    }
    char own[600];
    path_join(own, sizeof(own), home, "Apps");
    match_folder(own, part, true);
    match_folder(".", part, true);
}

/* Where the word being typed starts, and whether it's the first word. */
static int word_start(const char *line, int len, bool *first)
{
    int start = 0, words = 0;
    char quote = 0;
    bool in_word = false;
    for (int i = 0; i < len; i++) {
        char c = line[i];
        if (!in_word && c != ' ') {
            in_word = true;
            start = i;
            words++;
        }
        if (!in_word)
            continue;
        if (quote) {
            if (c == quote)
                quote = 0;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '\\' && i + 1 < len) {
            i++;
        } else if (c == ' ') {
            in_word = false;
        }
    }
    if (!in_word) {             /* just after a space: a new, empty word */
        start = len;
        words++;
    }
    *first = (words == 1);
    return start;
}

/* The word as typed, without its quotes and backslashes. */
static void unquote(const char *in, int n, char *out, usize size)
{
    usize o = 0;
    char quote = 0;
    for (int i = 0; i < n && o + 1 < size; i++) {
        char c = in[i];
        if (!quote && (c == '"' || c == '\'')) quote = c;
        else if (quote && c == quote) quote = 0;
        else if (!quote && c == '\\' && i + 1 < n) out[o++] = in[++i];
        else out[o++] = c;
    }
    out[o] = '\0';
}

static int common_length(void)
{
    int n = (int)strlen(matches[0]);
    for (int m = 1; m < match_count; m++) {
        int i = 0;
        while (i < n && matches[m][i] == matches[0][i])
            i++;
        n = i;
    }
    return n;
}

static void list_matches(void)
{
    int width = 0;
    for (int m = 0; m < match_count; m++) {
        int w = (int)strlen(matches[m]) + (match_is_folder[m] ? 1 : 0);
        if (w > width)
            width = w;
    }
    width += 2;
    int columns = 78 / width;
    if (columns < 1)
        columns = 1;
    print("\n");
    for (int m = 0; m < match_count; m++) {
        char name[260];
        strlcpy(name, matches[m], sizeof(name));
        if (match_is_folder[m])
            strlcat(name, "/", sizeof(name));
        printf("%s%-*s" C_RESET, match_is_folder[m] ? prompt_colour : "", width, name);
        if (m % columns == columns - 1 || m == match_count - 1)
            print("\n");
    }
}

/* Completes the word at the end of `line`. Returns the new length. */
static int complete(char *line, int len, bool listing)
{
    bool first;
    int ws = word_start(line, len, &first);
    char word[LINE_MAX];
    unquote(line + ws, len - ws, word, sizeof(word));

    /* Split the word into its folder part and the name being typed. */
    char *slash = NULL;
    for (char *p = word; *p; p++)
        if (*p == '/')
            slash = p;
    char folder[LINE_MAX], part[256];
    if (slash) {
        usize fl = (usize)(slash - word) + 1;
        if (fl >= sizeof(folder))
            return len;
        memcpy(folder, word, fl);
        folder[fl] = '\0';
        strlcpy(part, slash + 1, sizeof(part));
    } else {
        folder[0] = '\0';
        strlcpy(part, word, sizeof(part));
    }

    match_count = 0;
    if (first && !slash) {
        match_commands(part);
    } else {
        char look[LINE_MAX];
        strlcpy(look, folder[0] ? folder : ".", sizeof(look));
        if (strcmp(folder, "/") == 0) {         /* the top: disk names */
            if (strncmp(volume_root + 1, part, strlen(part)) == 0)
                add_match(volume_root + 1, true);
            look[0] = '\0';
        }
        if (strcmp(look, "/") != 0 && look[strlen(look) - 1] == '/' && strlen(look) > 1)
            look[strlen(look) - 1] = '\0';
        if (look[0])
            match_folder(look, part, first);
        if (!slash && strncmp("Home", part, strlen(part)) == 0)
            add_match("Home", true);
    }

    if (match_count == 0) {
        print("\a");
        return len;
    }

    int keep = common_length();
    bool done = (match_count == 1);
    if (!done && keep <= (int)strlen(part)) {
        if (listing) {
            list_matches();
            show_prompt();
            gs_write(GS_STDOUT, line, (u64)len);
        } else {
            print("\a");
        }
        return len;
    }

    /* Rebuild the word: folder part plus the completed name. */
    char full[LINE_MAX];
    strlcpy(full, folder, sizeof(full));
    usize fl = strlen(full);
    if (fl + (usize)keep + 1 >= sizeof(full))
        return len;
    memcpy(full + fl, matches[0], (usize)keep);
    full[fl + (usize)keep] = '\0';
    if (done && match_is_folder[0])
        strlcat(full, "/", sizeof(full));

    bool spaces = false;
    for (char *p = full; *p; p++)
        if (*p == ' ' || *p == '"' || *p == '\'')
            spaces = true;

    char out[LINE_MAX + 4];
    usize o = 0;
    if (spaces)
        out[o++] = '"';
    for (char *p = full; *p && o + 3 < sizeof(out); p++) {
        if (spaces && *p == '"')
            out[o++] = '\\';
        out[o++] = *p;
    }
    if (done && !match_is_folder[0]) {
        if (spaces)
            out[o++] = '"';
        out[o++] = ' ';
    }
    out[o] = '\0';

    if (ws + (int)o >= LINE_MAX)
        return len;

    /* Show it: rub out the old word, type the new one. */
    erase_back(len - ws);
    memcpy(line + ws, out, o);
    len = ws + (int)o;
    line[len] = '\0';
    print(line + ws);
    return len;
}

/* ---- Reading a line, with backspace, history and Tab ---- */

static void erase_back(int n)
{
    for (int i = 0; i < n; i++)
        print("\b \b");
}

static int read_line(char *line)
{
    int len = 0, hist = history_count, esc = 0;
    int oldest = history_count > HISTORY ? history_count - HISTORY : 0;
    bool last_was_tab = false;
    line[0] = '\0';

    for (;;) {
        char keys[16];
        i64 got = gs_read(GS_STDIN, keys, sizeof(keys));
        for (i64 k = 0; k < got; k++) {
            char c = keys[k];

            /* Arrow keys arrive as ESC [ A or, from some terminals,
             * ESC O A. Up is A, down is B; others are ignored for now. */
            if (esc == 1) {
                esc = (c == '[' || c == 'O') ? 2 : 0;
                continue;
            }
            if (esc == 2) {
                if (c >= '0' && c <= '9')       /* e.g. ESC [ 3 ~ : wait for the end */
                    continue;
                if (c == ';')
                    continue;
                esc = 0;
                if (c == 'A' || c == 'B') {
                    int want = hist + (c == 'A' ? -1 : 1);
                    if (want < oldest || want > history_count)
                        continue;
                    hist = want;
                    erase_back(len);
                    if (hist == history_count)
                        line[0] = '\0';
                    else
                        strlcpy(line, history[hist % HISTORY], LINE_MAX);
                    len = (int)strlen(line);
                    print(line);
                }
                continue;
            }

            bool tab = false;
            if (c == 27) {
                esc = 1;
            } else if (c == '\t') {
                tab = true;
                len = complete(line, len, last_was_tab);
            } else if (c == '\r' || c == '\n') {
                print("\n");
                line[len] = '\0';
                return len;
            } else if (c == 127 || c == 8) {
                if (len > 0) {
                    len--;
                    line[len] = '\0';
                    erase_back(1);
                }
            } else if (c == 3) {            /* Ctrl-C: start again */
                print("^C\n");
                line[0] = '\0';
                return 0;
            } else if (c >= 32 && len < LINE_MAX - 1) {
                line[len++] = c;
                line[len] = '\0';
                gs_write(GS_STDOUT, &c, 1);
            }
            last_was_tab = tab;
        }
    }
}

static void remember(const char *line)
{
    if (!line[0])
        return;
    if (history_count && strcmp(history[(history_count - 1) % HISTORY], line) == 0)
        return;
    strlcpy(history[history_count % HISTORY], line, LINE_MAX);
    history_count++;
}

/* ---- Splitting a line into words, honouring quotes ---- */

static int split(char *line, char **argv)
{
    int argc = 0;
    char *in = line, *out = line;

    while (*in) {
        while (*in == ' ')
            in++;
        if (!*in || argc == MAX_ARGS)
            break;
        argv[argc++] = out;
        char quote = 0;
        while (*in && (quote || *in != ' ')) {
            if (!quote && (*in == '"' || *in == '\'')) {
                quote = *in++;
            } else if (quote && *in == quote) {
                quote = 0;
                in++;
            } else if (*in == '\\' && in[1]) {
                in++;
                *out++ = *in++;
            } else {
                *out++ = *in++;
            }
        }
        if (*in)
            in++;
        *out++ = '\0';
    }
    return argc;
}

/* ---- Built-in commands ---- */

static void cmd_prefix(int argc, char **argv)
{
    if (argc < 2) {
        char prefix[512];
        gs_get_prefix(prefix, sizeof(prefix));
        printf("%s\n", prefix);
        return;
    }
    int err = gs_set_prefix(argv[1]);
    if (err)
        printf(C_RED "prefix: %s: %s" C_RESET "\n", argv[1], gs_error_text(err));
}

static void cmd_home(void)
{
    gs_set_prefix(home);
}

/* ---- Finding and running programs ---- */

static bool is_program(const char *path)
{
    struct gs_file_info info;
    if (gs_info(path, &info))
        return false;
    return strcmp(info.type, "BIN") == 0 || strcmp(info.type, "APP") == 0;
}

/* Search order: the current folder, then System/Commands, System, Apps
 * (for everyone), and last your own Home/Apps, so a personal app can't
 * stand in for a system command. */
static bool find_program(const char *name, char *path, usize size)
{
    if (strchr(name, '/') || strncmp(name, "Home", 4) == 0) {
        strlcpy(path, name, size);
        return is_program(path);
    }

    static const char *places[] = { "", "System/Commands", "System", "Apps", "" };
    for (int i = 0; i < 5; i++) {
        char folder[512];
        if (i == 0)
            gs_get_prefix(folder, sizeof(folder));
        else if (i == 4)
            path_join(folder, sizeof(folder), home, "Apps");
        else
            path_join(folder, sizeof(folder), volume_root, places[i]);
        path_join(path, size, folder, name);
        if (is_program(path))
            return true;
    }

    /* The three-letter rule: "cat" for catalog, "cop" for copy... */
    if (strlen(name) == 3) {
        char folder[512];
        path_join(folder, sizeof(folder), volume_root, "System/Commands");
        int fd = gs_open(folder, GS_OPEN_READ, NULL);
        if (fd >= 0) {
            struct gs_file_info info;
            bool found = false;
            while (gs_read_folder(fd, &info) == 1) {
                if (strncmp(info.name, name, 3) == 0 &&
                    (strcmp(info.type, "BIN") == 0 || strcmp(info.type, "APP") == 0)) {
                    path_join(path, size, folder, info.name);
                    found = true;
                    break;
                }
            }
            gs_close(fd);
            return found;
        }
    }
    return false;
}

static void run(int argc, char **argv)
{
    const char *name = argv[0];

    /* The only built-ins: they change the shell itself. */
    if (strcmp(name, "logout") == 0 || strcmp(name, "log") == 0)
        gs_exit(0);
    if (strcmp(name, "prefix") == 0 || strcmp(name, "pre") == 0) {
        cmd_prefix(argc, argv);
        return;
    }
    if (strcmp(name, "home") == 0 || strcmp(name, "hom") == 0) {
        cmd_home();
        return;
    }

    char path[512];
    if (!find_program(name, path, sizeof(path))) {
        printf(C_RED "There's no command or program called \"%s\"." C_RESET
               " Type " C_WHITE "help" C_RESET " for a list.\n", name);
        return;
    }

    int id = gs_spawn(path, argc, argv);
    if (id < 0) {
        printf(C_RED "%s: %s" C_RESET "\n", name, gs_error_text(id));
        return;
    }
    gs_wait(id);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    struct gs_volume_info vol;
    gs_volume(&vol);
    volume_root[0] = '/';
    strlcpy(volume_root + 1, vol.name, sizeof(volume_root) - 1);
    gs_get_home(home, sizeof(home));
    struct gs_user_info me;
    if (gs_get_user(&me) == GS_OK && me.colour < 6)
        prompt_colour = gs_colours[me.colour];

    printf("\n  Type " C_WHITE "help" C_RESET " for a list of commands.\n\n");

    char line[LINE_MAX], *args[MAX_ARGS];
    for (;;) {
        show_prompt();
        if (read_line(line) == 0)
            continue;
        remember(line);
        int n = split(line, args);
        if (n)
            run(n, args);
    }
}
