/* exec: run a script of commands, one per line, as if each were typed.
 *
 *   exec "Set Up"
 *
 * The script runs in a shell of its own, so it can change folder with
 * prefix or home without changing yours. Blank lines and lines starting
 * with # are skipped. If a command fails, the script stops there and
 * says which line it was.
 *
 * Its package.info (read by the Makefile):
 *   aliases = exe
 *   description = Run a script of commands, one per line
 */

#include "gs.h"

int main(int argc, char **argv)
{
    if (argc != 2) {
        printf("Usage: exec <script file>\n");
        return 1;
    }

    struct gs_volume_info vol;
    gs_volume(&vol);
    char root[300] = "/", shell[400];
    strlcat(root, vol.name, sizeof(root));
    path_join(shell, sizeof(shell), root, "System/shell");

    char *args[3] = { "shell", "-script", argv[1] };
    int id = gs_spawn(shell, 3, args);
    if (id < 0) {
        printf(C_RED "exec: couldn't start the shell: %s" C_RESET "\n", gs_error_text(id));
        return 1;
    }
    return gs_wait(id);
}
