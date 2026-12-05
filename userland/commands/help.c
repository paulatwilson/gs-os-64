/* help: list the commands.
 *
 * Its package.info (read by the Makefile):
 *   aliases = hel
 *   description = This list
 */

#include "gs.h"

static const char *commands[][3] = {
    { "catalog",  "cat", "List a folder; -v for full details, -a for hidden files" },
    { "prefix",   "pre", "Change folder (built into the shell)" },
    { "home",     "hom", "Go to your home folder (built into the shell)" },
    { "type",     "typ", "Show what's in a file" },
    { "create",   "cre", "Make a folder; -t TYPE makes an empty file" },
    { "delete",   "del", "Delete files or empty folders" },
    { "rename",   "ren", "Rename something in the same folder" },
    { "copy",     "cop", "Copy a file" },
    { "move",     "mov", "Move a file or folder" },
    { "filetype", "fil", "Show a file's type, or change it (with a warning)" },
    { "lock",     "loc", "Protect a file from changes" },
    { "unlock",   "unl", "Allow changes again" },
    { "online",   "onl", "List disks" },
    { "tasks",    "tas", "List running tasks (or press Ctrl-T for the task menu)" },
    { "user",     "use", "Who you are; admins: user list, user add, user remove" },
    { "password", "pas", "Change your password" },
    { "access",   "acc", "See or set access: C R U D X for owner, group, everyone" },
    { "owner",    "own", "Give something a new owner (admins)" },
    { "exec",     "exe", "Run a script of commands, one per line" },
    { "newshell", "new", "Open another shell (or Ctrl-E); Ctrl-N goes to the next" },
    { "exit",     "",    "Close this shell (built into the shell)" },
    { "logout",   "log", "Log out, closing every shell (built into the shell)" },
    { "restart",  "res", "Restart" },
    { "shutdown", "shu", "Shut down" },
    { "help",     "hel", "This list" },
};

int main(void)
{
    printf("\n" C_GREY "  %-10s %-6s %s" C_RESET "\n", "Command", "Short", "What it does");
    for (usize i = 0; i < sizeof(commands) / sizeof(commands[0]); i++)
        printf("  " C_BLUE "%-10s" C_RESET " %-6s %s\n", commands[i][0], commands[i][1], commands[i][2]);
    printf("\n  Names with spaces go in quotes:  " C_WHITE "type \"Read Me\"" C_RESET "\n");
    printf("  Up and down arrows bring back earlier commands.\n");
    printf("  Ctrl-T opens the task menu; its Shells tab lists your shells.\n");
    printf("  Apps in the Apps folder run by name too, such as " C_WHITE "Defrag" C_RESET ".\n\n");
    return 0;
}
