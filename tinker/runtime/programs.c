/* Programs.tnkl's functions: starting another program on the desktop with
 * its print output kept for us (gs_spawn_kept, GS_SPAWN_KEEP_OUTPUT), and
 * following it. A program's number is its task id. Ended programs are
 * remembered here, so hasEnded and endCode can be asked again. */

#include "runtime.h"
#include "gs.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define ENDED_KEPT 32
static struct { int task, code; } ended[ENDED_KEPT];
static int ended_next;

static int ended_slot(int task)
{
    for (int i = 0; i < ENDED_KEPT; i++)
        if (ended[i].task == task && task)
            return i;
    return -1;
}

static void mark_ended(int task)
{
    if (ended_slot(task) >= 0)
        return;
    int code = gs_wait(task);            /* it has gone: this doesn't wait */
    ended[ended_next].task = task;
    ended[ended_next].code = code;
    ended_next = (ended_next + 1) % ENDED_KEPT;
}

/* A bare name's place: System/Commands, then Home/Apps. */
static void find_program(const char *name, char *out, usize size)
{
    if (strchr(name, '/')) {
        snprintf(out, size, "%s", name);
        return;
    }
    struct gs_volume_info v;
    struct gs_file_info info;
    if (gs_volume(&v) == GS_OK) {
        snprintf(out, size, "/%s/System/Commands/%s", v.name, name);
        if (gs_info(out, &info) == GS_OK)
            return;
    }
    char home[GS_PATH_MAX];
    gs_get_home(home, sizeof(home));
    snprintf(out, size, "%s/Apps/%s", home, name);
}

struct tk_two tinker_startProgram(struct tk_string *name, struct tk_list *args)
{
    struct tk_two r = { 0, 0 };
    char path[GS_PATH_MAX];
    find_program(name->bytes, path, sizeof(path));
    i64 n = args->len < 31 ? args->len : 31;
    char *argv[32];
    argv[0] = path;
    for (i64 i = 0; i < n; i++)
        argv[i + 1] = ((struct tk_string *)args->items[i])->bytes;
    int task = gs_spawn_kept(path, (int)n + 1, argv);
    if (task < 0)
        r.b = (i64)tk_rt_gs_error(name->bytes, (usize)name->len, task);
    else
        r.a = task;
    return r;
}

struct tk_string *tinker_readOutput(i64 program)
{
    char buf[4096];
    int got = gs_read_kept((int)program, buf, sizeof(buf));
    if (got == GS_ERR_NO_TASK)
        mark_ended((int)program);
    return tk_rt_text(buf, got > 0 ? got : 0);
}

/* readOutput finds out: once it has gone and all it printed was read. */
i64 tinker_hasEnded(i64 program)
{
    return ended_slot((int)program) >= 0;
}

i64 tinker_endCode(i64 program)
{
    int i = ended_slot((int)program);
    return i >= 0 ? ended[i].code : 0;
}

struct tk_string *tinker_stopProgram(i64 program)
{
    int err = gs_stop((int)program);
    if (err)
        return tk_rt_gs_error("the program", 11, err);
    return NULL;
}

/* tellProgram: posted to the program's letterbox, PERSON/tinker-NUMBER
 * (debug.c opens it; it checks the message came from its starter). */
struct tk_string *tinker_tellProgram(i64 program, struct tk_string *words)
{
    char name[GS_BOX_NAME];
    int err = gs_app_box_name(name, NULL);
    if (err)
        return tk_rt_gs_error("the program", 11, err);
    snprintf(name + 33, GS_BOX_NAME - 33, "tinker-%ld", (long)program);
    u32 len = words->len < GS_MESSAGE_MAX ? (u32)words->len : GS_MESSAGE_MAX;
    err = gs_box_post(name, words->bytes, len);
    if (err < 0)
        return tk_rt_gs_error("the program", 11, err);
    return NULL;
}
