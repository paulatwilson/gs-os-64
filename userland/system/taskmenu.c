/* taskmenu: the GS/OS 64 task menu, a nod to the IIgs desk accessory menu.
 *
 * Started by login for each user. It waits for Ctrl-T, then takes over
 * the screen with a boxed menu:
 *   Up/Down  move the highlight      S    stop the task (asks first)
 *   Tab      Tasks, Shells, Activity Esc  close
 * The Shells tab lists your shells: Return switches to one, N opens a
 * new one and S stops one, with everything running in it.
 * It sees what its user may see: admins see everything, others their own
 * programs. The screen underneath is put back as it was afterwards. */

#include "gs.h"

#define WIDTH 52

#define ALT_SCREEN_ON  "\x1b[?1049h\x1b[?25l"
#define ALT_SCREEN_OFF "\x1b[?25h\x1b[?1049l"
#define HIGHLIGHT      "\x1b[48;5;38m\x1b[38;5;16m"

static struct gs_task_info tasks[32];
static int count, selected;
enum { VIEW_TASKS, VIEW_SHELLS, VIEW_ACTIVITY, VIEWS };
static int view;
static const char *const view_names[VIEWS] = { "Tasks", "Shells", "Activity" };

/* The Shells tab */
struct shell_row {
    int console;
    int shell_id;            /* the shell's task id, or -1 */
    const char *running;     /* what's running in it, or NULL at the prompt */
};
static struct shell_row shells[GS_CONSOLES];
static int shell_count, front;
static u64 last_ticks[64], last_total, last_idle;
static u64 cpu_used[64];
static u64 cpu_percent;

static void at(int row, int col) { printf("\x1b[%d;%dH", row, col); }

static void box_line(int row, const char *colour, const char *text)
{
    at(row, 3);
    printf(C_WHITE "\xe2\x94\x82" C_RESET "%s %-*s" C_RESET C_WHITE "\xe2\x94\x82" C_RESET,
           colour, WIDTH - 3, text);
}

static void frame(int rows)
{
    at(2, 3);
    printf(C_WHITE "\xe2\x94\x8c");
    for (int i = 0; i < WIDTH - 2; i++)
        print("\xe2\x94\x80");
    printf("\xe2\x94\x90" C_RESET);
    /* The rainbow strip along the top */
    at(3, 3);
    printf(C_WHITE "\xe2\x94\x82" C_RESET);
    static const int colours[6] = { 70, 214, 208, 160, 91, 38 };
    int seg = (WIDTH - 2) / 6;
    for (int c = 0; c < 6; c++) {
        int w = c == 5 ? WIDTH - 2 - seg * 5 : seg;
        printf("\x1b[48;5;%dm", colours[c]);
        for (int i = 0; i < w; i++)
            print(" ");
    }
    printf(C_RESET C_WHITE "\xe2\x94\x82" C_RESET);
    for (int r = 4; r < rows; r++)
        box_line(r, "", "");
    at(rows, 3);
    printf(C_WHITE "\xe2\x94\x94");
    for (int i = 0; i < WIDTH - 2; i++)
        print("\xe2\x94\x80");
    printf("\xe2\x94\x98" C_RESET);
}

static void refresh_data(void)
{
    count = gs_tasks(tasks, 32);

    struct gs_system_info si;
    gs_system(&si);
    u64 span = si.ticks - last_total;
    if (last_total && span) {
        cpu_percent = 100 - (si.idle_ticks - last_idle) * 100 / span;
        for (int i = 0; i < count; i++) {
            int slot = tasks[i].id % 64;
            cpu_used[slot] = (tasks[i].ticks - last_ticks[slot]) * 100 / span;
        }
    }
    for (int i = 0; i < count; i++)
        last_ticks[tasks[i].id % 64] = tasks[i].ticks;

    /* Shells: each open console, its shell (the first task called
     * "shell" on it) and the newest other program there. */
    int st = gs_console(GS_CONSOLE_STATUS, 0);
    front = GS_CONSOLE_FRONT(st);
    shell_count = 0;
    for (int c = 1; c < GS_CONSOLES; c++) {
        if (!((GS_CONSOLE_OPEN(st) >> c) & 1))
            continue;
        struct shell_row *r = &shells[shell_count++];
        r->console = c;
        r->shell_id = -1;
        r->running = NULL;
        int newest = -1;
        for (int i = 0; i < count; i++) {
            if (tasks[i].console != c || !tasks[i].is_program || strcmp(tasks[i].state, "Done") == 0)
                continue;
            if (strcmp(tasks[i].name, "shell") == 0 && (r->shell_id < 0 || tasks[i].id < r->shell_id))
                r->shell_id = tasks[i].id;
            if (newest < 0 || tasks[i].id > tasks[newest].id)
                newest = i;
        }
        if (newest >= 0 && tasks[newest].id != r->shell_id)
            r->running = tasks[newest].name;
    }
    last_total = si.ticks;
    last_idle = si.idle_ticks;

    int rows_now = view == VIEW_SHELLS ? shell_count : count;
    if (selected >= rows_now)
        selected = rows_now ? rows_now - 1 : 0;
}

static int list_rows(void)
{
    int n = view == VIEW_SHELLS ? shell_count : count;
    return 9 + (n > 12 ? 12 : n);
}

static void bar(char *out, u64 percent, int width)
{
    int fill = (int)(percent * (u64)width / 100);
    int o = 0;
    for (int i = 0; i < width; i++) {
        const char *ch = i < fill ? "\xe2\x96\x88" : "\xe2\x96\x91";
        for (int k = 0; ch[k]; k++)
            out[o++] = ch[k];
    }
    out[o] = '\0';
}

static void draw(void)
{
    char line[160];
    int rows = view == VIEW_ACTIVITY ? 14 : list_rows();
    print("\x1b[2J");
    frame(rows);

    /* Title, with the tabs on the right: the current one in white. */
    char title[40] = "GS/OS 64 ";
    strlcat(title, view_names[view], sizeof(title));
    at(4, 3);
    printf(C_WHITE "\xe2\x94\x82" C_RESET "  " C_WHITE "%-*s" C_RESET, 26, title);
    for (int v = 0; v < VIEWS; v++)
        printf("%s%s" C_RESET "%s", v == view ? C_WHITE "\x1b[4m" : C_GREY, view_names[v],
               v + 1 < VIEWS ? " " : "");
    at(4, 3 + WIDTH - 1);
    printf(C_WHITE "\xe2\x94\x82" C_RESET);

    if (view == VIEW_SHELLS) {
        box_line(6, C_GREY, " Shell      Running");
        for (int i = 0; i < shell_count && i < 12; i++) {
            struct shell_row *r = &shells[i];
            char name[16] = "Shell ";
            char num[4] = { (char)('0' + r->console), 0 };
            strlcat(name, num, sizeof(name));
            const char *what = r->running ? r->running : "(prompt)";
            const char *where = r->console == front ? "On screen" : "";
            at(7 + i, 3);
            printf(C_WHITE "\xe2\x94\x82" C_RESET);
            if (i == selected)
                printf(HIGHLIGHT "  %-10s %-20s %-14s" C_RESET, name, what, where);
            else
                printf("  %-10s %s%-20s" C_RESET " " C_GREEN "%-14s" C_RESET, name,
                       r->running ? "" : C_GREY, what, where);
            at(7 + i, 3 + WIDTH - 1);
            printf(C_WHITE "\xe2\x94\x82" C_RESET);
        }
        box_line(rows - 1, C_YELLOW, "Return Switch  N New  S Stop  Tab  Esc");
    } else if (view == VIEW_TASKS) {
        box_line(6, C_GREY, " Task              State          CPU");
        for (int i = 0; i < count && i < 12; i++) {
            const char *state_colour = strcmp(tasks[i].state, "Active") == 0 ? C_GREEN
                                     : strcmp(tasks[i].state, "Background") == 0 ? C_YELLOW : C_GREY;
            at(7 + i, 3);
            printf(C_WHITE "\xe2\x94\x82" C_RESET);
            if (i == selected)
                printf(HIGHLIGHT "  %-17s %-12s %4lu%%   " C_RESET, tasks[i].name, tasks[i].state,
                       cpu_used[tasks[i].id % 64]);
            else
                printf("  %-17s %s%-12s" C_RESET " %4lu%%   ", tasks[i].name, state_colour,
                       tasks[i].state, cpu_used[tasks[i].id % 64]);
            at(7 + i, 3 + WIDTH - 1);
            printf(C_WHITE "\xe2\x94\x82" C_RESET);
        }
        box_line(rows - 1, C_YELLOW, "Up/Down Move  S Stop  Tab Shells  Esc Close");
    } else {
        struct gs_system_info si;
        struct gs_volume_info v;
        gs_system(&si);
        gs_volume(&v);
        char b[100];
        bar(b, cpu_percent, 20);
        printf("%s", "");
        at(6, 3);  printf(C_WHITE "\xe2\x94\x82" C_RESET "  CPU      %s %3lu%%", b, cpu_percent);
        u64 mem_used = (si.memory_total - si.memory_free) * 100 / si.memory_total;
        bar(b, mem_used, 20);
        at(7, 3);  printf(C_WHITE "\xe2\x94\x82" C_RESET "  Memory   %s %3lu%%", b, mem_used);
        u64 disk_used = (v.total_bytes - v.free_bytes) * 100 / v.total_bytes;
        bar(b, disk_used, 20);
        at(8, 3);  printf(C_WHITE "\xe2\x94\x82" C_RESET "  Disk     %s %3lu%%", b, disk_used);
        at(10, 3); printf(C_WHITE "\xe2\x94\x82" C_RESET "  " C_GREY "Memory free:" C_RESET " %lu MB of %lu MB",
                          si.memory_free >> 20, si.memory_total >> 20);
        at(11, 3); printf(C_WHITE "\xe2\x94\x82" C_RESET "  " C_GREY "Disk free:" C_RESET "   %lu MB of %lu MB",
                          v.free_bytes >> 20, v.total_bytes >> 20);
        u64 up = si.ticks / 100;
        at(12, 3); printf(C_WHITE "\xe2\x94\x82" C_RESET "  " C_GREY "Up for:" C_RESET "      %luh %02lum %02lus, %u tasks",
                          up / 3600, (up / 60) % 60, up % 60, si.task_count);
        for (int r = 6; r <= 12; r++) {
            at(r, 3 + WIDTH - 1);
            printf(C_WHITE "\xe2\x94\x82" C_RESET);
        }
        box_line(rows - 1, C_YELLOW, "Tab Tasks  Esc Close");
        (void)line;
    }
    at(rows + 2, 1);
}

/* What to do once the menu has closed (it lets go of the screen first). */
static int switch_to;            /* a console to bring to the front, or 0 */

/* Asks a yes/no question on the bottom line. */
static bool confirm(const char *msg)
{
    box_line(list_rows() - 1, C_RED, msg);
    int k = 0;
    while (!k)
        k = gs_read_key(1000);
    return k == 'y' || k == 'Y';
}

static void show_error(int err)
{
    if (err) {
        box_line(list_rows() - 1, C_RED, gs_error_text(err));
        gs_sleep(1200);
    }
}

/* Returns true to keep the menu open. */
static bool handle(int key)
{
    int rows_now = view == VIEW_SHELLS ? shell_count : view == VIEW_TASKS ? count : 0;

    if (key == 27) {                          /* Esc, or an arrow key */
        int k2 = gs_read_key(60);
        if (k2 == '[') {
            int k3 = gs_read_key(60);
            if (k3 == 'A' && selected > 0)
                selected--;
            else if (k3 == 'B' && selected + 1 < rows_now)
                selected++;
            else if (k3 == 'C' || k3 == 'D') {          /* Right / Left: other tabs */
                view = (view + (k3 == 'C' ? 1 : VIEWS - 1)) % VIEWS;
                selected = 0;
            }
            return true;
        }
        return false;
    }
    if (key == '\t') {
        view = (view + 1) % VIEWS;
        selected = 0;
        return true;
    }

    if (view == VIEW_SHELLS) {
        if ((key == '\r' || key == '\n') && shell_count) {
            switch_to = shells[selected].console;
            return false;
        }
        if (key == 'n' || key == 'N') {       /* login opens it and switches to it */
            int err = gs_console(GS_CONSOLE_REQUEST, 0);
            if (err == GS_ERR_TOO_MANY) {
                box_line(list_rows() - 1, C_RED, "That's the most shells there can be");
                gs_sleep(1200);
            } else {
                show_error(err);
            }
            return err != GS_OK;
        }
        if ((key == 's' || key == 'S') && shell_count && shells[selected].shell_id >= 0) {
            char msg[80] = "Stop Shell ";
            char num[4] = { (char)('0' + shells[selected].console), 0 };
            strlcat(msg, num, sizeof(msg));
            strlcat(msg, " and what's in it? Y to stop", sizeof(msg));
            if (confirm(msg)) {
                show_error(gs_stop(shells[selected].shell_id));
                gs_sleep(300);              /* give login a moment to close it */
            }
        }
        return true;
    }

    if ((key == 's' || key == 'S') && view == VIEW_TASKS && count) {
        struct gs_task_info *t = &tasks[selected];
        char msg[80] = "Stop ";
        strlcat(msg, t->name, sizeof(msg));
        strlcat(msg, "? Y to stop, any other key to keep it", sizeof(msg));
        if (confirm(msg)) {
            show_error(gs_stop(t->id));
            gs_sleep(150);
        }
        return true;
    }
    return true;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    for (;;) {
        gs_wait_hotkey();
        if (gs_console(GS_CONSOLE_GRAB, 0) != GS_OK)
            continue;
        print(ALT_SCREEN_ON);
        selected = 0;
        view = VIEW_TASKS;
        switch_to = 0;
        refresh_data();
        draw();
        for (;;) {
            int key = gs_read_key(1000);
            if (key < 0)
                break;
            if (key && !handle(key))
                break;
            refresh_data();
            draw();
        }
        print(ALT_SCREEN_OFF);
        gs_console(GS_CONSOLE_RELEASE, 0);
        if (switch_to)
            gs_console(GS_CONSOLE_SWITCH, switch_to);
    }
}
