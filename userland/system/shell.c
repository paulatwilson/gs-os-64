/* The GS/OS 64 shell.
 *
 * ProDOS-style, modernised:
 *   - The prompt shows where you are in colour, then a white ]. The
 *     colour is yours, from System Settings, read at each prompt so a
 *     change shows straight away
 *   - Names can have spaces: put them in quotes, "Old Ideas"
 *   - Every command is a separate program, except the four that change
 *     the shell itself: prefix and home (its folder), exit and logout
 *   - You can have several shells at once (newshell, Ctrl-E). exit
 *     closes this one; logout ends the whole session. When more than
 *     one is open, the prompt starts with the shell's number
 *   - Commands and apps are found by name in the name lists (System/Names
 *     and your Home/Settings/Names), aliases too; the current folder last
 *   - "shell -script FILE" runs a script instead (that's how exec works)
 *   - Up and down arrows bring back earlier lines
 *   - Tab finishes command and file names
 *   - Before running a command, it brings the name lists up to date if a
 *     folder of commands or apps has changed (System/nameupdate does the
 *     system's), and asks any "use mine" question (docs/names-spec.md)
 *   - "shell -since TIME": login starts your first shell this way, with
 *     your last login time, for the note about new name clashes
 *   - With admin on (addo, docs/addo-spec.md) the prompt and the cursor
 *     turn gold, with the admin icon just before the ]
 */

#include "gs.h"
#include "names.h"
#include "runlist.h"
#include "settings.h"

#define LINE_MAX     512
#define MAX_ARGS     32
#define HISTORY      100          /* kept, in the shell and in Shell History */

static char volume_root[300];       /* "/Main Drive" */
static char home[512];
static const char *prompt_colour = C_BLUE;
static int login_colour = 5;        /* from login, if your settings say none */
static bool admin_on;               /* started by addo: the gold prompt */

/* The admin prompt's gold (256 colours: 178), and the cursor's. */
#define C_GOLD       "\x1b[38;5;178m"
#define CURSOR_GOLD  "\x1b]12;#d7af00\x1b\\"
#define CURSOR_BACK  "\x1b]112\x1b\\"
static char history[HISTORY][LINE_MAX];
static int history_count;

/* ---- The prompt ---- */

static int screen_cols = 80;     /* the screen's width, asked at each prompt */
static int prompt_width;         /* how many columns the prompt takes */

/* How many columns the first n bytes of s take on screen. A letter like
 * e-acute is several bytes (UTF-8): only its first byte counts. */
static bool follow_on(char c) { return ((u8)c & 0xC0) == 0x80; }

static int text_width(const char *s, int n)
{
    int w = 0;
    for (int i = 0; i < n; i++)
        if (!follow_on(s[i]))
            w++;
    return w;
}

/* After writing up to the very last column of a row, a terminal leaves
 * the cursor sitting on that last column until the next character comes.
 * If the text ended there (`column` is a multiple of the width), step
 * onto the next row now, so the cursor is where we think it is. */
static void settle(int column)
{
    if (column > 0 && column % screen_cols == 0)
        print(" \r");
}

/* Your CLI colour, from your own System Settings (settings.h). */
static void read_colour(void)
{
    gs_settings *s = gs_settings_open(GS_SYSTEM_SETTINGS);
    prompt_colour = gs_colours[gs_settings_colour(s, GS_SET_COLOUR, login_colour)];
    gs_settings_close(s);
}

static void show_prompt(void)
{
    read_colour();
    int rows;
    gs_screen_size(&rows, &screen_cols);
    if (screen_cols < 2)
        screen_cols = 80;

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
    prompt_width = text_width(shown, (int)strlen(shown)) + 3;      /* "shown ] " */
    if (s >= 0 && open > 1) {
        printf(C_GREY "%d " C_RESET, GS_CONSOLE_MINE(s));
        prompt_width += 2;
    }
    if (admin_on) {
        /* Gold, with the admin icon in the two cells before the ]: GS/Term
         * draws it (as for cat's icons); elsewhere they're just spaces. */
        printf(C_GOLD "%s\x1b]6464;icon;App;%s/System/Icons/Admin\x1b\\  ]" C_RESET " "
               CURSOR_GOLD, shown, volume_root);
        prompt_width += 1;             /* "shown" + icon + "] " */
    } else {
        /* The usual cursor, even if an admin shell was stopped mid-prompt. */
        printf("%s%s " C_WHITE "]" C_RESET " " CURSOR_BACK, prompt_colour, shown);
    }
    settle(prompt_width);
}

/* ---- Tab completion ----
 *
 * Tab finishes the word you're typing. The first word is a command or
 * program; later words are file names. One match is filled in whole
 * (folders get a /, anything else a space). Several matches fill in what
 * they share; press Tab again to list them all. Names with spaces are
 * quoted for you.
 */

#define MAX_MATCHES 256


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
        if (kind == MATCH_PROGRAMS && !folder_item && !app && strcmp(info.type, "BIN") != 0 &&
            strcmp(info.type, "EXEC") != 0)
            continue;
        if (kind == MATCH_FOLDERS && !folder_item)
            continue;
        add_match(info.name, folder_item);
    }
    gs_close(fd);
}

static void refresh_names(void);
static void list_trouble(const struct gs_names_trouble *t);

struct name_part { const char *part; usize len; };

static void match_name(void *ctx, const char *name)
{
    struct name_part *p = ctx;
    if (strncmp(name, p->part, p->len) == 0)
        add_match(name, false);
}

/* The first word: the built-ins, every name in the lists, then
 * programs in the current folder. */
static void match_commands(const char *part)
{
    static const char *built_in[] = { "prefix", "home", "exit", "logout" };
    usize pl = strlen(part);
    for (int i = 0; i < 4; i++)
        if (strncmp(built_in[i], part, pl) == 0)
            add_match(built_in[i], false);

    refresh_names();
    struct name_part p = { part, pl };
    struct gs_names_trouble t;
    gs_names_each(match_name, &p, &t);
    list_trouble(&t);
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
    int columns = (screen_cols - 2) / width;
    if (columns < 1)
        columns = 1;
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

/* The words before `end`, unquoted (only the first few, each cut short). */
static int words_before(const char *line, int end, char words[][24], int max)
{
    int count = 0, i = 0;
    while (i < end && count < max) {
        while (i < end && line[i] == ' ')
            i++;
        if (i >= end)
            break;
        int start = i;
        char quote = 0;
        for (; i < end; i++) {
            char c = line[i];
            if (quote) {
                if (c == quote)
                    quote = 0;
            } else if (c == '"' || c == '\'') {
                quote = c;
            } else if (c == '\\' && i + 1 < end) {
                i++;
            } else if (c == ' ') {
                break;
            }
        }
        unquote(line + start, i - start, words[count++], 24);
    }
    return count;
}

/* After "access <app> run people" or "run groups", Tab offers people or
 * groups (see runlist.h), so names are hard to get wrong. 1 people,
 * 2 groups, 0 neither. */
static int run_list_word(const char *line, int ws)
{
    char w[4][24];
    if (words_before(line, ws, w, 4) < 4)
        return 0;
    if (strcmp(w[0], "access") != 0 && strcmp(w[0], "acc") != 0)
        return 0;
    if (strcmp(w[2], "run") != 0)
        return 0;
    return strcmp(w[3], "people") == 0 ? 1 : strcmp(w[3], "groups") == 0 ? 2 : 0;
}

static void match_person(void *ctx, const char *name)
{
    const char *part = ctx;
    if (strncmp(name, part, strlen(part)) == 0)
        add_match(name, false);
}

/* Completes the word at the end of `line`. Returns the new length.
 * Draws nothing (but may beep): the caller shows the changed line, and
 * if `*list` comes back true, lists the choices with list_matches. */
static int complete(char *line, int len, bool listing, bool *list)
{
    *list = false;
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
    int run_list = first ? 0 : run_list_word(line, ws);
    if (run_list) {
        /* "+sam": the + or - stays in front, like a folder part. */
        folder[0] = '\0';
        if (word[0] == '+' || word[0] == '-') {
            folder[0] = word[0];
            folder[1] = '\0';
        }
        strlcpy(part, word + strlen(folder), sizeof(part));
        if (run_list == 1) {
            gs_run_people_each(match_person, part);
        } else {
            for (int g = 0; g < GS_RUN_GROUP_COUNT; g++)
                if (strncmp(gs_run_group_names[g], part, strlen(part)) == 0)
                    add_match(gs_run_group_names[g], false);
        }
    } else if (first && !slash) {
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
            *list = true;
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

    memcpy(line + ws, out, o);
    len = ws + (int)o;
    line[len] = '\0';
    return len;
}

/* ---- Reading a line, with backspace, history and Tab ----
 *
 * A long line wraps onto the rows below, so positions on screen are
 * counted in columns from the start of the prompt: column n is on row
 * n / screen_cols (counting from the prompt's row) at n % screen_cols
 * across. Moving the cursor between two positions may mean going up or
 * down rows, not just left and right.
 *
 * `shown` is what's on screen now. After each key, update() compares
 * the new line with it and redraws only from the first difference. */

static char shown[LINE_MAX];
static int  shown_len, shown_cur;

static int column_of(const char *line, int i) { return prompt_width + text_width(line, i); }

static void move_cursor(int from, int to)
{
    int up = from / screen_cols - to / screen_cols;
    int across = to % screen_cols - from % screen_cols;
    if (up > 0)      printf("\x1b[%dA", up);
    else if (up < 0) printf("\x1b[%dB", -up);
    if (across > 0)      printf("\x1b[%dC", across);
    else if (across < 0) printf("\x1b[%dD", -across);
}

/* Shows `line` with the cursor before byte `cur`. */
static void update(const char *line, int len, int cur)
{
    int from = column_of(shown, shown_cur);
    int d = 0;
    while (d < len && d < shown_len && line[d] == shown[d])
        d++;
    while (d > 0 && follow_on(line[d]))      /* start of a whole letter */
        d--;
    if (d < len || d < shown_len) {
        move_cursor(from, column_of(line, d));
        gs_write(GS_STDOUT, line + d, (u64)(len - d));
        from = column_of(line, len);
        if (len > d)
            settle(from);
        print("\x1b[J");                     /* clear old text after it */
    }
    move_cursor(from, column_of(line, cur));
    memcpy(shown, line, (usize)len);
    shown_len = len;
    shown_cur = cur;
}

/* Moves to the end of the line and onto a fresh row. */
static void finish_line(const char *line, int len, const char *after)
{
    update(line, len, len);
    print(after);
    if (column_of(line, len) % screen_cols != 0 || after[0])
        print("\n");                         /* else settle already did it */
}

/* True if the letter just before `cur` is still waiting for more of its
 * bytes (a UTF-8 letter is typed as 2 to 4 bytes in a quick burst). */
static bool letter_unfinished(const char *line, int cur)
{
    int start = cur;
    while (start > 0 && follow_on(line[start - 1]))
        start--;
    if (start == 0)
        return false;
    u8 lead = (u8)line[--start];
    int need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
    return cur - start < need;
}

/* Ctrl-minus: the history pop-up (System/history). It posts the chosen
 * command to a box of ours, in pieces ('+' more, '.' the last); Esc
 * posts nothing. True with the command in `out`. */
static bool pick_history(char *out)
{
    struct gs_user_info me;
    if (gs_get_user(&me) != GS_OK)
        return false;
    char name[40], path[400];
    snprintf(name, sizeof(name), "shell history %d", me.task);
    int box = gs_box_open(name, GS_POST_SAME_USER);
    if (box < 0)
        return false;
    snprintf(path, sizeof(path), "%s/System/history", volume_root);
    char *args[] = { "history", name, NULL };
    int id = gs_spawn(path, 2, args);
    bool got = false;
    if (id >= 0) {
        gs_wait(id);
        usize len = 0;
        struct gs_message m;
        while (gs_box_collect(box, &m, 0) > 0 && m.length >= 1) {
            usize n = m.length - 1;
            if (len + n >= LINE_MAX)
                n = LINE_MAX - 1 - len;
            memcpy(out + len, m.data + 1, n);
            len += n;
            if (m.data[0] == '.') {
                got = true;
                break;
            }
        }
        out[len] = '\0';
    }
    gs_box_close(box);
    return got && out[0];
}

static int read_line(char *line)
{
    int len = 0, cur = 0, hist = history_count;
    int oldest = history_count > HISTORY ? history_count - HISTORY : 0;
    bool last_was_tab = false;
    line[0] = '\0';
    shown_len = shown_cur = 0;

    for (;;) {
        /* gs_get_key turns arrow keys and the like (which arrive as
         * several characters, ESC [ A and so on) into one GS_KEY_ value. */
        int c = gs_get_key(GS_FOREVER);
        if (c <= 0)
            continue;                   /* a key we don't know */
        c = GS_KEY_BASE(c);             /* Shift-Left moves like Left, and so on */

        bool tab = false;
        if (c == GS_KEY_UP || c == GS_KEY_DOWN) {
            int want = hist + (c == GS_KEY_UP ? -1 : 1);
            if (want >= oldest && want <= history_count) {
                hist = want;
                if (hist == history_count)
                    line[0] = '\0';
                else
                    strlcpy(line, history[hist % HISTORY], LINE_MAX);
                len = cur = (int)strlen(line);
            }
        } else if (c == GS_KEY_LEFT) {
            while (cur > 0 && follow_on(line[--cur]))
                ;
        } else if (c == GS_KEY_RIGHT) {
            if (cur < len)
                while (++cur < len && follow_on(line[cur]))
                    ;
        } else if (c == GS_KEY_HOME) {
            cur = 0;
        } else if (c == GS_KEY_END) {
            cur = len;
        } else if (c == GS_KEY_TAB) {
            /* Complete the word before the cursor; keep what's after it. */
            tab = true;
            char rest[LINE_MAX];
            strlcpy(rest, line + cur, sizeof(rest));
            int rest_len = len - cur;
            line[cur] = '\0';
            bool list;
            int head = complete(line, cur, last_was_tab, &list);
            if (head + rest_len >= LINE_MAX)
                head = cur;             /* no room: leave the word as it was */
            line[head] = '\0';
            strlcat(line, rest, LINE_MAX);
            cur = head;
            len = head + rest_len;
            if (list) {
                finish_line(line, len, "");
                list_matches();
                show_prompt();
                shown_len = shown_cur = 0;   /* draw the line again below */
            }
        } else if (c == GS_KEY_RETURN) {
            finish_line(line, len, "");
            line[len] = '\0';
            return len;
        } else if (c == GS_KEY_BACKSPACE) {
            if (cur > 0) {
                int start = cur;
                while (start > 0 && follow_on(line[--start]))
                    ;
                memmove(line + start, line + cur, (usize)(len - cur + 1));
                len -= cur - start;
                cur = start;
            }
        } else if (c == GS_KEY_DELETE) {
            if (cur < len) {
                int end = cur + 1;
                while (end < len && follow_on(line[end]))
                    end++;
                memmove(line + cur, line + end, (usize)(len - end + 1));
                len -= end - cur;
            }
        } else if (c == 0x1f) {         /* Ctrl-minus: pick from the history */
            char picked[LINE_MAX];
            if (pick_history(picked)) {
                strlcpy(line, picked, LINE_MAX);
                len = cur = (int)strlen(line);
                hist = history_count;
            }
        } else if (c == 3) {            /* Ctrl-C: start again */
            finish_line(line, len, "^C");
            line[0] = '\0';
            return 0;
        } else if (c >= 32 && c < 256 && len < LINE_MAX - 1) {
            memmove(line + cur + 1, line + cur, (usize)(len - cur + 1));
            line[cur++] = (char)c;
            len++;
        }
        /* Other special keys (Esc, Page Up...) are ignored. */
        last_was_tab = tab;
        if (!letter_unfinished(line, cur))
            update(line, len, cur);
    }
}

/* ---- History, kept between shells ----
 * Home/Settings/Shell History, hidden, yours only: one command a line,
 * the last HISTORY of them, oldest first. Like bash's .bash_history, with
 * its usual fixes on: written after every command (a crash loses
 * nothing), added to rather than overwritten (every shell's commands
 * go in), and read when a shell starts, so Up works at once. A line
 * starting with a space isn't kept at all (bash's ignorespace), nor the
 * same command twice in a row. An admin shell (addo) reads it but
 * doesn't write it: the file must stay the person's own. */

static void history_path(char *path, usize size)
{
    snprintf(path, size, "%s/Settings/Shell History", home);
}

static void add_line(char lines[HISTORY][LINE_MAX], int *count, const char *line)
{
    if (*count && strcmp(lines[(*count - 1) % HISTORY], line) == 0)
        return;
    strlcpy(lines[*count % HISTORY], line, LINE_MAX);
    (*count)++;
}

/* Reads the file into `lines` (oldest first), as remember adds them. */
static void read_history(char lines[HISTORY][LINE_MAX], int *count)
{
    *count = 0;
    char path[600];
    history_path(path, sizeof(path));
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return;
    static char buf[HISTORY * LINE_MAX];
    i64 n = gs_read(fd, buf, sizeof(buf) - 1);
    gs_close(fd);
    if (n <= 0)
        return;
    buf[n] = '\0';
    for (char *at = buf; *at; ) {
        char *end = strchr(at, '\n');
        if (end)
            *end = '\0';
        if (*at)
            add_line(lines, count, at);
        if (!end)
            break;
        at = end + 1;
    }
}

static void load_history(void)
{
    read_history(history, &history_count);
}

/* Adds the line to the file as it is now (other shells may have added
 * theirs), keeping the last HISTORY. */
static void save_history(const char *line)
{
    if (!home[0] || admin_on)
        return;
    static char lines[HISTORY][LINE_MAX];
    int count;
    read_history(lines, &count);
    add_line(lines, &count, line);

    char path[600], folder[600];
    snprintf(folder, sizeof(folder), "%s/Settings", home);
    gs_create_folder(folder);                     /* there already, as a rule */
    history_path(path, sizeof(path));
    bool made = gs_create(path, "TXT") == GS_OK;
    int fd = gs_open(path, GS_OPEN_WRITE, "TXT");
    if (fd < 0)
        return;
    int first = count > HISTORY ? count - HISTORY : 0;
    for (int i = first; i < count; i++) {
        const char *l = lines[i % HISTORY];
        gs_write(fd, l, strlen(l));
        gs_write(fd, "\n", 1);
    }
    gs_close(fd);
    if (made) {
        gs_set_access(path, GS_ACCESS(GS_PERM_READ | GS_PERM_UPDATE | GS_PERM_DELETE, 0, 0));
        gs_set_hidden(path, true);
    }
}

static void remember(const char *line)
{
    if (!line[0] || line[0] == ' ')
        return;                       /* a leading space: not kept */
    add_line(history, &history_count, line);
    save_history(line);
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

/* What can be run by typing its name: programs (BIN), application
 * packages (APP) and scripts (EXEC). SYS programs are part of the system:
 * the system starts them, never the prompt, so they're only noted. */
static bool runnable_type(const char *type)
{
    return strcmp(type, "BIN") == 0 || strcmp(type, "APP") == 0 || strcmp(type, "EXEC") == 0;
}

static bool found_system_part;   /* the name was a SYS program */

static bool is_program(const char *path)
{
    struct gs_file_info info;
    if (gs_info(path, &info))
        return false;
    if (strcmp(info.type, "SYS") == 0)
        found_system_part = true;
    return runnable_type(info.type);
}

/* Say once (until it's fixed) that a list couldn't be read, so its
 * folders are being looked in instead. */
static void list_trouble(const struct gs_names_trouble *t)
{
    static int said_system, said_home;
    if (t->system_err && t->system_err != said_system)
        printf(C_GREY "  [names] can't read System/Names: %s. Looking in the folders "
               "instead." C_RESET "\n", gs_error_text(t->system_err));
    if (t->home_err && t->home_err != said_home)
        printf(C_GREY "  [names] can't read your list of names: %s. Looking in Home/Apps "
               "instead." C_RESET "\n", gs_error_text(t->home_err));
    said_system = t->system_err;
    said_home = t->home_err;
}

/* Search order (docs/names-spec.md): the name lists, which hold
 * System/Commands, then System/Utilities, then /Apps, then your Home/Apps (with your "use mine"
 * answers), and the current folder last, so a file there can't stand in
 * for a real command. A name with a / is run from that path. */
static bool find_program(const char *name, char *path, usize size)
{
    found_system_part = false;
    if (strchr(name, '/') || strncmp(name, "Home", 4) == 0) {
        strlcpy(path, name, size);
        return is_program(path);
    }

    struct gs_names_trouble t;
    int err = gs_names_find(name, path, size, &t);
    list_trouble(&t);
    if (err == GS_OK)
        return true;

    char folder[512];
    gs_get_prefix(folder, sizeof(folder));
    path_join(path, size, folder, name);
    if (is_program(path))
        return true;

    /* Only so the message can say it's part of the system. */
    char sys[512];
    path_join(folder, sizeof(folder), volume_root, "System");
    path_join(sys, sizeof(sys), folder, name);
    is_program(sys);
    return false;
}

static bool scripted;            /* running a script for exec, not the keyboard */

static const char *leaf(const char *path)
{
    const char *last = path;
    for (const char *p = path; *p; p++)
        if (*p == '/')
            last = p + 1;
    return last;
}

/* "Use mine?": your app wants a name an /Apps package has. Asked once;
 * the answer (No by default) is saved in your list. A script has no one
 * to answer, so it isn't asked there: No for now, and asked at the
 * prompt later (Paul's choice). Ctrl-C leaves it to ask again. */
static void ask_use_mine(void)
{
    if (scripted)
        return;
    struct gs_names_question *q;
    usize n;
    if (gs_names_questions(&q, &n) != GS_OK)
        return;
    for (usize i = 0; i < n; i++) {
        printf(C_YELLOW "Warning:" C_RESET " your app \"%s\" wants the name %s,\n"
               "which \"%s\" in /Apps already uses for everyone.\n"
               "Use yours for %s instead? (y/N) ",
               leaf(q[i].mine), q[i].name, leaf(q[i].theirs), q[i].name);
        char answer[8];
        if (gs_read_line(answer, sizeof(answer), false) < 0)
            break;
        bool yes = answer[0] == 'y' || answer[0] == 'Y';
        int err = gs_names_answer(q[i].name, yes);
        if (err)
            printf(C_RED "  Couldn't save your answer: %s" C_RESET "\n", gs_error_text(err));
    }
    free(q);
}

/* If System/Commands or /Apps changed since System/Names was saved, start
 * System/nameupdate and wait for it. It runs as the system, so any user can.
 * Then your own list, if Home/Apps or System/Names changed since it was
 * saved: the shell can write your home, so it does that itself. A few
 * folder dates are read; nothing happens if the lists are fresh. */
static void refresh_home(void)
{
    static int said;
    if (!gs_names_home_stale())
        return;
    int err = gs_names_update_home(NULL, NULL);
    if (err && err != said)
        printf(C_GREY "  [names] couldn't update your list of names: %s" C_RESET "\n",
               gs_error_text(err));
    said = err;
}

static void run_nameupdate(void)
{
    char names[400];
    path_join(names, sizeof(names), volume_root, "System/nameupdate");
    char *args[1] = { "nameupdate" };
    int id = gs_spawn(names, 1, args);
    if (id < 0)
        printf(C_GREY "  [names] couldn't start nameupdate: %s" C_RESET "\n",
               gs_error_text(id));
    else
        gs_wait(id);
}

static void refresh_names(void)
{
    if (gs_names_system_stale())
        run_nameupdate();
    refresh_home();
}

/* The login note (docs/names-spec.md, "Telling people about clashes"):
 * clashes found since your last login, in System/Commands and /Apps for
 * admins, in your Home/Apps for everyone. nameupdate is run and waited
 * for first, even if the list looks up to date: it claims the list, so
 * it waits for the startup check (nameupdate -full) to finish, then has
 * nothing to do. Then your own list is brought up to date. */
static void login_note(u64 since, bool admin)
{
    run_nameupdate();
    refresh_home();
    struct gs_names_clash *c;
    usize n;
    struct gs_names_trouble t;
    if (gs_names_clashes(&c, &n, &t) != GS_OK)
        return;
    list_trouble(&t);
    int count[4] = { 0, 0, 0, 0 };
    for (usize i = 0; i < n; i++)
        if (c[i].found > since && (admin || c[i].place == GSNAMES_HOME_APPS))
            count[c[i].place]++;
    free(c);
    static const char *where[4] = { "System/Commands", "System/Utilities", "/Apps",
                                    "your Home/Apps" };
    bool said = false;
    for (int p = 0; p < 4; p++) {
        if (!count[p])
            continue;
        printf("  " C_YELLOW "%d new name clash%s in %s." C_RESET " Type " C_WHITE "names"
               C_RESET " to see %s.\n", count[p], count[p] == 1 ? "" : "es", where[p],
               count[p] == 1 ? "it" : "them");
        said = true;
    }
    if (said)
        print("\n");
}

/* Runs one command line. Returns 0 if it worked, otherwise the
 * program's exit code (or 1), so a script can stop at a failure. */
static int run(int argc, char **argv)
{
    const char *name = argv[0];

    /* The only built-ins: they change the shell itself. logout's short
     * name is bye: "log" opens the Log Viewer (Paul's choice, 7 Dec 2026). */
    if (strcmp(name, "logout") == 0 || strcmp(name, "bye") == 0) {
        if (scripted) {
            printf(C_RED "logout can't be used in a script" C_RESET "\n");
            return 1;
        }
        /* Programs in other shells are asked first, so they can save. */
        char who[64];
        if (gs_quit_programs(false, who, sizeof(who)) == GS_ERR_QUIT) {
            printf(C_RED "  Logout cancelled by %s." C_RESET "\n", who);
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

    refresh_names();
    ask_use_mine();

    char path[512];
    if (!find_program(name, path, sizeof(path))) {
        if (found_system_part)
            printf(C_RED "\"%s\" is part of the system, so it can't be run by name." C_RESET "\n",
                   name);
        else
            printf(C_RED "There's no command or program called \"%s\"." C_RESET
                   " Type " C_WHITE "help" C_RESET " for a list.\n", name);
        return 1;
    }

    /* A script (EXEC): run it in a shell of its own, as exec does. */
    struct gs_file_info info;
    if (gs_info(path, &info) == GS_OK && strcmp(info.type, "EXEC") == 0) {
        char shell[400];
        path_join(shell, sizeof(shell), volume_root, "System/shell");
        char *script_args[3] = { "shell", "-script", path };
        int sid = gs_spawn(shell, 3, script_args);
        if (sid < 0) {
            printf(C_RED "%s: %s" C_RESET "\n", name, gs_error_text(sid));
            return 1;
        }
        return gs_wait(sid);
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
    bool admin = false;
    if (gs_get_user(&me) == GS_OK) {
        if (me.colour < 6)
            login_colour = (int)me.colour;
        admin = (me.who & (GS_WHO_ADMIN | GS_WHO_CAN_ADMIN)) != 0;
        admin_on = (me.who & GS_WHO_ADMIN) != 0;
    }

    if (argc == 3 && strcmp(argv[1], "-script") == 0)
        return run_script(argv[2]);
    /* "shell -run APP": a text app opened from the desktop (login starts
     * it in a GS/Term window of its own). The shell ends with the app,
     * so its window closes too. */
    if (argc == 3 && strcmp(argv[1], "-run") == 0) {
        char *run_args[2] = { argv[2], NULL };
        int id = gs_spawn(argv[2], 1, run_args);
        if (id < 0) {
            printf(C_RED "%s: %s" C_RESET "\n", argv[2], gs_error_text(id));
            gs_sleep(3000);
            return 1;
        }
        return gs_wait(id);
    }
    bool note = argc == 3 && strcmp(argv[1], "-since") == 0;
    u64 since = 0;
    for (const char *d = note ? argv[2] : ""; *d >= '0' && *d <= '9'; d++)
        since = since * 10 + (u64)(*d - '0');

    int s = gs_console(GS_CONSOLE_STATUS, 0);
    if (s >= 0 && GS_CONSOLE_MINE(s) > 0 && (GS_CONSOLE_OPEN(s) & ~3))
        printf("\n  " C_WHITE "Shell %d." C_RESET, GS_CONSOLE_MINE(s));
    else
        print("\n ");
    printf(" Type " C_WHITE "help" C_RESET " for a list of commands.\n\n");
    if (note)
        login_note(since, admin);

    char line[LINE_MAX], *args[MAX_ARGS];
    load_history();
    for (;;) {
        show_prompt();
        int got = read_line(line);
        if (admin_on)
            print(CURSOR_BACK);    /* programs it starts get the usual cursor */
        if (got == 0)
            continue;
        remember(line);
        int n = split(line, args);
        if (n)
            run(n, args);          /* at the prompt, a failure just shows */
    }
}
