/* GS/Term on the desktop (desktop-spec, "Stage 8", questions 107 and
 * 116): one for each person, a window for each of their shells. A shell
 * is opened in it as a file is in any other app: by its words, here
 * `--shell=N` for console N. Login starts it with them (`gsterm --window
 * --shell=1`, `--cli` in CLI mode); after that login, and Task Manager's
 * Shells tab, hand the running copy `--shell=N` with gs_hand_over, as
 * `open` does, and it brings that shell's window forward (or makes it). */

#ifndef GSTERM_H
#define GSTERM_H

#define GSTERM_SHELL "--shell="            /* followed by the console's number */

#endif
