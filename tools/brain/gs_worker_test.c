/* Kept-output process test for the brain worker on an isolated disk. */
#include "gs.h"
int main(void) {
    char *args[] = {"/BrainCheck/System/Commands/brain", "/BrainCheck/Model", "/BrainCheck/Tokenizer", "Happy", "Greeting the user"};
    int task = gs_spawn_kept(args[0], 5, args);
    printf("BRAIN-WORKER: task=%d\n", task);
    if (task < 0) return 1;
    u64 started = gs_uptime(), end = started + 30000, peak = 0;
    while (gs_uptime() < end) {
        struct gs_task_info tasks[32];
        int count = gs_tasks(tasks, 32);
        for (int i = 0; i < count; i++)
            if (tasks[i].id == task && tasks[i].memory > peak) peak = tasks[i].memory;
        char buf[512];
        int n = gs_read_kept(task, buf, sizeof(buf) - 1);
        if (n == GS_ERR_NO_TASK) {
            printf("\nBRAIN-WORKER: exit=%d time=%llu ms peak=%llu bytes\n",
                   gs_wait(task), (unsigned long long)(gs_uptime() - started), (unsigned long long)peak);
            return 0;
        }
        if (n > 0) { buf[n] = 0; printf("%s", buf); }
        gs_sleep(20);
    }
    print("BRAIN-WORKER: timeout\n");
    gs_stop(task);
    return 1;
}
