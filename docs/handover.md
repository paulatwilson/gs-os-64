# GS/OS 64: Handover

Paste this into a new chat to carry on. Last updated 5 Dec 2026, version 0.7 plus PAN, several shells, resource forks, `exec`, memory blocks with malloc, and full-screen programs.

## The project

GS/OS 64 is Paul's hobby operating system for 64-bit ARM: a "what if" modern successor to Apple's ProDOS and GS/OS. It has its own boot loader, kernel and filesystem, with multitasking from the ground up. It runs in QEMU on Paul's M1 Mac, and the long-term target is his Raspberry Pi 400.

Read these first. They're in the GS/OS 64 Project and in Paul's folder:

- `docs/design-notes.md`: every design decision, the build plan and what's built
- `docs/README.md`: what works, how to build and run it, and how the code is laid out
- `docs/designs.html`: the approved visual mock-ups
- The live design doc: https://claude.ai/artifact/Bnp7wNc7ekD8s5BBywc2kL

## Working with Paul

- He has dyslexia. Answer simply, in short chunks with headings and bullets, never long paragraphs.
- British English, and no em dashes.
- He's the lead and makes the design calls. Produce the work, then wait for his notes. Ask before big or format-changing decisions, and offer 2 or 3 options with a recommendation.
- He wants root causes fixed, not workarounds.
- Be honest about what isn't known or doesn't work.
- He knew nothing about OS development at the start, so explain new ideas plainly the first time.
- Keep GS/OS 64 its own thing, retro GS/OS in spirit, not a copy of macOS, Windows or Linux. "Like Unix, but our own way" is a common steer.

## Where things live

- **Source on Paul's Mac:** `~/Documents/dev.nosync/gs-os-64` (connected through the desktop app). This is the master copy.
- **Build and run on the Mac:** `make run`. `make new-disk` starts a fresh disk. Paul quits QEMU with Ctrl-A then X.
- **Mac tools:** Homebrew `qemu`, `llvm` and `lld`.
- **Remote writes:** device_commit_files won't write `Makefile` by name. Either commit it as `Makefile.txt` and `mv -f` it, or send it in a bundle (below), where `cat` over it works.
- **Replacing existing files:** device_commit_files refuses files this chat hasn't read, and tar can't replace them (deleting isn't allowed). What works: commit a `.tgz` bundle into `build/`, unpack it to a scratch folder with device_bash, then `cat new > old` for each file.
- **Before writing:** check `git status` and file times on the Mac. Another session may be working there too; merge rather than overwrite.
- **Deleting on the Mac:** needs `device_request_delete_permission` first.

## Keeping things in step

After each change:

1. Build and test in QEMU in the cloud workspace. Clone the Mac folder into the workspace if it isn't there.
2. Copy the changed files to Paul's Mac.
3. Update `README.md` and `docs/design-notes.md` on the Mac and in the Project.
4. Update the live design doc to match.

## Testing in the cloud workspace

- QEMU: `qemu-system-aarch64 -M virt -cpu cortex-a76 -m 512M -display none -monitor none -serial stdio -global virtio-mmio.force-legacy=false -drive file=DISK,format=raw,if=none,id=hd0 -device virtio-blk-device,drive=hd0 -bios build/loader.bin`
- Drive it by writing keystrokes to the serial port from a small Python script, with pauses between lines.
- On the Mac itself, QEMU runs too (`/opt/homebrew/bin/qemu-system-aarch64`). Use a test disk outside the project, e.g. `make DISK=/path/test.img /path/test.img`, so Paul's `hard-disk.img` isn't touched by tests.
- To test a full-screen program over serial, the driver script must answer the size question: when `ESC [6n` appears in the output, write back `ESC [40;120R`. With no answer the kernel waits 300 ms, then uses 24 by 80 and stops asking after two misses.
- A fresh disk asks setup questions: user name, password twice, colour (1 to 6), mode (1 CLI). Then it shows the normal login.
- To test against a copy of a disk, rename `hard-disk.img` aside, run `make`, then put it back. A copied disk looks newer than everything, so `touch -d 2020-01-01` it before `make` or nothing updates.

## What's built (version 0.7)

- **Phases 1 to 3 of the build plan:** boot, memory protection, preemptive multitasking, our boot loader, virtio disk, the GSFS filesystem with forks and fragmentation handling, user-mode programs, system calls, libgs, init, login with first-time setup, the shell, commands, the Ctrl-T task menu, Tidy and the Defrag app.
- **Shell:** up/down history, moving along the line (Left, Right, Home, End, Delete) and Tab completion. Tab completes commands, files, `Home` and `/Hard Disk`; Tab twice lists the choices.
- **Access:** C R U D X for owner, group and everyone, stored in the 16-bit field.
  - Disk format version 2. Version 1 disks are upgraded automatically by the kernel and `mkvol`.
  - Shown by `cat -v` and set with `access`.
  - Letter parsing is shared in `common/include/access_text.h`.
- **Users:** `System/Users` is a public list of names. Each home has `Apps`, `Desktop`, `Documents` and `Startup`.
- **Apps:** `/Apps` is admin-installed and for everyone; `Home/Apps` is personal.
- **Commands:** `System/Commands` are locked by default. `mkvol add` unlocks, updates and relocks them.
- **Several shells (after 0.7):** up to 7, each on its own console with a 16 KB output record that's replayed on switching.
  - `newshell` or Ctrl-E opens one; Ctrl-N goes to the next (Ctrl-Tab arrives as plain Tab over a terminal, so it waits for the Pi keyboard driver).
  - `exit` closes one shell; `logout` closes all. Login runs the session and opens and closes consoles.
  - The Ctrl-T menu has three tabs: Tasks, Shells, Activity. Shells: Return switches, N new, S stops.
  - Kernel side: `kernel/core/console.c` and the `GS_CONSOLE_...` ops in `gs_api.h`.
- **PAN (after 0.7, from another session):** own memory map and ASID per program; the kernel touches program memory only via `copy_from_user` / `copy_to_user`. QEMU runs a Cortex-A76; code is still built for the A72.
- **Resource forks:** `GS_OPEN_RESOURCE` on `gs_open`. `copy` copies both forks; `cat -v` shows both forks' total size.
- **Tab after `prefix`/`pre`:** offers folders only.
- **`exec`:** a separate program that runs `shell -script FILE`. Folder changes stay inside the script; the first failing line stops it.
- **Memory blocks and malloc (5 Dec 2026):** groundwork for a text editor.
  - `GS_CALL_NEW_MEMORY` / `GS_CALL_FREE_MEMORY` (34, 35): whole-page blocks between `HEAP_BASE` and `HEAP_END` (`mmu.h`), each followed by a guard page. Kernel side: `kernel/core/memory.c`, plus `mmu_unmap`.
  - libgs `userland/lib/memory.c`: `malloc`, `calloc`, `realloc`, `free`. 12 sizes up to 32 KB from doubling pools; bigger pieces get their own block.
  - Limits: 512 blocks per program; the system keeps 2 MB free.
  - `page_alloc` now starts its search at the first free page (it was very slow with memory nearly full).
- **Full-screen programs (5 Dec 2026):** `GS_CONSOLE_FULL_SCREEN` and `GS_CONSOLE_SIZE`.
  - A full-screen program's output isn't recorded; on switching back it's sent `GS_KEY_REDRAW` (Ctrl-L). Leaving full-screen, or ending, redraws the console from its record.
  - The kernel asks the terminal its size (`ESC [6n`) and picks the answer out of the keys; after two unanswered questions it stops asking.
  - libgs `userland/lib/screen.c`: `gs_full_screen`, `gs_move_to`, `gs_clear_screen`, `gs_clear_line`, `gs_show_cursor`, `gs_screen_size`, `gs_get_key` (arrow keys etc. as `GS_KEY_...` values in `gs.h`). Also `memmove`.
  - "Program stopped" messages now go through `console_note`, so they're recorded on the program's own console.
- **File types:** about 100 in `disk/file-types.txt`, with a MIME column (extensions and MIME from Apache `mime.types`, Apache 2.0; not freedesktop, which is GPL). SYS (system and background tasks, not run by name), BIN, APP, EXEC (scripts, run by name), DAT (unknown), plus TXT, MD, PNG and so on. The list is `System/File Types` (from `disk/file-types.txt`). Detection (header, then extension, then text, then DAT) is in `common/filetypes.c`, shared by libgs and `mkvol`. `filetype` shows or changes a type; `GS_CALL_SET_TYPE` (36) needs U. The header rule is enforced by `filetype`, not the kernel.

## Open items and ideas

- **Next step for this session: build the Toolbox.** Spec: `docs/toolkit-spec.md` (draft 1). One library of managers (Event, Window, Menu, Control, Dialog, TextEdit, Standard File) with a text back end now and a graphics one in Phase 4. Programs are written once; text is a cut-down version that ignores what it can't do.
  - Follow the spec's build plan in order: screen grid and Event Manager, Window, Menu, Controls and Dialogs, then move Ctrl-T onto it, then TextEdit, then Standard File.
  - Before starting, ask Paul the four "For Paul to decide" questions at the end of the spec, one at a time.
  - Paul is designing the editor in another session, against this spec. Don't build the editor here.
- **Next big step after that:** Phase 4, the desktop (graphics, font, startup screen, windows, Finder).
- **Text editor (being designed in another session):** it will be built on the Toolbox. Paul chose to write GS/OS 64's own editor rather than port Vim (Vim needs a full Unix C library) or a small Unix editor like kilo.
  - Agreed direction so far: a small full-screen editor in GS/OS style, friendly rather than modal (no Vim-style modes), with a menu or shortcut bar shown on screen. Maybe 1,000 to 2,000 lines. It could later become the desktop's text editor in Phase 4.
  - Start by sketching the design (screen layout, keys, how files are opened and saved, name, where it lives: a command or an APP) as 2 or 3 options with a recommendation, for Paul to review before any code.
  - The building blocks are ready: `malloc`/`free`/`realloc`, `memmove`, `gs_full_screen`, `gs_move_to`, `gs_clear_screen`, `gs_clear_line`, `gs_show_cursor`, `gs_screen_size`, `gs_get_key` and `GS_KEY_...` values (see `userland/include/gs.h`).
  - It must handle `GS_KEY_REDRAW` (Ctrl-L) by drawing the whole screen again, and call `gs_screen_size` then too.
  - Things to think about: files are written whole when closed (`GS_OPEN_WRITE` replaces contents on close, up to `WRITE_MAX`), so saving is simple; there's no way yet to know if the terminal is resized except Ctrl-L.
- **Done (5 Dec 2026): shell arrow-key tidy-up.** The shell's `read_line` now uses `gs_get_key`, so key decoding lives in one place. Tested in QEMU on a test disk: history, Tab completion (and Tab twice), backspace, Ctrl-C, Esc, an `exec` script, and fast typing.
  - Paul then chose cursor movement in the shell: Left, Right, Home, End and Delete now work, typing and backspace work mid-line, and Tab completes the word before the cursor, keeping the rest. Tested in QEMU, including what the screen shows.
  - Long lines that wrap onto more rows now edit properly: the shell asks the screen width at each prompt, works out the row and column of every position, and moves up and down rows as needed. All drawing goes through one `update` function that redraws from the first change. Letters like é (several bytes in UTF-8) count as one. Tested at 20 and 120 columns.
  - Test driver tip: the kernel sends the size question a byte at a time, so look for `ESC [6n` in all the output so far, not in each read (otherwise answers are missed and the kernel stops asking).
  - Still not handled: if a program leaves the cursor mid-row (output with no final newline), the prompt starts mid-row and wrapped-line moves are off. Wide characters (emoji, Chinese) count as one column, not two.
- **Commands designed but not built:** `format`, `desktop` (both best left until Phase 4).
- **Mock-ups:** the desktop mock-up in `designs.html` is an early sketch that's partly superseded.
- **Paul's CLI list:** several shells was the last item on it.
- **Version number:** not yet bumped for the work since 0.7; ask Paul if it should be 0.8.
- **Git:** everything is committed as of 00:48 on 5 Dec ("Update to the file types"): the file types, the shell line editing (including long lines that wrap) and the Toolbox spec.
- **Testing tip:** a throwaway `ticker` program (prints a line every 0.3 s) is handy for testing background output. It isn't in the source; build it by hand and `mkvol add` it to a test disk.
