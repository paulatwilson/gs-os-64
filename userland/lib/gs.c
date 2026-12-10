/* libgs: system call wrappers and helpers for GS/OS 64 programs. */

#include <stdarg.h>
#include "gs.h"
#include "format.h"

/* ---- Making a call: x8 = number, x0..x2 = parameters, svc #0 ---- */

static inline i64 call4(u64 n, u64 a0, u64 a1, u64 a2, u64 a3)
{
    register u64 x8 __asm__("x8") = n;
    register u64 x0 __asm__("x0") = a0;
    register u64 x1 __asm__("x1") = a1;
    register u64 x2 __asm__("x2") = a2;
    register u64 x3 __asm__("x3") = a3;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3) : "memory");
    return (i64)x0;
}

static inline i64 call(u64 n, u64 a0, u64 a1, u64 a2)
{
    return call4(n, a0, a1, a2, 0);
}

/* ---- Programs ---- */

void gs_exit(int code)
{
    call(GS_CALL_EXIT, (u64)code, 0, 0);
    for (;;)
        ;
}

void gs_give_up(const char *reason)
{
    call(GS_CALL_GIVE_UP, (u64)reason, strlen(reason), 0);
    for (;;)
        ;
}

int  gs_spawn(const char *path, int argc, char **argv)
{
    return (int)call(GS_CALL_SPAWN, (u64)path, (u64)argc, (u64)argv);
}

int gs_spawn_on_desktop(const char *path, int argc, char **argv)
{
    /* Already running for this person: hand it the files (handover.c).
     * If it ends just before the letter goes, start a new one after all. */
    int running = gs_hand_to_running(path, argc, argv);
    if (running != GS_ERR_NOT_FOUND)
        return running;
    return (int)call4(GS_CALL_SPAWN, (u64)path, (u64)argc, (u64)argv, GS_SPAWN_DESKTOP);
}

int gs_spawn_kept(const char *path, int argc, char **argv)
{
    return (int)call4(GS_CALL_SPAWN, (u64)path, (u64)argc, (u64)argv, GS_SPAWN_KEEP_OUTPUT);
}

int gs_read_kept(int task_id, char *buf, int len)
{
    if (len <= 0)
        return 0;
    return (int)call(GS_CALL_CONSOLE, GS_CONSOLE_MIRROR, (u64)buf, (u64)(unsigned)len | GS_MIRROR_TASK(task_id));
}

int gs_argc;          /* set by crt0.S before main */
char **gs_argv;

bool gs_on_desktop(void)
{
    i64 s = call(GS_CALL_CONSOLE, GS_CONSOLE_STATUS, 0, 0);
    return s >= 0 && GS_CONSOLE_MINE(s) == GS_CONSOLE_DESKTOP;
}

int gs_reopen_as_admin(const char *reason)
{
    if (gs_argc < 1 || !gs_argv || !gs_argv[0])
        return GS_ERR_NOT_FOUND;
    struct gs_volume_info vol;
    int err = gs_volume(&vol);
    if (err)
        return err;
    char addo[300];
    snprintf(addo, sizeof(addo), "/%s/System/Commands/addo", vol.name);
    char *args[32];                      /* the most a program is given */
    int n = 0;
    args[n++] = "addo";
    args[n++] = "--reason";
    args[n++] = (char *)reason;
    for (int i = 0; i < gs_argc && n < 32; i++)
        args[n++] = gs_argv[i];
    int id = gs_spawn(addo, n, args);
    return id < 0 ? id : GS_OK;
}

int  gs_wait(int id)            { return (int)call(GS_CALL_WAIT, (u64)id, 0, 0); }
void gs_sleep(u64 ms)           { call(GS_CALL_SLEEP, ms, 0, 0); }
u64  gs_time(void)              { return (u64)call(GS_CALL_TIME, 0, 0, 0); }
u64  gs_uptime(void)            { return (u64)call(GS_CALL_UPTIME, 0, 0, 0); }
int  gs_power(int what)         { return (int)call(GS_CALL_POWER, (u64)what, 0, 0); }
int  gs_system(struct gs_system_info *i) { return (int)call(GS_CALL_SYSTEM, (u64)i, 0, 0); }
int  gs_stop(int id)            { return (int)call(GS_CALL_STOP, (u64)id, 0, 0); }
i64  gs_quit(int what, int arg) { return call(GS_CALL_QUIT, (u64)what, (u64)(i64)arg, 0); }
int  gs_secure_random(void *b, u64 n) { return (int)call(GS_CALL_SECURE_RANDOM, (u64)b, n, 0); }
int  gs_random(void *b, u64 n)  { return (int)call(GS_CALL_RANDOM, (u64)b, n, 0); }
int  gs_get_user(struct gs_user_info *u) { return (int)call(GS_CALL_GET_USER, (u64)u, 0, 0); }
int  gs_set_owner(const char *p, const gs_id *o, const gs_id *g) { return (int)call(GS_CALL_SET_OWNER, (u64)p, (u64)o, (u64)g); }

void gs_new_id(gs_id *id)
{
    static u64 start_ms;
    if (!start_ms)
        start_ms = gs_time() * 1000 - gs_uptime();
    u8 random[10];
    gs_random(random, sizeof(random));
    gs_id_make(id, start_ms + gs_uptime(), random);
}
int  gs_set_access(const char *p, u32 perms)     { return (int)call(GS_CALL_SET_ACCESS, (u64)p, perms, 0); }
int  gs_set_type(const char *p, const char *type) { return (int)call(GS_CALL_SET_TYPE, (u64)p, (u64)type, 0); }
int  gs_release(const char *p) { return (int)call(GS_CALL_CLAIM, (u64)p, GS_CLAIM_RELEASE, 0); }

i64 gs_exchange(int op, void *bytes, u64 len)
{
    return call(GS_CALL_EXCHANGE, op, (u64)bytes, len);
}

int gs_claim(const char *path, bool wait)
{
    for (;;) {
        int err = (int)call(GS_CALL_CLAIM, (u64)path, GS_CLAIM_TRY, 0);
        if (err != GS_ERR_BUSY || !wait)
            return err;
        gs_sleep(20);
    }
}

int gs_claim_holder(const char *path)
{
    int r = (int)call(GS_CALL_CLAIM, (u64)path, GS_CLAIM_HOLDER, 0);
    return r > 0 ? r : 0;
}

const char *gs_error_about(const char *path, int err)
{
    static char text[64];
    if (err != GS_ERR_BUSY)
        return gs_error_text(err);
    int holder = gs_claim_holder(path);
    struct gs_task_info list[32];
    int n = holder ? gs_tasks(list, 32) : 0;
    for (int i = 0; i < n; i++)
        if (list[i].id == holder) {
            snprintf(text, sizeof(text), "In use by %s", list[i].name);
            return text;
        }
    return gs_error_text(err);          /* "In use by another program" */
}
int  gs_console(int what, int arg) { return (int)call(GS_CALL_CONSOLE, (u64)what, (u64)arg, 0); }
int  gs_console_new(const gs_id *person) { return (int)call(GS_CALL_CONSOLE, GS_CONSOLE_NEW, (u64)person, 0); }
int  gs_console_type(const void *keys, u32 len) { return (int)call(GS_CALL_CONSOLE, GS_CONSOLE_TYPE, (u64)keys, len); }
#define NAMED(c) ((u64)((c) + 1) << 32)
int  gs_console_window(int console, int rows, int cols)
{
    u64 size = rows > 0 && cols > 0 ? (u64)rows << 16 | (u64)cols : 0;
    return (int)call(GS_CALL_CONSOLE, GS_CONSOLE_SET_SIZE, size, NAMED(console));
}
int  gs_console_window_read(int console, void *buf, u32 len)
{
    return (int)call(GS_CALL_CONSOLE, GS_CONSOLE_MIRROR, (u64)buf, len | NAMED(console));
}
int  gs_console_type_into(int console, const void *keys, u32 len)
{
    return (int)call(GS_CALL_CONSOLE, GS_CONSOLE_TYPE, (u64)keys, len | NAMED(console));
}
int  gs_serial_quiet(const char *note) { return (int)call(GS_CALL_CONSOLE, GS_CONSOLE_QUIET, (u64)note, note ? strlen(note) : 0); }
int  gs_serial_loud(void) { return (int)call(GS_CALL_CONSOLE, GS_CONSOLE_LOUD, 0, 0); }
int  gs_console_key_bell(int bell) { return (int)call(GS_CALL_CONSOLE, GS_CONSOLE_KEY_BELL, (u64)(i64)bell, 0); }
int  gs_wait_hotkey(void)       { return (int)call(GS_CALL_WAIT_HOTKEY, 0, 0, 0); }
int  gs_read_key(u64 ms)        { return (int)call(GS_CALL_READ_KEY, ms, 0, 0); }
int  gs_free_memory(void *block) { return (int)call(GS_CALL_FREE_MEMORY, (u64)block, 0, 0); }

void *gs_new_memory(u64 bytes)
{
    i64 r = call(GS_CALL_NEW_MEMORY, bytes, 0, 0);
    return r < 0 ? NULL : (void *)r;
}

int gs_spawn_as(const char *path, int argc, char **argv, const struct gs_identity *who)
{
    return (int)call4(GS_CALL_SPAWN_AS, (u64)path, (u64)argc, (u64)argv, (u64)who);
}

const char *const gs_colours[6] = { C_GREEN, C_YELLOW, C_ORANGE, C_RED, C_PURPLE, C_BLUE };
const char *const gs_colour_names[6] = { "Green", "Yellow", "Orange", "Red", "Purple", "Blue" };

int gs_read_line(char *buf, int max, bool hidden)
{
    int len = 0;
    for (;;) {
        char keys[16];
        i64 got = gs_read(GS_STDIN, keys, sizeof(keys));
        if (got < 0)
            return -1;
        for (i64 k = 0; k < got; k++) {
            char c = keys[k];
            if (c == '\r' || c == '\n') {
                print("\n");
                buf[len] = '\0';
                return len;
            } else if (c == 3) {
                print("^C\n");
                buf[0] = '\0';
                return -1;
            } else if (c == 127 || c == 8) {
                if (len > 0) {
                    len--;
                    if (!hidden)
                        print("\b \b");
                }
            } else if (c >= 32 && c != 127 && len < max - 1) {
                buf[len++] = c;
                if (!hidden)
                    gs_write(GS_STDOUT, &c, 1);
            }
        }
    }
}

int gs_tasks(struct gs_task_info *list, int max)
{
    return (int)call(GS_CALL_TASKS, (u64)list, (u64)max, 0);
}

int gs_tasks_with_swap(struct gs_task_info *list, int max, u64 *swapped_bytes)
{
    return (int)call(GS_CALL_TASKS_SWAP, (u64)list, (u64)max, (u64)swapped_bytes);
}

int gs_swap_info(struct gs_swap_info *info)
{
    return (int)call(GS_CALL_SWAP_INFO, (u64)info, 0, 0);
}

i64 gs_swap_area(u64 mib)
{
    return call(GS_CALL_SWAP_AREA, mib, 0, 0);
}

int gs_run(const char *path, int argc, char **argv)
{
    int id = gs_spawn(path, argc, argv);
    return id < 0 ? id : gs_wait(id);
}

/* ---- Files ---- */

int gs_open(const char *path, int mode, const char *type)
{
    return (int)call(GS_CALL_OPEN, (u64)path, (u64)mode, (u64)type);
}

int  gs_close(int fd)                          { return (int)call(GS_CALL_CLOSE, (u64)fd, 0, 0); }
i64  gs_read(int fd, void *buf, u64 len)       { return call(GS_CALL_READ, (u64)fd, (u64)buf, len); }
i64  gs_write(int fd, const void *buf, u64 len){ return call(GS_CALL_WRITE, (u64)fd, (u64)buf, len); }
int  gs_info(const char *p, struct gs_file_info *i) { return (int)call(GS_CALL_INFO, (u64)p, (u64)i, 0); }
int  gs_open_id(const u8 id[16], int mode)
{
    return (int)call(GS_CALL_OPEN, (u64)id, (u64)(mode | GS_OPEN_BY_ID), 0);
}
int  gs_open_owned(const gs_id *person)
{
    return (int)call(GS_CALL_OPEN, (u64)person, GS_OPEN_READ | GS_OPEN_OWNED, 0);
}
int  gs_info_open(int fd, struct gs_file_info *i, char *path)
{
    return (int)call4(GS_CALL_INFO, (u64)fd, (u64)i, GS_INFO_OPEN_FILE, (u64)path);
}
int  gs_read_folder(int fd, struct gs_file_info *i) { return (int)call(GS_CALL_READ_FOLDER, (u64)fd, (u64)i, 0); }
int gs_real_path(const char *path, char *out, usize size)
{
    return (int)call(GS_CALL_REAL_PATH, (u64)path, (u64)out, size);
}
int gs_jumplink(const char *target, const char *link)
{
    return (int)call(GS_CALL_JUMPLINK, (u64)target, (u64)link, 0);
}
int gs_readlink(const char *link, char *target, usize size)
{
    return (int)call(GS_CALL_READLINK, (u64)link, (u64)target, size);
}
int gs_entry_info(const char *path, struct gs_file_info *info)
{
    return (int)call(GS_CALL_ENTRY_INFO, (u64)path, (u64)info, 0);
}
int  gs_create(const char *p, const char *type){ return (int)call(GS_CALL_CREATE, (u64)p, (u64)type, 0); }
int  gs_create_folder(const char *p)           { return (int)call(GS_CALL_CREATE, (u64)p, 0, 1); }
int  gs_create_folder_type(const char *p, const char *type) { return (int)call(GS_CALL_CREATE, (u64)p, (u64)type, 1); }
int  gs_delete(const char *p)                  { return (int)call(GS_CALL_DELETE, (u64)p, 0, 0); }
int  gs_rename(const char *a, const char *b)   { return (int)call(GS_CALL_RENAME, (u64)a, (u64)b, 0); }
int  gs_rename_in_folder(const char *path, const char *name)
{
    return (int)call(GS_CALL_RENAME, (u64)path, (u64)name, GS_RENAME_IN_FOLDER);
}
int  gs_lock(const char *p, bool locked)       { return (int)call(GS_CALL_SET_LOCK, (u64)p, locked, 0); }
int  gs_set_hidden(const char *p, bool hidden) { return (int)call(GS_CALL_SET_HIDDEN, (u64)p, hidden, 0); }
int  gs_volume(struct gs_volume_info *v)       { return (int)call(GS_CALL_VOLUME, (u64)v, 0, 0); }
int  gs_box_open(const char *name, int who)    { return (int)call(GS_CALL_LETTERBOX, GS_BOX_OPEN, (u64)name, (u64)who); }
int  gs_box_close(int box)                     { return (int)call(GS_CALL_LETTERBOX, GS_BOX_CLOSE, (u64)box, 0); }
int  gs_box_post(const char *to, const void *data, u32 length)
{
    struct gs_post p = { to, data, length };
    return (int)call(GS_CALL_LETTERBOX, GS_BOX_POST, (u64)&p, 0);
}
int  gs_box_collect(int box, struct gs_message *m, u64 wait_ms)
{
    return (int)call4(GS_CALL_LETTERBOX, GS_BOX_COLLECT, (u64)box, (u64)m, wait_ms);
}

static void hex_id(char *to, const u8 *id)
{
    static const char digits[] = "0123456789abcdef";
    for (int i = 0; i < 16; i++) {
        to[2 * i] = digits[id[i] >> 4];
        to[2 * i + 1] = digits[id[i] & 15];
    }
}

int gs_app_box_name(char name[GS_BOX_NAME], const u8 *app)
{
    struct gs_user_info me;
    int err = gs_get_user(&me);
    if (err != GS_OK)
        return err;
    u8 mine[16];
    if (!app) {
        struct gs_task_info list[32];
        int n = gs_tasks(list, 32);
        for (int i = 0; i < n && !app; i++)
            if (list[i].id == me.task) {
                memcpy(mine, list[i].app, 16);
                app = mine;
            }
        if (!app)
            return GS_ERR_NOT_FOUND;
    }
    gs_app_box_name_for(name, &me.uid, app);
    return GS_OK;
}

void gs_app_box_name_for(char name[GS_BOX_NAME], const gs_id *person, const u8 *app)
{
    hex_id(name, person->b);
    name[32] = '/';
    hex_id(name + 33, app);
    name[65] = '\0';
}

int  gs_screen_open(struct gs_screen_info *i)  { return (int)call(GS_CALL_SCREEN, GS_SCREEN_OPEN, (u64)i, 0); }
int  gs_display_size(struct gs_screen_info *i) { return (int)call(GS_CALL_SCREEN, GS_SCREEN_SIZE, (u64)i, 0); }
int  gs_screen_close(void)                     { return (int)call(GS_CALL_SCREEN, GS_SCREEN_CLOSE, 0, 0); }
int  gs_screen_tucked(int task, bool tucked)
{
    return (int)call(GS_CALL_SCREEN, tucked ? GS_SCREEN_TUCKED : GS_SCREEN_UNTUCKED, (u64)task, 0);
}
int  gs_screen_show(u32 x, u32 y, u32 w, u32 h)
{
    struct gs_rect r = { x, y, w, h };
    return (int)call(GS_CALL_SCREEN, GS_SCREEN_SHOW, (u64)&r, 0);
}
int  gs_screen_pointer(const u32 *pixels, u32 hot_x, u32 hot_y)
{
    if (!pixels)
        return (int)call(GS_CALL_SCREEN, GS_SCREEN_POINTER, 0, 0);
    struct gs_pointer p = { pixels, hot_x, hot_y };
    return (int)call(GS_CALL_SCREEN, GS_SCREEN_POINTER, (u64)&p, 0);
}
int  gs_screen_pointer_at(u32 x, u32 y)
{
    return (int)call(GS_CALL_SCREEN, GS_SCREEN_POINTER_AT, (u64)x | (u64)y << 32, 0);
}
int  gs_input_open(struct gs_input_info *i)    { return (int)call(GS_CALL_INPUT, GS_INPUT_OPEN, (u64)i, 0); }
int  gs_input_close(void)                      { return (int)call(GS_CALL_INPUT, GS_INPUT_CLOSE, 0, 0); }
int  gs_input_bell(int bell)                   { return (int)call(GS_CALL_INPUT, GS_INPUT_BELL, (u64)(i64)bell, 0); }
int  gs_net_open(struct gs_net_info *i)        { return (int)call(GS_CALL_NET, GS_NET_OPEN, (u64)i, 0); }
int  gs_net_close(void)                        { return (int)call(GS_CALL_NET, GS_NET_CLOSE, 0, 0); }
int  gs_net_send(const void *f, u32 n)         { return (int)call(GS_CALL_NET, GS_NET_SEND, (u64)f, n); }
int  gs_net_receive(void *b, u32 room)         { return (int)call(GS_CALL_NET, GS_NET_RECEIVE, (u64)b, room); }
int  gs_net_bell(int bell)                     { return (int)call(GS_CALL_NET, GS_NET_BELL, (u64)(i64)bell, 0); }
int  gs_net_info(struct gs_net_info *i)        { return (int)call(GS_CALL_NET, GS_NET_INFO, (u64)i, 0); }
int  gs_safe_mode(void)                       { return (int)call(GS_CALL_INPUT, GS_INPUT_SAFE_MODE, 0, 0) == 1; }
int  gs_screen_bell(int bell)                  { return (int)call(GS_CALL_SCREEN, GS_SCREEN_BELL, (u64)bell, 0); }
u32  gs_bell_wait(u32 bells, u64 ms)           { return (u32)call(GS_CALL_BELL, GS_BELL_WAIT, bells, ms); }
int  gs_bell_ring(int task, u32 bells)         { return (int)call(GS_CALL_BELL, GS_BELL_RING, (u64)task, bells); }
int  gs_box_owner(const char *name)            { return (int)call(GS_CALL_LETTERBOX, GS_BOX_OWNER, (u64)name, 0); }
int  gs_bell_on_end(int task, int bell)        { return (int)call(GS_CALL_BELL, GS_BELL_ON_END, (u64)task, (u64)(i64)bell); }
int  gs_box_bell(int box, int bell)            { return (int)call(GS_CALL_LETTERBOX, GS_BOX_BELL, (u64)box, (u64)(i64)bell); }
int  gs_share_make(u64 bytes, struct gs_share_info *i) { return (int)call(GS_CALL_SHARE, GS_SHARE_MAKE, bytes, (u64)i); }
int  gs_share_give(int share, int task, int flags)
{
    return (int)call4(GS_CALL_SHARE, GS_SHARE_GIVE, (u64)share, (u64)task, (u64)flags);
}
int  gs_share_open(int share, struct gs_share_info *i) { return (int)call(GS_CALL_SHARE, GS_SHARE_OPEN, (u64)share, (u64)i); }
int  gs_share_drop(int share)                  { return (int)call(GS_CALL_SHARE, GS_SHARE_DROP, (u64)share, 0); }

int  gs_gpu_info(struct gs_gpu_info *i)        { return (int)call(GS_CALL_GPU, GS_GPU_INFO, (u64)i, 0); }
int  gs_gpu_open(void)                         { return (int)call(GS_CALL_GPU, GS_GPU_OPEN, 0, 0); }
int  gs_gpu_picture(const struct gs_gpu_picture *p) { return (int)call(GS_CALL_GPU, GS_GPU_PICTURE, (u64)p, 0); }
int  gs_gpu_drop(int picture)                  { return (int)call(GS_CALL_GPU, GS_GPU_DROP, (u64)picture, 0); }
int  gs_gpu_upload(int picture, const struct gs_rect *a)   { return (int)call(GS_CALL_GPU, GS_GPU_UPLOAD, (u64)picture, (u64)a); }
int  gs_gpu_download(int picture, const struct gs_rect *a) { return (int)call(GS_CALL_GPU, GS_GPU_DOWNLOAD, (u64)picture, (u64)a); }
int  gs_gpu_show(int picture, const struct gs_rect *a)     { return (int)call(GS_CALL_GPU, GS_GPU_SHOW, (u64)picture, (u64)a); }
int  gs_gpu_submit(const void *list, u32 bytes, int flags)
{
    return (int)call4(GS_CALL_GPU, GS_GPU_SUBMIT, (u64)list, bytes, (u64)flags);
}
int  gs_input_collect(struct gs_input_event *e, int max, u64 wait_ms)
{
    return (int)call4(GS_CALL_INPUT, GS_INPUT_COLLECT, (u64)e, max > 0 ? (u64)max : 0, wait_ms);
}
int  gs_sound_play(const void *samples, u32 bytes, u32 rate, u32 channels)
{
    struct gs_sound s = { samples, bytes, rate, channels, 0 };
    return (int)call(GS_CALL_SOUND, GS_SOUND_PLAY, (u64)&s, 0);
}
int  gs_sound_add(const void *samples, u32 bytes, u32 rate, u32 channels)
{
    struct gs_sound s = { samples, bytes, rate, channels, GS_SOUND_MORE };
    return (int)call(GS_CALL_SOUND, GS_SOUND_PLAY, (u64)&s, 0);
}
i64  gs_sound_left(void)                       { return call(GS_CALL_SOUND, GS_SOUND_LEFT, 0, 0); }
int  gs_sound_stop(void)                       { return (int)call(GS_CALL_SOUND, GS_SOUND_STOP, 0, 0); }
int  gs_defrag_file(const char *p)             { return (int)call(GS_CALL_DEFRAG_FILE, (u64)p, 0, 0); }
i64  gs_compact(const char *p)                 { return call(GS_CALL_COMPACT, (u64)p, 0, 0); }
int  gs_set_prefix(const char *p)              { return (int)call(GS_CALL_SET_PREFIX, (u64)p, 0, 0); }
int  gs_get_prefix(char *b, u64 len)           { return (int)call(GS_CALL_GET_PREFIX, (u64)b, len, 0); }
int  gs_get_home(char *b, u64 len)             { return (int)call(GS_CALL_GET_HOME, (u64)b, len, 0); }

/* ---- Text ---- */

struct out_buf {
    int fd;
    char data[256];
    usize len;
    int total;
};

static void flush(struct out_buf *o)
{
    if (o->len)
        gs_write(o->fd, o->data, o->len);
    o->len = 0;
}

static void put(char c, void *ctx)
{
    struct out_buf *o = ctx;
    if (o->len == sizeof(o->data))
        flush(o);
    o->data[o->len++] = c;
    o->total++;
}

static int vprint(int fd, const char *fmt, va_list ap)
{
    struct out_buf o = { fd, {0}, 0, 0 };
    vformat(put, &o, fmt, ap);
    flush(&o);
    return o.total;
}

int printf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vprint(GS_STDOUT, fmt, ap);
    va_end(ap);
    return n;
}

int eprintf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vprint(GS_STDERR, fmt, ap);
    va_end(ap);
    return n;
}

/* Formatting into memory. Always ends the text with a 0, cutting it
 * short if it won't fit; returns the length it would have had. */
struct str_buf {
    char *data;
    usize size, len;
};

static void put_str(char c, void *ctx)
{
    struct str_buf *b = ctx;
    if (b->size && b->len + 1 < b->size)
        b->data[b->len] = c;
    b->len++;
}

int vsnprintf(char *buf, usize size, const char *fmt, va_list ap)
{
    struct str_buf b = { buf, size, 0 };
    vformat(put_str, &b, fmt, ap);
    if (size)
        buf[b.len < size ? b.len : size - 1] = '\0';
    return (int)b.len;
}

int snprintf(char *buf, usize size, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}

void print(const char *s)
{
    gs_write(GS_STDOUT, s, strlen(s));
}

/* An admin without admin on, in the CLI: "Not allowed" says try addo
 * (docs/addo-spec.md). Asked once per program. */
static bool addo_would_help(void)
{
    static int known = -1;
    if (known < 0) {
        struct gs_user_info u;
        int s = gs_console(GS_CONSOLE_STATUS, 0);
        known = s >= 0 && GS_CONSOLE_MINE(s) != GS_CONSOLE_DESKTOP &&
                gs_get_user(&u) == GS_OK &&
                (u.who & (GS_WHO_ADMIN | GS_WHO_CAN_ADMIN)) == GS_WHO_CAN_ADMIN;
    }
    return known;
}

const char *gs_error_text(int err)
{
    if (err == GS_ERR_DENIED && addo_would_help())
        return "Not allowed (try addo)";
    switch (err) {
    case GS_OK:               return "OK";
    case GS_ERR_IO:           return "Disk error";
    case GS_ERR_NOT_FOUND:    return "Not found";
    case GS_ERR_EXISTS:       return "Already exists";
    case GS_ERR_NO_SPACE:     return "Disk full";
    case GS_ERR_NOT_FOLDER:   return "Not a folder";
    case GS_ERR_BAD_NAME:     return "Bad name";
    case GS_ERR_NOT_EMPTY:    return "Folder not empty";
    case GS_ERR_LOCKED:       return "Locked";
    case GS_ERR_BAD_VOLUME:   return "Not a GS/OS 64 volume";
    case GS_ERR_TOO_SMALL:    return "Disk too small";
    case GS_ERR_FOLDER_FULL:  return "Folder can't grow: disk too full";
    case GS_ERR_NO_GAP:       return "No single gap big enough yet";
    case GS_ERR_BAD_ADDRESS:  return "Bad memory address";
    case GS_ERR_TOO_MANY:     return "Too many";
    case GS_ERR_NOT_PROGRAM:  return "Not a program (needs type BIN or APP)";
    case GS_ERR_BAD_FILE:     return "Bad file number";
    case GS_ERR_NO_MEMORY:    return "Out of memory";
    case GS_ERR_NO_TASK:      return "No such task";
    case GS_ERR_BAD_CALL:     return "Bad system call";
    case GS_ERR_IS_FOLDER:    return "That's a folder";
    case GS_ERR_TOO_BIG:      return "Too big";
    case GS_ERR_DENIED:       return "Not allowed";
    case GS_ERR_NO_KEY:       return "No key pressed";
    case GS_ERR_QUIT:         return "Asked to quit";
    case GS_ERR_NOT_LISTENING: return "Doesn't answer quit requests";
    case GS_ERR_BUSY:         return "In use by another program";
    case GS_ERR_NO_MESSAGE:   return "No message came";
    case GS_ERR_BOX_FULL:     return "The letterbox is full";
    case GS_ERR_BAD_FORMAT:   return "The sound card can't play that kind of sound";
    case GS_ERR_LINK_LOOP:    return "JumpLink goes round in a circle: it leads back to itself";
    default:                  return "Unknown error";
    }
}

/* ---- Strings and memory ---- */

usize strlen(const char *s)
{
    usize n = 0;
    while (s[n])
        n++;
    return n;
}

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (u8)*a - (u8)*b;
}

int strncmp(const char *a, const char *b, usize n)
{
    for (usize i = 0; i < n; i++) {
        if (a[i] != b[i] || !a[i])
            return (u8)a[i] - (u8)b[i];
    }
    return 0;
}

char *strchr(const char *s, int c)
{
    for (; *s; s++)
        if (*s == (char)c)
            return (char *)s;
    return c ? NULL : (char *)s;
}

void strlcpy(char *dst, const char *src, usize size)
{
    usize i = 0;
    if (!size)
        return;
    for (; i + 1 < size && src[i]; i++)
        dst[i] = src[i];
    dst[i] = '\0';
}

void strlcat(char *dst, const char *src, usize size)
{
    usize n = strlen(dst);
    if (n < size)
        strlcpy(dst + n, src, size - n);
}

void *memcpy(void *dst, const void *src, usize n)
{
    u8 *d = dst;
    const u8 *s = src;
    while (n--)
        *d++ = *s++;
    return dst;
}

void *memset(void *dst, int c, usize n)
{
    u8 *d = dst;
    while (n--)
        *d++ = (u8)c;
    return dst;
}

/* Like memcpy, but the two may overlap (for sliding text along). */
void *memmove(void *dst, const void *src, usize n)
{
    u8 *d = dst;
    const u8 *s = src;
    if (d < s) {
        while (n--)
            *d++ = *s++;
    } else if (d > s) {
        d += n;
        s += n;
        while (n--)
            *--d = *--s;
    }
    return dst;
}

int memcmp(const void *a, const void *b, usize n)
{
    const u8 *x = a, *y = b;
    for (usize i = 0; i < n; i++)
        if (x[i] != y[i])
            return x[i] < y[i] ? -1 : 1;
    return 0;
}

/* ---- Paths ---- */

void path_join(char *out, usize size, const char *folder, const char *name)
{
    strlcpy(out, folder, size);
    usize n = strlen(out);
    if (n && out[n - 1] != '/')
        strlcat(out, "/", size);
    strlcat(out, name, size);
}

const char *path_name(const char *path)
{
    const char *s = path;
    for (const char *p = path; *p; p++)
        if (*p == '/' && p[1])
            s = p + 1;
    return s;
}
