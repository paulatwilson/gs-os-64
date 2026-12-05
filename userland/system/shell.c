/* The GS/OS 64 shell.
 *
 * ProDOS-style, modernised:
 *   - The prompt shows where you are in colour, then a white ]
 *   - Names can have spaces: put them in quotes, "Old Ideas"
 *   - Every command is a separate program, except the four that change
 *     the shell itself: prefix and home (its folder), exit and logout
 *   - You can have several shells at once (newshell, Ctrl-E). exit
 *     closes this one; logout ends the whole session. When more than
 *     one is open, the prompt starts with the shell's number
 *   - Every command also answers to its first three letters
 *   - "shell -script FILE" runs a script instead (that's how exec works)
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
    /* With more than one shell open, say which one this is. */
    int s = gs_console(GS_CONSOLE_STATUS, 0);
    int open = 0;
    for (int i = 1; i < GS_CONSOLES; i++)
        open += (GS_CONSOLE_OPEN(s) >> i) & 1;
    if (s >= 0 && open > 1)
        printf(C_GREY "%d " C_RESET, GS_CONSOLE_MINE(s));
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

/* What a completion may offer. */
enum { MATCH_ANY, MATCH_PROGRAMS, MATCH_FOLDERS };

/* Adds the items in `folder` whose names start with `part`.
 * MATCH_PROGRAMS keeps programs and folders (to reach programs inside);
 * MATCH_FOLDERS keeps only folders, for prefix. */
static void match_folder(const char *folder, const char *part, int kind)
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
        if (kind == MATCH_PROGRAMS && !folder_item && !app && strcmp(info.type, "BIN") != 0)
            continue;
        if (kind == MATCH_FOLDERS && !folder_item)
            continue;
        add_match(info.name, folder_item);
    }
    gs_close(fd);
}

static void match_commands(const char *part)
{
    static const char *built_in[] = { "prefix", "home", "exit", "logout" };
    usize pl = strlen(part);
    for (int i = 0; i < 4; i++)
        if (strncmp(built_in[i], part, pl) == 0)
            add_match(built_in[i], false);

    static const char *places[] = { "System/Commands", "System", "Apps" };
    for (int i = 0; i < 3; i++) {
        char folder[512];
        path_join(folder, sizeof(folder), volume_root, places[i]);
        int before = match_count;
        match_folder(folder, part, MATCH_PROGRAMS);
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
    match_folder(own, part, MATCH_PROGRAMS);
    match_folder(".", part, MATCH_PROGRAMS);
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
        /* prefix only goes into folders, so only offer folders. */
        char cmd[16];
        int c = 0, i = 0;
        while (i < len && line[i] == ' ')
            i++;
        while (i < len && line[i] != ' ' && c < (int)sizeof(cmd) - 1)
            cmd[c++] = line[i++];
        cmd[c] = '\0';
        bool folders_only = !first && (strcmp(cmd, "prefix") == 0 || strcmp(cmd, "pre") == 0);
        if (look[0])
            match_folder(look, part, first ? MATCH_PROGRAMS : folders_only ? MATCH_FOLDERS : MATCH_ANY);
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
    int len = 0, hist = history_count;
    int oldest = history_count > HISTORY ? history_count - HISTORY : 0;
    bool last_was_tab = false;
    line[0] = '\0';

    for (;;) {
        /* gs_get_key turns arrow keys and the like (which arrive as
         * several characters, ESC [ A and so on) into one GS_KEY_ value. */
        int c = gs_get_key(GS_FOREVER);
        if (c <= 0)
            continue;                   /* a key we don't know */

        bool tab = false;
        if (c == GS_KEY_UP || c == GS_KEY_DOWN) {
            int want = hist + (c == GS_KEY_UP ? -1 : 1);
            if (want >= oldest && want <= history_count) {
                hist = want;
                erase_back(len);
                if (hist == history_count)
                    line[0] = '\0';
                else
                    strlcpy(line, history[hist % HISTORY], LINE_MAX);
                len = (int)strlen(line);
                print(line);
            }
        } else if (c == GS_KEY_TAB) {
            tab = true;
            len = complete(line, len, last_was_tab);
        } else if (c == GS_KEY_RETURN) {
            print("\n");
            line[len] = '\0';
            return len;
        } else if (c == GS_KEY_BACKSPACE) {
            if (len > 0) {
                len--;
                line[len] = '\0';
                erase_back(1);
            }
        } else if (c == 3) {            /* Ctrl-C: start again */
            print("^C\n");
            line[0] = '\0';
            return 0;
        } else if (c >= 32 && c < 256 && len < LINE_MAX - 1) {
            char ch = (char)c;
            line[len++] = ch;
            line[len] = '\0';
            gs_write(GS_STDOUT, &ch, 1);
        }
        /* Other special keys (Left, Right, Esc...) are ignored for now. */
        last_was_tab = tab;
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

static int cmd_prefix(int argc, char **argv)
{
    if (argc < 2) {
        char prefix[512];
        gs_get_prefix(prefix, sizeof(prefix));
        printf("%s\n", prefix);
        return 0;
    }
    int err = gs_set_prefix(argv[1]);
    if (err)
        printf(C_RED "prefix: %s: %s" C_RESET "\n", argv[1], gs_error_text(err));
    return err ? 1 : 0;
}

static int cmd_home(void)
{
    return gs_set_prefix(home) ? 1 : 0;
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

static bool scripted;            /* running a script for exec, not the keyboard */

/* Runs one command line. Returns 0 if it worked, otherwise the
 * program's exit code (or 1), so a script can stop at a failure. */
static int run(int argc, char **argv)
{
    const char *name = argv[0];

    /* The only built-ins: they change the shell itself. */
    if (strcmp(name, "logout") == 0 || strcmp(name, "log") == 0) {
        if (scripted) {
            printf(C_RED "logout can't be used in a script" C_RESET "\n");
            return 1;
        }
        gs_exit(GS_EXIT_LOGOUT);              /* login ends the whole session */
    }
    if (strcmp(name, "exit") == 0)
        gs_exit(0);                           /* just this shell (or script) */
    if (strcmp(name, "prefix") == 0 || strcmp(name, "pre") == 0)
        return cmd_prefix(argc, argv);
    if (strcmp(name, "home") == 0 || strcmp(name, "hom") == 0)
        return cmd_home();

    char path[512];
    if (!find_program(name, path, sizeof(path))) {
        printf(C_RED "There's no command or program called \"%s\"." C_RESET
               " Type " C_WHITE "help" C_RESET " for a list.\n", name);
        return 1;
    }

    int id = gs_spawn(path, argc, argv);
    if (id < 0) {
        printf(C_RED "%s: %s" C_RESET "\n", name, gs_error_text(id));
        return 1;
    }
    return gs_wait(id);
}

/* ---- Scripts (for exec) ----
 *
 * "shell -script FILE" runs FILE a line at a time, as if each were typed,
 * then ends. Blank lines and lines starting with # are skipped. Each line
 * is shown in grey as it runs. The first line that fails stops the
 * script, and the shell ends with that line's code. */

#define SCRIPT_MAX (64 * 1024)
static char script[SCRIPT_MAX + 1];

static int run_script(const char *file)
{
    scripted = true;
    struct gs_file_info info;
    int err = gs_info(file, &info);
    if (!err && (info.flags & GS_FLAG_FOLDER))
        err = GS_ERR_IS_FOLDER;
    if (!err && info.size > SCRIPT_MAX)
        err = GS_ERR_TOO_BIG;
    int fd = err ? err : gs_open(file, GS_OPEN_READ, NULL);
    if (fd < 0) {
        printf(C_RED "exec: %s: %s" C_RESET "\n", file, gs_error_text(fd));
        return 1;
    }
    i64 got = gs_read(fd, script, SCRIPT_MAX);
    gs_close(fd);
    if (got < 0) {
        printf(C_RED "exec: %s: %s" C_RESET "\n", file, gs_error_text((int)got));
        return 1;
    }
    script[got] = '\0';

    char line[LINE_MAX], *args[MAX_ARGS];
    int number = 0;
    for (char *p = script; *p;) {
        char *end = p;
        while (*end && *end != '\n')
            end++;
        number++;
        usize len = (usize)(end - p);
        if (len && p[len - 1] == '\r')       /* files written on Windows */
            len--;
        if (len >= LINE_MAX)
            len = LINE_MAX - 1;
        memcpy(line, p, len);
        line[len] = '\0';
        p = *end ? end + 1 : end;

        char *start = line;
        while (*start == ' ' || *start == '\t')
            start++;
        if (*start == '\0' || *start == '#')
            continue;

        printf(C_GREY "] %s" C_RESET "\n", start);
        int n = split(start, args);
        if (!n)
            continue;
        int code = run(n, args);
        if (code) {
            printf(C_RED "exec: stopped at line %d of %s" C_RESET "\n", number, file);
            return code;
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    struct gs_volume_info vol;
    gs_volume(&vol);
    volume_root[0] = '/';
    strlcpy(volume_root + 1, vol.name, sizeof(volume_root) - 1);
    gs_get_home(home, sizeof(home));
    struct gs_user_info me;
    if (gs_get_user(&me) == GS_OK && me.colour < 6)
        prompt_colour = gs_colours[me.colour];

    if (argc == 3 && strcmp(argv[1], "-script") == 0)
        return run_script(argv[2]);

    int s = gs_console(GS_CONSOLE_STATUS, 0);
    if (s >= 0 && GS_CONSOLE_MINE(s) > 0 && (GS_CONSOLE_OPEN(s) & ~3))
        printf("\n  " C_WHITE "Shell %d." C_RESET, GS_CONSOLE_MINE(s));
    else
        print("\n ");
    printf(" Type " C_WHITE "help" C_RESET " for a list of commands.\n\n");

    char line[LINE_MAX], *args[MAX_ARGS];
    for (;;) {
        show_prompt();
        if (read_line(line) == 0)
            continue;
        remember(line);
        int n = split(line, args);
        if (n)
            run(n, args);          /* at the prompt, a failure just shows */
    }
}
