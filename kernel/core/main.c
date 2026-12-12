/* GS/OS 64 kernel start-up.
 * Brings each part up in order, then starts the first program, init,
 * which starts everything else. */

#include "kernel.h"
#include "hal.h"
#include "fdt.h"
#include "arch.h"
#include "pmm.h"
#include "timer.h"
#include "sched.h"
#include "files.h"
#include "process.h"
#include "gs_api.h"
#include "mmu.h"
#include "console.h"
#include "screen.h"
#include "gpu.h"
#include "input.h"
#include "net.h"
#include "sound.h"
#include "swap.h"
#include "virtio_gpu.h"

#define VERSION "0.8"

extern bool mmu_enabled(void);

static void banner(void)
{
    /* Six rainbow blocks, then the name. */
    kputs("\n  ");
    kputs("\x1b[48;5;70m  \x1b[48;5;214m  \x1b[48;5;208m  "
          "\x1b[48;5;160m  \x1b[48;5;91m  \x1b[48;5;38m  " C_RESET);
    kprintf("  " C_WHITE "GS/OS 64" C_RESET "  version %s\n\n", VERSION);
}

static void ok(const char *what)
{
    kprintf("  " C_GREEN "ok" C_RESET "  %s\n", what);
}

/* Starts System/init, the first program, and restarts it if it ever
 * ends. Everything else (start-up items, the shell) is init's job. */
static void session_task(void)
{
    char path[PATH_LEN];
    usize n = strlen(files_volume_name());
    path[0] = '/';
    memcpy(path + 1, files_volume_name(), n);
    strlcpy(path + 1 + n, "/System/init", sizeof(path) - 1 - n);
    const char *argv[1] = { "init" };

    for (;;) {
        int id = process_spawn(NULL, path, 1, argv);
        if (id < 0) {
            kprintf("  " C_RED "Can't start System/init (error %d)" C_RESET "\n", id);
            return;
        }
        process_wait(id);
        kprintf(C_GREY "  (init ended; starting it again)" C_RESET "\n");
        task_sleep(1000);
    }
}

/* `device_tree`: where the loader or firmware put the machine's
 * description (0 if it didn't say). */
void kmain(u64 device_tree)
{
    bool tree = hal_find_device_tree(device_tree);
    hal_console_init();
    banner();

    kprintf("  Board: %s, running at EL%u\n\n", hal_board_name(), arch_current_el());

    exceptions_init();
    ok("Exception vectors");

    fp_enable();
    ok("Decimal numbers (floating point) for programs");

    mmu_init();
    ok(mmu_enabled() ? "Memory map (MMU on, caches on)" : "Memory map FAILED");
    ok(mmu_pan_on() ? "Program memory: own map per program, ASIDs, PAN on"
                    : "Program memory: own map per program, ASIDs (no PAN on this CPU)");

    pmm_init();
    kprintf("  " C_GREEN "ok" C_RESET "  Memory manager: %lu MB free of %lu MB\n",
            (u64)pmm_free_pages() / 256, (u64)pmm_total_pages() / 256);
    if (tree)
        ok("Device tree");
    else
        kprintf("  " C_GREY "--" C_RESET "  Device tree: none\n");

    if (random_seed())
        ok("Hardware entropy");
    screen_find();
    gpu_start();
    sound_start();

    hal_irq_init();
    kprintf("  " C_GREEN "ok" C_RESET "  Interrupt controller (%s)\n", hal_irq_name());
    input_start();
    net_start();

    sched_init();
    ok("Scheduler");
    console_start();

    timer_init();
    kprintf("  " C_GREEN "ok" C_RESET "  Heartbeat: %u ticks a second\n", TICKS_PER_SECOND);

    files_start();
    screen_start();                    /* at the screen size setting, now the disk is there */
    if (files_mounted())
        task_create("Session", session_task);
    kprintf("\n");

    files_enable_disk_irqs();
    virtio_gpu_enable_irqs(task_wait_event_until, task_wake_event, timer_ticks);
    swap_start_reclaimer();
    irq_enable();

    /* The idle task: sleep until the next interrupt. */
    for (;;)
        wfi();
}
