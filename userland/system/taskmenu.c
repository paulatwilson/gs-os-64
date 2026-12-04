/* taskmenu: the GS/OS 64 task menu, a nod to the IIgs desk accessory menu.
 *
 * Started by login for each user. It waits for Ctrl-T, then takes over
 * the screen with a boxed menu:
 *   Up/Down  move the highlight      S    stop the task (asks first)
 *   Tab      Tasks / Activity view   Esc  close
 * It sees what its user may see: admins see everything, others their own
 * programs. The screen underneath is put back as it was afterwards. */

#include "gs.h"

#define WIDTH 52

#define ALT_SCREEN_ON  "\x1b[?1049h\x1b[?25l"
#define ALT_SCREEN_OFF "\x1b[?25h\x1b[?1049l"
#define HIGHLIGHT      "\x1b[48;5;38m\x1b[38;5;16m"

static struct gs_task_info tasks[32];
static int count, selected;
static bool activity;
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
    if (selected >= count)
        selected = count ? count - 1 : 0;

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
    last_total = si.ticks;
    last_idle = si.idle_ticks;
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
    int rows = activity ? 14 : 9 + (count > 12 ? 12 : count);
    print("\x1b[2J");
    frame(rows);
    at(4, 3);
    printf(C_WHITE "\xe2\x94\x82" C_RESET "  " C_WHITE "%-*s" C_RESET C_WHITE "\xe2\x94\x82" C_RESET,
           WIDTH - 4, activity ? "GS/OS 64 Activity" : "GS/OS 64 Tasks");

    if (!activity) {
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
        box_line(rows - 1, C_YELLOW, "Up/Down Move  S Stop  Tab Activity  Esc Close");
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

/* Returns true to keep the menu open. */
static bool handle(int key)
{
    if (key == 27) {                          /* Esc, or an arrow key */
        int k2 = gs_read_key(60);
        if (k2 == '[') {
            int k3 = gs_read_key(60);
            if (k3 == 'A' && selected > 0)
                selected--;
            else if (k3 == 'B' && selected + 1 < count)
                selected++;
            return true;
        }
        return false;
    }
    if (key == '\t') {
        activity = !activity;
        return true;
    }
    if ((key == 's' || key == 'S') && !activity && count) {
        struct gs_task_info *t = &tasks[selected];
        int rows = 9 + (count > 12 ? 12 : count);
        char msg[80] = "Stop ";
        strlcat(msg, t->name, sizeof(msg));
        strlcat(msg, "? Y to stop, any other key to keep it", sizeof(msg));
        box_line(rows - 1, C_RED, msg);
        int k = 0;
        while (!k)
            k = gs_read_key(1000);
        if (k == 'y' || k == 'Y') {
            int err = gs_stop(t->id);
            if (err) {
                box_line(rows - 1, C_RED, gs_error_text(err));
                gs_sleep(1200);
            }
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
        if (gs_console(GS_CONSOLE_GRAB) != GS_OK)
            continue;
        print(ALT_SCREEN_ON);
        selected = 0;
        activity = false;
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
        gs_console(GS_CONSOLE_RELEASE);
    }
}
