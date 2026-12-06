/* claimtest: TEST ONLY, not kept.
 *   claimtest FILE...    claim each, show its id, hold until Return
 *   claimtest -w FILE    save "changed" over it now
 *   claimtest -W FILE    start saving over it, wait for Return, then finish
 *   claimtest -many      make c0..c69 and claim until refused
 *   claimtest -tasks     list your programs with their app ids
 *   claimtest -set FILE NAME VALUE   open a settings file, set one line,
 *                        wait for Return, then save (two copies at once)
 *
 * Its package.info (read by the Makefile):
 *   description = Test: hold claims until Return
 */

#include "gs.h"
#include "settings.h"

static void wait_return(const char *what)
{
    printf("%s Press Return.\n", what);
    char line[8];
    gs_read_line(line, sizeof(line), false);
}

static void save(const char *path, bool slow)
{
    int fd = gs_open(path, GS_OPEN_WRITE, NULL);
    if (fd < 0) {
        printf("open %s: %s\n", path, gs_error_text(fd));
        return;
    }
    gs_write(fd, "changed\n", 8);
    if (slow)
        wait_return("Saving, not finished.");
    int err = gs_close(fd);
    printf("save %s: %s\n", path, err ? gs_error_text(err) : "saved");
}

/* Opens the settings file first, so a save from another copy lands while
 * this one still has the old lines. */
static void set_one(const char *path, const char *name, const char *value)
{
    gs_settings *s = gs_settings_open_file(path);
    int err = gs_settings_set_text(s, name, value);
    printf("set %s = %s: %s\n", name, value, err ? gs_error_text(err) : "ok");
    wait_return("Not saved yet.");
    err = gs_settings_save(s);
    printf("save %s: %s\n", path, err ? gs_error_about(path, err) : "saved");
    gs_settings_close(s);
}

int main(int argc, char **argv)
{
    if (argc == 5 && !strcmp(argv[1], "-set")) {
        set_one(argv[2], argv[3], argv[4]);
        return 0;
    }
    if (argc == 3 && (!strcmp(argv[1], "-w") || !strcmp(argv[1], "-W"))) {
        save(argv[2], argv[1][1] == 'W');
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "-tasks")) {
        struct gs_task_info list[32];
        int n = gs_tasks(list, 32);
        for (int i = 0; i < n; i++) {
            printf("%3d %-16s app ", list[i].id, list[i].name);
            for (int b = 0; b < 16; b++)
                printf("%02x", list[i].app[b]);
            printf("\n");
        }
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "-many")) {
        char name[32];
        int n = 0, err = 0;
        for (int i = 0; i < 70 && !err; i++) {
            snprintf(name, sizeof(name), "c%d", i);
            int fd = gs_open(name, GS_OPEN_WRITE, "TXT");
            gs_close(fd);
            if (!(err = gs_claim(name, false)))
                n++;
        }
        printf("held %d claims, then: %s\n", n, err ? gs_error_text(err) : "ok");
        wait_return("Holding.");
        return 0;
    }
    for (int i = 1; i < argc; i++) {
        struct gs_file_info info;
        int ierr = gs_info(argv[i], &info);
        int err = gs_claim(argv[i], false);
        printf("%s: %s", argv[i], err ? gs_error_text(err) : "claimed");
        if (!ierr) {
            printf("  id ");
            for (int b = 0; b < 16; b++)
                printf("%02x%s", info.id[b], b == 3 || b == 5 || b == 7 || b == 9 ? "-" : "");
        }
        printf("\n");
    }
    wait_return("Holding.");
    return 0;
}
