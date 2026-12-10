/* history: the shell's history pop-up (Ctrl-minus in a shell).
 *
 * The shell starts it with the name of a letterbox it has opened. It
 * pops up over the shell, like the task menu: a floating window listing
 * Home/Settings/Shell History, newest first, each command once. Typing
 * narrows the list to the commands holding what's typed (any case);
 * Backspace takes a letter off. Up and Down move. Return (or a double
 * click) posts the chosen command to the shell's box and ends: the
 * shell puts it on its line, ready to change or run. Esc ends with
 * nothing posted, and the shell's line stays as it was.
 *
 * A command can be longer than a letter (GS_MESSAGE_MAX), so it goes
 * in pieces: each letter starts '+' (more to come) or '.' (the last). */

#include "toolbox.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINE_MAX  512
#define KEPT      100           /* as the shell keeps (shell.c, HISTORY) */
#define ROWS      14
#define WIDTH     64
#define FIND_MAX  60

static char commands[KEPT][LINE_MAX];   /* newest first, each once */
static int command_count;
static int shown[KEPT];                 /* the list's rows: indexes into commands */
static int shown_count;
static char find[FIND_MAX + 1];

static tb_window *win;
static tb_control *list, *find_label;

/* Reads the file (oldest first) and keeps each command once, newest first. */
static void read_history(void)
{
    char home[GS_PATH_MAX], path[GS_PATH_MAX + 40];
    gs_get_home(home, sizeof(home));
    snprintf(path, sizeof(path), "%s/Settings/Shell History", home);
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return;
    static char buf[KEPT * LINE_MAX];
    i64 n = gs_read(fd, buf, sizeof(buf) - 1);
    gs_close(fd);
    if (n <= 0)
        return;
    buf[n] = '\0';

    char *lines[KEPT * 2];
    int count = 0;
    for (char *at = buf; *at && count < KEPT * 2; ) {
        char *end = strchr(at, '\n');
        if (end)
            *end = '\0';
        if (*at)
            lines[count++] = at;
        if (!end)
            break;
        at = end + 1;
    }
    for (int i = count - 1; i >= 0 && command_count < KEPT; i--) {
        bool seen = false;
        for (int j = 0; j < command_count && !seen; j++)
            seen = strcmp(commands[j], lines[i]) == 0;
        if (!seen)
            strlcpy(commands[command_count++], lines[i], LINE_MAX);
    }
}

static bool holds(const char *text, const char *part)
{
    if (!*part)
        return true;
    usize n = strlen(part);
    for (; *text; text++) {
        usize i = 0;
        while (i < n && text[i] && (text[i] | 0x20) == (part[i] | 0x20))
            i++;
        if (i == n)
            return true;
    }
    return false;
}

/* The list, as `find` narrows it. */
static void show_list(void)
{
    shown_count = 0;
    for (int i = 0; i < command_count; i++)
        if (holds(commands[i], find))
            shown[shown_count++] = i;
    tb_list_set_count(list, shown_count);
    for (int r = 0; r < shown_count; r++) {
        /* '|' splits a list's cells: show it as a broken bar instead. */
        char cell[LINE_MAX * 2];
        usize o = 0;
        for (const char *c = commands[shown[r]]; *c && o + 3 < sizeof(cell); c++) {
            if (*c == '|') {
                memcpy(cell + o, "\xc2\xa6", 2);
                o += 2;
            } else {
                cell[o++] = *c;
            }
        }
        cell[o] = '\0';
        tb_list_set_row(list, r, cell);
    }
    tb_set_value(list, 0);

    char label[FIND_MAX + 40];
    if (!command_count)
        strlcpy(label, "No commands kept yet.", sizeof(label));
    else if (find[0])
        snprintf(label, sizeof(label), "Find: %s", find);
    else
        strlcpy(label, "Type to find a command.", sizeof(label));
    tb_set_text(find_label, label);
}

/* Gives the shell the command, in pieces if it's long. */
static void post(const char *box, const char *command)
{
    usize len = strlen(command), at = 0, piece = GS_MESSAGE_MAX - 1;
    do {
        char letter[GS_MESSAGE_MAX];
        usize n = len - at > piece ? piece : len - at;
        letter[0] = at + n < len ? '+' : '.';
        memcpy(letter + 1, command + at, n);
        if (gs_box_post(box, letter, (u32)(n + 1)) != GS_OK)
            return;
        at += n;
    } while (at < len);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        printf("Usage: history BOX\nThe shell's history pop-up: press Ctrl-minus in a shell.\n");
        return 1;
    }
    read_history();
    /* A pop-up draws on the front shell, so make ours the front one first,
     * as the kernel does for Ctrl-T typed in a GS/Term window: there,
     * another shell may be the front one. */
    i64 status = gs_console(GS_CONSOLE_STATUS, 0);
    if (status >= 0) {
        int mine = (int)GS_CONSOLE_MINE(status);
        if (mine > 0 && mine < GS_CONSOLE_DESKTOP && mine != (int)GS_CONSOLE_FRONT(status))
            gs_console(GS_CONSOLE_SWITCH, mine);
    }
    if (!tb_start_popup())
        return 1;                    /* another pop-up has the screen */

    win = tb_new_window("Shell History", ROWS + 2, WIDTH, TB_WINDOW_FLOATING | TB_WINDOW_CLOSE);
    find_label = tb_new_label(win, 0, 1, WIDTH - 2, "");
    tb_set_colour(find_label, TB_GREY);
    static const int widths[] = { 0 };
    list = tb_new_list(win, 2, 0, ROWS, WIDTH, NULL, widths);
    tb_list_double_click(list, true);
    tb_set_key_bar(win, "Type to find  Up/Down Move  Return Use  Esc Close");
    tb_focus(list);
    show_list();

    const char *chosen = NULL;
    tb_event e;
    while (!chosen && tb_next_event(&e, TB_FOREVER)) {
        switch (e.kind) {
        case TB_EVENT_CLOSE:
        case TB_EVENT_QUIT:
            tb_quit();
            break;
        case TB_EVENT_CONTROL:
            if (e.control == list && e.item >= 0 && e.item < shown_count)
                chosen = commands[shown[e.item]];
            break;
        case TB_EVENT_KEY: {
            int k = GS_KEY_BASE(e.key);
            usize n = strlen(find);
            if (k == GS_KEY_ESCAPE) {
                tb_quit();
            } else if (k == GS_KEY_BACKSPACE || k == 0x7f) {
                if (n) {
                    while (n > 0 && (find[--n] & 0xc0) == 0x80)
                        ;                /* the whole letter */
                    find[n] = '\0';
                    show_list();
                }
            } else if (k >= ' ' && k < 0x7f && k == e.key && n < FIND_MAX) {
                find[n] = (char)k;
                find[n + 1] = '\0';
                show_list();
            }
            break;
        }
        }
    }
    tb_end();
    if (chosen)
        post(argv[1], chosen);
    return 0;
}
