/* taskmenu: the GS/OS 64 task menu, a nod to the IIgs desk accessory menu.
 *
 * Started by login for each user. It waits for Ctrl-T, then pops up over
 * whatever is on screen: a floating Toolbox window with three tabs.
 *   Tasks     each program's CPU, memory and GPU, with the kernel on
 *             top; Up/Down move the highlight, S stops the task (asks first)
 *   Shells    Return switches to it, N opens a new one, S stops it and
 *             everything running in it (asks first)
 *   Activity  CPU, GPU, memory and disk
 * Tab, or Left and Right, change tabs; Esc closes. It sees what its user
 * may see: admins see everything, others their own programs. The screen
 * underneath is put back as it was afterwards.
 *
 * This is the first real Toolbox program.
 *
 * On the desktop it's Task Manager (desktop-spec, "Stage 8", question
 * 101): the same program, packaged as System/Utilities/Control Panel/
 * Task Manager, opened in a window of its own. Login starts the waiting
 * one with --desktop in a Desktop session; then the system key and T
 * (the window server types Ctrl-T for it) opens the Task Manager window, or brings it forward, instead of
 * popping up over a console nobody sees. Ctrl-T on the serial line still
 * pops up the text menu there, and Ctrl-T in a GS/Term window pops it up
 * inside that window: a terminal is terminal mode (Paul, 8 Dec 2026).
 * The kernel says where each came from. */

#include "toolbox.h"
#include "gsterm.h"
#include <stdio.h>

#define WIDTH 60               /* the window's content */
#define LIST_ROWS 13           /* the heading and 12 rows */

static struct gs_task_info tasks[32];
static u64 swapped_bytes[32];
static int count;
/* The Tasks tab's rows: row 0 is the kernel (its own tasks, and the
 * memory no program holds), then each program: rows[i] is its index in
 * tasks. */
static int rows[33], row_count;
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
static bool has_gpu;
static u64 last_gpu_us, gpu_percent;
static u64 last_task_gpu[64], gpu_used[64];   /* each task's GPU share, by id % 64 */

static int switch_to;        /* a console to bring to the front, or 0 */

/* The window and its controls */
static tb_window *win;
static tb_control *tabs, *task_list, *shell_list;
#define ACTIVITY 8
static tb_control *cpu_bar, *gpu_bar, *gpu_none, *memory_bar, *disk_bar;
static tb_control *activity[ACTIVITY], *activity_names[ACTIVITY];   /* the Activity tab */

/* 840 KB, 12.4 MB, 1.2 GB */
static void size_text(u64 bytes, char *out, int size)
{
    if (bytes < (1u << 20))
        snprintf(out, size, "%lu KB", (bytes + 1023) >> 10);
    else if (bytes < (1ull << 30))
        snprintf(out, size, "%lu.%lu MB", bytes >> 20, ((bytes & 0xFFFFF) * 10) >> 20);
    else
        snprintf(out, size, "%lu.%lu GB", bytes >> 30, ((bytes & 0x3FFFFFFF) * 10) >> 30);
}

static void refresh_data(void)
{
    count = gs_tasks_with_swap(tasks, 32, swapped_bytes);

    bool has_task_swap = count >= 0;
    if (count == GS_ERR_BAD_CALL)
        count = gs_tasks(tasks, 32);
    if (count < 0)
        count = 0;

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
    u64 span_us = span * (1000000 / 100);           /* ticks are 100 a second */
    for (int i = 0; i < count; i++) {
        int slot = tasks[i].id % 64;
        if (last_total && span_us && tasks[i].gpu_us >= last_task_gpu[slot]) {
            gpu_used[slot] = (tasks[i].gpu_us - last_task_gpu[slot]) * 100 / span_us;
            if (gpu_used[slot] > 100)
                gpu_used[slot] = 100;
        }
        last_task_gpu[slot] = tasks[i].gpu_us;
    }

    /* GPU: the share of the time it spent on programs' work. */
    struct gs_gpu_info gi;
    has_gpu = gs_gpu_info(&gi) == GS_OK;
    if (has_gpu) {
        if (last_total && span_us) {
            gpu_percent = (gi.busy_us - last_gpu_us) * 100 / span_us;
            if (gpu_percent > 100)
                gpu_percent = 100;
        }
        last_gpu_us = gi.busy_us;
    }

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

    /* Into the controls. The Toolbox redraws only what changed. */
    char row[160], mem[16];
    u64 kernel_cpu = 0, program_memory = 0;
    row_count = 1;
    for (int i = 0; i < count; i++) {
        if (!tasks[i].is_program) {
            kernel_cpu += cpu_used[tasks[i].id % 64];
        } else {
            program_memory += tasks[i].memory;
            rows[row_count++] = i;
        }
    }
    u64 used = si.memory_total - si.memory_free;
    size_text(used > program_memory ? used - program_memory : 0, mem, sizeof(mem));
    tb_list_set_count(task_list, row_count);
    snprintf(row, sizeof(row), "Kernel|Running|%4lu%%|%8s|       -|     -", kernel_cpu, mem);
    tb_list_set_row(task_list, 0, row);
    tb_list_set_colour(task_list, 0, 0, TB_BLUE);
    tb_list_set_colour(task_list, 0, 1, TB_GREEN);
    for (int r = 1; r < row_count; r++) {
        struct gs_task_info *t = &tasks[rows[r]];
        int slot = t->id % 64;
        size_text(t->memory, mem, sizeof(mem));
        char swapped[16] = "-";
        if (has_task_swap)
            size_text(swapped_bytes[rows[r]], swapped, sizeof(swapped));
        char gpu[8];
        if (has_gpu)
            snprintf(gpu, sizeof(gpu), "%4lu%%", gpu_used[slot]);
        else
            strlcpy(gpu, "    -", sizeof(gpu));
        snprintf(row, sizeof(row), "%s|%s|%4lu%%|%8s|%8s| %s",
                 t->name, t->state, cpu_used[slot], mem, swapped, gpu);
        tb_list_set_row(task_list, r, row);
        tb_list_set_colour(task_list, r, 0, TB_DEFAULT);
        int c = strcmp(t->state, "Active") == 0 ? TB_GREEN
              : strcmp(t->state, "Background") == 0 ? TB_YELLOW : TB_GREY;
        tb_list_set_colour(task_list, r, 1, c);
    }

    tb_list_set_count(shell_list, shell_count);
    for (int i = 0; i < shell_count; i++) {
        struct shell_row *r = &shells[i];
        snprintf(row, sizeof(row), "Shell %d|%s|%s", r->console,
                 r->running ? r->running : "(prompt)", r->console == front ? "On screen" : "");
        tb_list_set_row(shell_list, i, row);
        tb_list_set_colour(shell_list, i, 1, r->running ? TB_DEFAULT : TB_GREY);
        tb_list_set_colour(shell_list, i, 2, TB_GREEN);
    }

    struct gs_volume_info v;
    gs_volume(&v);
    tb_set_value(cpu_bar, (int)cpu_percent);
    tb_set_value(gpu_bar, (int)gpu_percent);
    tb_set_value(memory_bar, (int)((si.memory_total - si.memory_free) * 100 / si.memory_total));
    tb_set_value(disk_bar, v.total_bytes ? (int)((v.total_bytes - v.free_bytes) * 100 / v.total_bytes) : 0);
    char b[80];
    snprintf(b, sizeof(b), "%lu MB of %lu MB", si.memory_free >> 20, si.memory_total >> 20);
    tb_set_text(activity[4], b);
    snprintf(b, sizeof(b), "%lu MB of %lu MB", v.free_bytes >> 20, v.total_bytes >> 20);
    tb_set_text(activity[5], b);
    struct gs_swap_info swap;
    if (gs_swap_info(&swap) != GS_OK) {
        tb_set_text(activity[6], "Unavailable");
    } else if (!swap.total_bytes) {
        tb_set_text(activity[6], "Disabled");
    } else {
        char used_swap[16], total_swap[16];
        size_text(swap.used_bytes, used_swap, sizeof(used_swap));
        size_text(swap.total_bytes, total_swap, sizeof(total_swap));
        snprintf(b, sizeof(b), "%s of %s used", used_swap, total_swap);
        tb_set_text(activity[6], b);
    }
    u64 up = si.ticks / 100;
    snprintf(b, sizeof(b), "%luh %02lum %02lus, %u tasks", up / 3600, (up / 60) % 60, up % 60,
             si.task_count);
    tb_set_text(activity[7], b);
}

static bool windowed;          /* Task Manager, in a desktop window */

static void build_window(void)
{
    win = windowed ? tb_new_window("Task Manager", LIST_ROWS, WIDTH, TB_WINDOW_CLOSE) :
                     tb_new_window("GS/OS 64 Tasks", LIST_ROWS, WIDTH, TB_WINDOW_FLOATING | TB_WINDOW_CLOSE);
    tabs = tb_new_tabs(win, TB_TITLE_BAR, 0, "Tasks|Shells|Activity");

    static const int task_widths[] = { 15, 11, 6, 9, 9, 0 };
    task_list = tb_new_list(win, 0, 0, LIST_ROWS, WIDTH, "Task|State|  CPU|  Memory|    Swap|  GPU", task_widths);
    static const int shell_widths[] = { 11, 21, 0 };
    shell_list = tb_new_list(win, 0, 0, LIST_ROWS, WIDTH, "Shell|Running|", shell_widths);

    static const char *const labels[ACTIVITY] = { "CPU", "GPU", "Memory", "Disk",
                                                  "Memory free:", "Disk free:", "Swap:", "Up for:" };
    static const int label_rows[ACTIVITY] = { 0, 1, 2, 3, 5, 6, 7, 8 };
    for (int i = 0; i < ACTIVITY; i++) {
        activity_names[i] = tb_new_label(win, label_rows[i], 1, 13, labels[i]);
        if (i >= 4)
            tb_set_colour(activity_names[i], TB_GREY);
    }
    cpu_bar = tb_new_bar(win, 0, 14, 26);
    gpu_bar = tb_new_bar(win, 1, 14, 26);
    gpu_none = tb_new_label(win, 1, 14, WIDTH - 14, "None found");
    tb_set_colour(gpu_none, TB_GREY);
    memory_bar = tb_new_bar(win, 2, 14, 26);
    disk_bar = tb_new_bar(win, 3, 14, 26);
    for (int i = 4; i < ACTIVITY; i++)
        activity[i] = tb_new_label(win, label_rows[i], 14, WIDTH - 14, "");
    activity[0] = cpu_bar;
    activity[1] = gpu_bar;
    activity[2] = memory_bar;
    activity[3] = disk_bar;
}

/* Shows the controls for one tab. */
static void show_view(int v)
{
    view = v;
    tb_set_value(tabs, v);
    char title[40];
    snprintf(title, sizeof(title), "GS/OS 64 %s", view_names[v]);
    if (!windowed)
        tb_set_title(win, title);
    tb_show_control(task_list, v == VIEW_TASKS);
    tb_show_control(shell_list, v == VIEW_SHELLS);
    for (int i = 0; i < ACTIVITY; i++) {
        tb_show_control(activity[i], v == VIEW_ACTIVITY && (i != 1 || has_gpu));
        tb_show_control(activity_names[i], v == VIEW_ACTIVITY);
    }
    tb_show_control(gpu_none, v == VIEW_ACTIVITY && !has_gpu);   /* no GPU: says so, in the bar's place */
    tb_set_key_bar(win, v == VIEW_TASKS  ? "Up/Down Move  S Stop  Tab Shells  Esc Close"
                      : v == VIEW_SHELLS ? "Return Switch  N New  S Stop  Tab  Esc"
                                         : "Tab Tasks  Esc Close");
}

static void show_error(int err)
{
    if (err)
        tb_alert(TB_STOP, gs_error_text(err), "OK");
}

/* A key no control used. */
static void key(int k)
{
    if (k == GS_KEY_ESCAPE && windowed) {   /* a pop-up closes on Esc by itself */
        tb_quit();
        return;
    }
    if (k == 's' || k == 'S') {
        char msg[96];
        if (view == VIEW_TASKS && row_count) {
            int r = tb_get_value(task_list);
            if (r <= 0 || r >= row_count) {
                tb_alert(TB_NOTE, "The kernel can't be stopped.", "OK");
                return;
            }
            struct gs_task_info *t = &tasks[rows[r]];
            int id = t->id;
            snprintf(msg, sizeof(msg), "Stop %s?", t->name);
            if (tb_alert(TB_CAUTION, msg, "Stop|Keep") == 0) {
                int err = gs_stop(id);
                show_error(err);
                if (err == GS_OK)
                    tb_reopen_forget(id);    /* the person stopped it: don't reopen it */
                gs_sleep(150);
            }
        } else if (view == VIEW_SHELLS && shell_count) {
            struct shell_row *r = &shells[tb_get_value(shell_list)];
            if (r->shell_id < 0)
                return;
            int id = r->shell_id;
            snprintf(msg, sizeof(msg), "Stop Shell %d and everything running in it?", r->console);
            if (tb_alert(TB_CAUTION, msg, "Stop|Keep") == 0) {
                show_error(gs_stop(id));
                gs_sleep(300);       /* give login a moment to close it */
            }
        }
    } else if ((k == 'n' || k == 'N') && view == VIEW_SHELLS) {
        int err = gs_console(GS_CONSOLE_REQUEST, 0);   /* login opens it and switches */
        if (err == GS_ERR_TOO_MANY)
            tb_alert(TB_NOTE, "That's the most shells there can be.", "OK");
        else if (err)
            show_error(err);
        else
            tb_quit();
    }
}

/* Ctrl-T in a Desktop session: the Task Manager window (one copy: a
 * running one is brought forward). */
static void open_task_manager(void)
{
    struct gs_volume_info v;
    char path[300];
    if (gs_volume(&v) != GS_OK)
        return;
    snprintf(path, sizeof(path), "/%s/System/Utilities/Control Panel/Task Manager", v.name);
    char *args[] = { path, NULL };
    gs_spawn_on_desktop(path, 1, args);
}

/* Return on the Shells tab (question 116): open GS/Term for that shell,
 * as `open` hands any running app a file, so its window comes forward;
 * GS/Term switches the kernel's front console too. With no GS/Term (a
 * session without a screen), the console comes to the front itself. */
static void bring_forward(int console)
{
    struct gs_volume_info v;
    char path[300], word[16];
    snprintf(word, sizeof(word), GSTERM_SHELL "%d", console);
    char *args[] = { "gsterm", word, NULL };
    if (gs_volume(&v) == GS_OK) {
        snprintf(path, sizeof(path), "/%s/System/gsterm", v.name);
        if (gs_hand_to_running(path, 2, args) >= 0)
            return;
    }
    gs_console(GS_CONSOLE_SWITCH, console);
}

int main(int argc, char **argv)
{
    /* Login's: --wait (waits for Ctrl-T) or --desktop (the same, opening
     * the window). Without either (Task Manager opened, or its name typed)
     * it shows once and ends. */
    windowed = gs_on_desktop();
    bool desktop_session = argc >= 2 && strcmp(argv[1], "--desktop") == 0;
    bool waiting = desktop_session || (argc >= 2 && strcmp(argv[1], "--wait") == 0);

    for (;;) {
        if (waiting) {
            /* In a Desktop session a key on the screen opens the window;
             * Ctrl-T on the serial line still pops up here (question 101). */
            if (gs_wait_hotkey() == GS_HOTKEY_SCREEN && desktop_session) {
                open_task_manager();
                continue;
            }
            if (!tb_start_popup())
                continue;            /* another pop-up has the screen */
        } else if (!tb_start()) {
            return 1;
        }
        if (!win)
            build_window();
        switch_to = 0;
        refresh_data();              /* first: show_view needs has_gpu */
        show_view(VIEW_TASKS);
        tb_set_value(task_list, 0);
        tb_set_value(shell_list, 0);
        int timer = tb_set_timer(1000, true);

        tb_event e;
        while (tb_next_event(&e, TB_FOREVER)) {
            switch (e.kind) {
            case TB_EVENT_CLOSE:
            case TB_EVENT_QUIT:
                tb_quit();
                break;
            case TB_EVENT_CONTROL:
                if (e.control == tabs) {
                    show_view(e.item);
                } else if (e.control == shell_list && e.item < shell_count) {
                    switch_to = shells[e.item].console;
                    tb_quit();
                }
                break;
            case TB_EVENT_KEY:
                key(e.key);
                break;
            }
            refresh_data();
            static int beats;            /* DEBUG (freeze): still looping? */
            if (++beats % 30 == 0)
                printf("DEBUG task manager alive, %d\n", beats);
        }
        tb_stop_timer(timer);
        tb_end();
        if (switch_to)
            bring_forward(switch_to);
        if (!waiting)
            return 0;
    }
}
