/* GS/OS 64 console: the keyboard and screen that programs share.
 *
 *   - Keys are collected 100 times a second into a buffer.
 *   - Ctrl-T is the task menu key: it never reaches programs; instead it
 *     wakes whichever program is waiting for it (the task menu).
 *   - One program can "grab" the console (the task menu does): until it
 *     lets go, other programs wait to read or write. */

#include "console.h"
#include "gs_api.h"
#include "hal.h"
#include "sched.h"
#include "arch.h"

#define RING 512

static volatile u8 ring[RING];
static volatile u32 head, tail;
static volatile u64 hotkey_count;
static volatile int focus;            /* task id holding the console, 0 = none */

/* From the heartbeat: move waiting keys into the buffer. */
void console_poll(void)
{
    int c;
    while ((c = hal_console_getc()) >= 0) {
        if (c == GS_KEY_TASK_MENU) {
            hotkey_count++;
            continue;
        }
        u32 next = (head + 1) % RING;
        if (next != tail) {
            ring[head] = (u8)c;
            head = next;
        }
    }
}

static bool my_turn(void)
{
    int f = focus;
    if (f == 0 || f == task_current()->id)
        return true;
    if (!task_alive(f)) {            /* the holder has gone: let go for it */
        focus = 0;
        return true;
    }
    return false;
}

static int take(u8 *out)
{
    u64 flags = irq_save();
    int got = 0;
    if (head != tail) {
        *out = ring[tail];
        tail = (tail + 1) % RING;
        got = 1;
    }
    irq_restore(flags);
    return got;
}

i64 console_read(u8 *buf, u64 len)
{
    if (!len)
        return 0;
    for (;;) {
        if (task_stopping())
            return GS_ERR_NO_TASK;
        if (my_turn() && take(&buf[0]))
            break;
        task_sleep(10);
    }
    u64 n = 1;
    while (n < len && take(&buf[n]))
        n++;
    return (i64)n;
}

int console_read_key(u64 timeout_ms)
{
    u64 waited = 0;
    for (;;) {
        u8 c;
        if (task_stopping())
            return GS_ERR_NO_TASK;
        if (my_turn() && take(&c))
            return c;
        if (waited >= timeout_ms)
            return 0;
        task_sleep(10);
        waited += 10;
    }
}

i64 console_write(const u8 *buf, u64 len)
{
    while (!my_turn()) {
        if (task_stopping())
            return GS_ERR_NO_TASK;
        task_sleep(20);
    }
    u8 chunk[256];
    for (u64 done = 0; done < len;) {
        u64 n = len - done > sizeof(chunk) ? sizeof(chunk) : len - done;
        for (u64 i = 0; i < n; i++)
            chunk[i] = buf[done + i];
        u64 flags = irq_save();
        for (u64 i = 0; i < n; i++)
            hal_console_putc((char)chunk[i]);
        irq_restore(flags);
        done += n;
    }
    return (i64)len;
}

int console_grab(void)
{
    u64 flags = irq_save();
    int me = task_current()->id;
    int ok = (focus == 0 || focus == me || !task_alive(focus));
    if (ok)
        focus = me;
    irq_restore(flags);
    return ok ? GS_OK : GS_ERR_DENIED;
}

void console_release(void)
{
    if (focus == task_current()->id)
        focus = 0;
}

void console_release_for(int id)
{
    if (focus == id)
        focus = 0;
}

void console_wait_hotkey(void)
{
    u64 seen = hotkey_count;
    while (hotkey_count == seen && !task_stopping())
        task_sleep(20);
}
