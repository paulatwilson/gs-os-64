/* open: launch a program in the GUI, beside GS/Term (Phase 4, stage 6).
 *
 *     open gsedit notes.txt
 *
 * Typing a program's name at the prompt runs it in text, in that shell.
 * `open` launches it on the desktop instead: its Toolbox gives it real
 * windows, it has no console (what it prints goes nowhere), and the
 * prompt comes back at once (Paul's choices, 6 Dec 2026). The Finder
 * will launch programs the same way. The name is found as the shell
 * finds it: the name lists, then the current folder; a name with a / is
 * a path.
 *
 * Its package.info (read by the Makefile):
 *   description = Launch a program in the GUI, in its own window
 */

#include "gs.h"
#include "names.h"

static bool is_program(const char *path)
{
    struct gs_file_info info;
    if (gs_info(path, &info) != GS_OK)
        return false;
    return strcmp(info.type, "BIN") == 0 || strcmp(info.type, "APP") == 0;
}

static bool find(const char *name, char *path, usize size)
{
    if (strchr(name, '/') || strncmp(name, "Home", 4) == 0) {
        strlcpy(path, name, size);
        return is_program(path);
    }
    struct gs_names_trouble t;
    if (gs_names_find(name, path, size, &t) == GS_OK)
        return true;
    char folder[512];
    gs_get_prefix(folder, sizeof(folder));
    path_join(path, size, folder, name);
    return is_program(path);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: open PROGRAM [ARGUMENTS]\n"
               "Launches a program in the GUI, in its own window.\n");
        return 1;
    }
    struct gs_screen_info screen;
    if (gs_display_size(&screen) != GS_OK) {
        printf(C_RED "  There's no screen, so there's no desktop to open it on." C_RESET "\n");
        return 1;
    }
    char path[512];
    if (!find(argv[1], path, sizeof(path))) {
        printf(C_RED "  There's no program called \xe2\x80\x9c%s\xe2\x80\x9d." C_RESET "\n", argv[1]);
        return 1;
    }
    int id = gs_spawn_on_desktop(path, argc - 1, argv + 1);
    if (id < 0) {
        printf(C_RED "  Couldn't open \xe2\x80\x9c%s\xe2\x80\x9d: %s" C_RESET "\n", argv[1],
               gs_error_text(id));
        return 1;
    }
    return 0;
}
