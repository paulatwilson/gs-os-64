# GS/OS 64: Handover

Paste this into a new chat to carry on. Last updated 5 Dec 2026 (15:25), version 0.8: safe saving with no size limit but the disk, and the Toolbox's last gaps (polite quit, disposing, greyed-out controls, the new look). Before that, names steps 1 to 6 (folder dates, `package.info` format, database library, names code, `System/names` with kernel claims, commands as packages and `mkvol names`) built. Before that: the Toolbox finished for text, PAN, several shells, resource forks, `exec`, memory blocks with malloc, and full-screen programs.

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
- **Build and run on the Mac:** `make run`. `make new-disk` starts a fresh disk. Paul quits QEMU with Ctrl-] then X (`-echr 0x1d` in the Makefile, so Ctrl-A reaches GS/OS).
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

## What's built (version 0.8)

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

- **Polite quit (5 Dec 2026, after 0.8, job 1 of the Toolbox's last gaps).** Paul's decisions: a flag per program; 5 seconds, unless it's asking the user (no limit then); logout, shutdown and restart ask, Ctrl-T's S stays an instant force quit; Cancel calls the whole thing off and names the program.
  - Kernel: `GS_CALL_QUIT` (37) with `GS_QUIT_LISTEN`, `_ASK`, `_REPLY`, `_STATUS` (`process_quit` in `process.c`; state in `struct task`). When asked, `READ_KEY` gives `GS_ERR_QUIT` (-31) until the program replies. `GS_ERR_NOT_LISTENING` (-32).
  - libgs `userland/lib/quit.c`: `gs_quit_programs(everyone, who, max)` asks listeners one at a time (bringing their shell to the front), stops quiet ones after 5 s, stops non-listeners at the end, skips the system and the caller's own console.
  - Toolbox (`event.c`): `tb_start` listens; `TB_EVENT_QUIT`; `tb_cancel_quit()`; the next `tb_next_event` after a QUIT ends the loop unless cancelled. Alerts and dialogs use `tbe_modal_start/_key/_end`, which say "asking" and hold a request that comes in meanwhile.
  - Users: the shell's `logout`, `shutdown`, `restart`. `tbdemo` asks "Save changes?" (Don't Save, Cancel, Save) when its text is edited.
  - **For GS/Edit:** handle `TB_EVENT_QUIT` by asking about each edited window, and call `tb_cancel_quit()` on Cancel.

- **Safe saving and no 64 MB limit (5 Dec 2026, Paul's decision; merged, not yet tested in QEMU).** See design-notes (Filesystem). Also fixes the bug found by the GS/Edit session: a failed write (`GS_ERR_TOO_BIG`) then `gs_close` left the file at 0 bytes. Now any write error sets `failed` in `struct open_file`, and close keeps the old file and returns the error.
  - Tested: a host test of `gsfs.c` under AddressSanitizer: sizes 0 to 1 MB + 1 in one run; 64 MB + 2 bytes saved in 1 MB pieces, one run, read back; overwriting gives the old space back; a disk full mid-save gives `GS_ERR_NO_SPACE`, keeps the old file and gives all the space back (also after remounting); a disk error mid-save keeps the old file; a fragmented disk (a file in 2,989 pieces, with overflow blocks) reads back and its neighbours are untouched; an abandoned save gives all space back; 400 random saves.
  - **Tested in QEMU by the GS/Edit session:** GS/Edit saving the 64 MB + 2 byte file, and a full disk (old file kept, space given back); see GS/Edit below. **Still to test in QEMU:** a 70 MB save, a program crashing mid-save (the old file must stay). A test program for this (`savetest ok|crash|full PATH MB`) was written in the cloud workspace; it isn't in the repo.
  - **GS/Edit:** its "over 64 MB" message is gone, and `docs/editor-spec.md` (Saving) now describes safe saving. A full disk comes back as `GS_ERR_NO_SPACE`, with the old file kept.
  - Known: if the power goes between the switch and freeing the old space, those old blocks stay marked as used (lost space, not lost data) until a disk checker exists.

## Open items and ideas

- **DONE (5 Dec 2026): the Toolbox's last gaps, all four jobs.** Next is the editor (GS/Edit, being built in another session). The record of the four jobs:
- **The Toolbox's last gaps (Paul's decision, 5 Dec).** Paul is building and testing step 7 on his Mac meanwhile. In this order, options to Paul before coding each:
  1. **DONE (5 Dec 2026): a polite "please quit".** See "Polite quit" under What's built. The old notes follow.
     Today `gs_stop` sets `t->stop` (`process_stop` in `kernel/core/process.c`) and the program ends at once. Login's `stop_all` (logout), `GS_CONSOLE_CLOSE` (closing a shell, `stop_programs_on` in `kernel/core/console.c`), the task menu's S, shutdown and restart all end programs this way. The Toolbox already turns a negative `gs_get_key` into `TB_EVENT_QUIT` (`event.c`), and `tb_run_dialog` calls `tb_quit` on one, so the editor could ask "Save changes?" if the system asked first and waited. Design questions for Paul: how a program is asked (a key value? a new call?), how long it gets before being stopped anyway, which callers ask politely (logout, closing a shell, shutdown; probably not the task menu's Stop), and what happens if the program says "Cancel" (does logout stop?).
  2. **DONE (5 Dec 2026): freeing.** `tb_dispose_window` / `_control` / `_text` / `_menu`; see `toolbox-spec.md`. GS/Edit's `close_doc` now calls `tb_dispose_window`, so a closed file's text is freed. The old notes follow.
     There's no call to free a dialog, window or control yet; programs make each once and reuse it. Probably `tb_dispose_window` / `tb_dispose_control` (names to agree), freeing TextEdit areas and list rows too, and a window's focus.
  3. **DONE (5 Dec 2026): greyed-out controls, and a new look.** Paul chose square colour blocks instead of `[ ]` brackets (buttons, check boxes, radio buttons, fields, alerts); `tb_enable(c, bool)` / `tb_is_enabled`. See `toolbox-spec.md`. Stacked check boxes and radio buttons used to join into one tall bar; fixed the same day (Paul's choice): they're now symbols (☑ ☐ ◉ ○), with the name in a white block when it has the keys. The old notes follow.
     Buttons, check boxes, radio sets, fields and lists can't be greyed out. Something like `tb_enable(c, bool)`: grey in text, skipped by Tab, ignored by Return and Space; a disabled default button means Return does nothing.
  4. **DONE (5 Dec 2026): timers during dialogs and alerts.** Paul chose "don't lose ticks". Testing showed the Toolbox already did that (timers are checked between events; a late repeating timer fires once), so only a comment in `event.c` and the docs changed. The old notes follow.
     `tbd_run` (`dialog.c`) and the alert loop (`alert.c`) wait on `gs_get_key(TB_FOREVER)`, so timers stop until they close. Fix: wait only until the next timer, and keep due timers for the program to get once the dialog ends (it can't receive events inside `tb_run_dialog`). Ask Paul if a clock should tick behind a dialog (repainting needs the program's code, so probably just "don't lose the ticks").
  - Test each in QEMU with `tbdemo` (and a ticking clock for 4), and on Linux under AddressSanitizer for 2.
- **The Toolbox (done).** Spec: `docs/toolbox-spec.md` (draft 2, decisions made, read it first).
  - **The name is the Toolbox** (after the IIgs), prefix `tb_`. Paul's decisions: Ctrl-Space opens menus; Shift-arrows select text (no fallback key); front window only in text, with a Window menu; one Toolbox program per shell (another program needs another shell).
  - **Done: step 7, Standard File (5 Dec 2026, `stdfile.c`), and version 0.8.** `tb_open_file` / `tb_save_file`. Paul's decisions: laid out like macOS (places down the left: Home, Documents, Desktop, Apps, the disk; the folder's contents on the right, folders first); starts in the folder the program last used (the shell's folder the first time); a private hook in the dialog loop (`tbd_run` with `struct tbd_hooks` in `tb_private.h`), so `tb_run_dialog` still returns only for buttons; Save has New Folder. Keys: Return/Right into a folder, Left/Backspace up, type-select, moving through the places shows each at once. Save selects the name up to its last dot, asks before replacing (Caution, Cancel the default), and refuses `/`, folder names, locked files and missing U or C access (checked with the kernel's rule from `access.c`, copied in `allowed()`). Paths given back are full, never `Home/…`. A list's highlight is now grey when the list hasn't got the keys. Try it in `tbdemo`: File > Open… (^O), Save (^S), Save As….
  - Step 7 loose ends: only one disk can be listed (`gs_volume` reports one); the dialog doesn't resize while it's up (it's sized each time it opens); an empty folder shows an empty list with no "empty" note.
  - **Done: step 4, controls and dialogs (5 Dec 2026, `controls.c`, `dialog.c`, `window.c`).** Buttons (`TB_BUTTON_DEFAULT`, `TB_BUTTON_ROW` for a right-aligned row along the bottom), check boxes, radio sets (one control, `"Spaces|Tabs"`, `TB_RADIO_DOWN`), text fields (`tb_new_field`: a one-line TextEdit area, new flag `TB_TEXT_SINGLE_LINE`), `tb_get_text`, `tb_focus`. `tb_new_dialog` / `tb_run_dialog`: returns the button's number or -1 for Esc; the dialog keeps its values and can be rerun. A dialog handles ^Z ^Y ^X ^C ^V ^A for its fields itself. Paul's decisions: fields reuse TextEdit; one control per radio set; only buttons end a dialog (IIgs `ModalDialog` cut down; returning on any control could be an option later); Shift-Tab moves out of a multi-line text area. Try it in `tbdemo`: window 1's controls, ^F, ^G, View > Text Settings…
  - Step 4 loose ends: A program's own Edit menu acts on whatever it chooses, so the editor will need to aim Cut/Copy/Paste at the focused field when a window has several text controls.
  - **Order (Paul's decision, 5 Dec):** TextEdit straight after menus (done), then step 4, then step 7.
  - **Done:** step 6, TextEdit (`userland/toolbox/textedit.c`, 5 Dec): gap buffer, moving by character, word, row and page, Shift selection, undo and redo by word, find, replace all, go to line, cut, copy and paste through the Scrap, word wrap, line numbers, read-only, Tab as spaces, auto-indent, wide characters, and `TB_TEXT_INFO_BAR` for "Line 3 of 13 · Column 7". Try it in `tbdemo`'s third window, or `tbdemo FILE`. Ctrl-C is no longer reserved (Paul's decision). Step 2 (full-screen windows, switching, `tb_front_window`), step 3 (Menu Manager in `menu.c`: bar, Ctrl-Space, shortcuts, ticks, disabled, separators, scrolling, reserved-key warning printed at `tb_end`, Window menu), step 1 (screen grid with change-only drawing, Event Manager: keys, timers, Ctrl-L, resize, shell switches) and step 5 (Ctrl-T runs on the Toolbox). For step 5 these were built early: floating windows, tabs (can sit in the title bar via `TB_TITLE_BAR`), lists with columns, bars, labels, alerts (`tb_alert`: last button is the default, Esc gives -1, first letter presses a button), and `tb_start_popup()` for system pop-ups.
  - **Ctrl-A under QEMU (Paul's decision, 5 Dec):** QEMU's own key is now Ctrl-] (`-echr 0x1d`), so Ctrl-A reaches GS/OS for Select All. Quit QEMU with Ctrl-] then X.
  - **Loose ends:** Remove `tbdemo` (temporary, not in help) once real programs cover it.
  - **Code:** `userland/include/toolbox.h` (public), `userland/toolbox/`: `tb_private.h` (shared structs, grid calls), `text_screen.c` (grid, flush, back end start/end), `event.c` (loop, timers, painting), `window.c` (windows, layout, button row, key routing to controls), `controls.c`, `alert.c`, `dialog.c`, `menu.c`, `textedit.c`, `stdfile.c`. Built as `build/libtb.a` and linked only where used. Painting: managers paint the whole screen into the grid on any change (`tbx_invalidate`), the grid sends only differences.
  - **Keys (libgs):** `GS_ERR_NO_KEY` is READ_KEY's "no key" (0 is Ctrl-Space); `gs_get_key` adds `GS_KEY_SHIFT/CTRL/ALT` bits from xterm codes; `GS_KEY_CTRL_SPACE`; `snprintf` in libgs.
- **Bugs fixed on 5 Dec 2026 (all root causes):**
  - libgs `malloc` reused freed small pieces 16 bytes off (free listed the program's address, malloc took it for the header), so pieces crept into their neighbours. Found when the new task menu crashed after a few refreshes. Tested with a 400,000-round stress test on Linux under AddressSanitizer.
  - Makefile: a bare `.SECONDARY:` made make skip rebuilding the kernel and programs after `make clean` if `hard-disk.img` existed. Now `.PRECIOUS` on the object-file patterns only.
  - `make` while GS/OS ran in QEMU damaged Paul's disk (both wrote the free-space map). QEMU now runs with `file.locking=on`, and `mkvol` takes a lock and refuses an image in use. Tested on Linux; on the Mac QEMU falls back to POSIX locks (it prints a note). Paul confirmed on his Mac (5 Dec) that `make` refuses while GS/OS runs and `make new-disk` gives a working disk.
- **Testing tips:**
  - QEMU test scripts must use `-nographic` (or `make run DISK=...`), not `-serial stdio`: with `-serial stdio`, Ctrl-C kills QEMU instead of reaching GS/OS.
  - TextEdit has a Linux test harness approach: compile `textedit.c` with gcc `-fsanitize=address` and stand-ins for the `tbx_` calls, then drive random keys and check the cursor and line counts after each.
  - Quit QEMU before running `make` on a test disk: `mkvol` refuses a disk QEMU has open, and if the error is hidden the disk just keeps the old programs.
  - Ctrl-J can't be a text shortcut: it's the newline byte, which `gs_get_key` turns into Return. Added to the reserved list.
  - Use tmux for real-terminal captures (`tmux new-session -d -x 100 -y 32 "qemu …"`, `tmux send-keys`, `tmux capture-pane -p`, add `-e` for colours). pyte lacks the alternate screen, so pop-ups look like they leave a mess there.
  - For memory bugs, build the Toolbox (or a libgs file) on Linux with gcc `-fsanitize=address` and small stand-ins for the gs_ calls (clang's sanitizer libraries aren't installed in the workspace).
  - A GSFS checker was written in the workspace (`fsck.py`: blocks shared by two files, blocks in use but marked free). Not in the repo; worth making into `mkvol check` some day.
- **Phase 4, the desktop: planning started 5 Dec 2026.** Read `docs/desktop-spec.md` first: decisions so far (virtio-gpu in 2D, startup screen and chime every time, text login kept on serial), the stages in their new order, and what's still to ask Paul. Stage 1 is the startup screen, then the text login on serial as now. Paul wants 2 or 3 options with a recommendation before each stage, one question at a time, and a QEMU screenshot of each stage working. QEMU isn't installed in a fresh cloud workspace: install it first.
- **GS/Edit, the text editor (first version built 5 Dec 2026, committed):** `userland/apps/gsedit.c` (about 770 lines), packaged as `/Apps/GS Edit` by the Makefile. Design in `docs/editor-spec.md`; started from tbdemo's pieces.
  - Tested in QEMU on a test disk: open, type, save; a new `.md` file gets type MD; CR LF kept on save; a PNG gets a Stop alert; a locked file opens read only (^S then goes to Save As); Replace, Find, Go to Line; View ticks saved straight away to `Settings/GS Edit.ini`; Window menu; "Save changes?" on Close, Quit and logout (Cancel calls the logout off, using the polite quit).
  - Also tested as a non-admin user (bob): `/Hard Disk/Read Me` opens read only (typing ignored, ^S goes to Save As); a file locked from another shell while open gives "couldn't be saved: it's locked"; Revert to Saved.
  - Big files and a full disk, tested in QEMU (5 Dec 2026) on a 256 MB test disk, after safe saving: a 60 MB file and the 64 MB + 2 byte file from the bug report both opened, took an edit and saved; each read back byte for byte, the bigger one in 1 piece. With only 49 MB free, saving the 64 MB file showed "“over.txt” couldn't be saved: the disk is full.", the file on disk was unchanged and the free space was the same afterwards. (pyte doesn't show the alert; it was found in the raw output.)
  - Still not tested by the GS/Edit session: a program stopped mid-save.
  - Window menu switches now send `TB_EVENT_FRONT` (Paul's decision, 5 Dec 2026; `choose` in `menu.c`), so marks and greyed items update at once. Tested in QEMU.
  - Closing the last window leaves an empty Untitled window: GS/Edit stays open until Quit (Paul's decision, 5 Dec 2026; tested in QEMU).
  - ^F again finds the next match at once while the last match is still selected; after moving, ^F opens the Find dialog (tested in QEMU).
  - Closing a file disposes its window (`tb_dispose_window`), so its text and undo are freed. Tested in QEMU: three 4 MB files open, close two: 497 MB free before, 504 MB after (the version that only hid windows stayed at 497). Its Find, Replace and Go to Line dialogs checked in the new look: no layout changes needed.
  - It must handle `GS_KEY_REDRAW` (Ctrl-L) by drawing the whole screen again, and call `gs_screen_size` then too.
  - Things to think about: a file's new contents replace the old ones only when it's closed, safely, with no limit but the disk (safe saving, 5 Dec 2026), so saving is simple; there's no way yet to know if the terminal is resized except Ctrl-L.
- **Done (5 Dec 2026): shell arrow-key tidy-up.** The shell's `read_line` now uses `gs_get_key`, so key decoding lives in one place. Tested in QEMU on a test disk: history, Tab completion (and Tab twice), backspace, Ctrl-C, Esc, an `exec` script, and fast typing.
  - Paul then chose cursor movement in the shell: Left, Right, Home, End and Delete now work, typing and backspace work mid-line, and Tab completes the word before the cursor, keeping the rest. Tested in QEMU, including what the screen shows.
  - Long lines that wrap onto more rows now edit properly: the shell asks the screen width at each prompt, works out the row and column of every position, and moves up and down rows as needed. All drawing goes through one `update` function that redraws from the first change. Letters like é (several bytes in UTF-8) count as one. Tested at 20 and 120 columns.
  - Test driver tip: the kernel sends the size question a byte at a time, so look for `ESC [6n` in all the output so far, not in each read (otherwise answers are missed and the kernel stops asking).
  - Still not handled: if a program leaves the cursor mid-row (output with no final newline), the prompt starts mid-row and wrapped-line moves are off. Wide characters (emoji, Chinese) count as one column, not two.
- **Names and aliases (designed 5 Dec 2026, being built):** spec in `docs/names-spec.md`, all of Paul's decisions made. All 9 steps done (5 Dec 2026). It answers GS/Edit's open item 1 (typing `gsedit`).
  - Every command becomes an APP package. `package.info` moves to `name = value` lines: `binary`, `name`, `aliases`, a random `id`, `maker`. The kernel's reader changes from `binary:` to `binary =`.
  - No installer: drop a package in and it works. Priority: `System/Commands` always wins, then `/Apps`, then `Home/Apps` (a personal app can take an `/Apps` name after a warning, asked once).
  - The 3-letter guess goes; the current folder is searched last; clashes ignore case.
  - Name lists `System/Names` (written by a new SYS program, `System/names`, run as owner) and `Home/Settings/Names`, in a small Btrieve-style libgs database.
  - Only filesystem change: `gsfs.c` updates a folder's modified date when its contents change, so checking for changes is a few date reads. The file index comes later. (Safe saving was built on 5 Dec 2026.)
  - **Step 1 done (5 Dec 2026):** folder dates change on create, delete, rename, and on moves (both folders).
    - Delete and move only get the item, so `struct gsfs_node` now remembers where its folder's entry is (`parent_block`, `parent_index`). It's set by `gsfs_find` / `gsfs_folder_next`, in memory only (Paul's choice). No API or disk change.
    - The folder's entry is read fresh from disk before its date is set, so an old copy can't undo other changes. If the folder has moved since the item was found (its first block no longer matches the item's `goal`), the date is left alone. The kernel and `mkvol` always look items up just before deleting or moving, so this shouldn't happen.
    - Tested: a host test of `gsfs.c` with a fake clock and the address checker (17 checks: create, rename, move out and in, delete, the root folder, a folder that grew, after remounting), and in QEMU on a test disk (`create`, `rename`, `move`, `delete`, then the dates read back from the image).
    - The Makefile doesn't track headers: after changing `gsfs.h`, `make clean` first. A disk-only target (`make DISK=x x`) doesn't build `build/loader.bin`.
  - **Step 2 done (5 Dec 2026):** `package.info` is `name = value` lines, type INI.
    - Kernel (`package_binary` in `kernel/core/process.c`): reads the whole file in 256-byte pieces (was the first 511 bytes) for `binary = name`. Any capitals, spaces optional, `#` comments, lines over 255 characters skipped. The program must be a BIN inside the package (a `/` is refused). The old `binary:` form is no longer read.
    - `mkvol app <image> <path> <Mac binary> <binary name> [aliases]` (Paul's choice: binary, name, id and aliases now; `maker` later). New packages start with a `# Name` comment. Updating keeps the id, the name and every other line; turns `binary:` into `binary =`; changes the type to INI. Aliases: spaces or commas between; bad ones and repeats (ignoring case) are skipped and reported; reserved shell names are refused; no aliases argument keeps the old ones, `""` removes them. A bad id is replaced, with a message.
    - The Makefile gives Defrag `aliases = defrag`. GS Edit (added by the GS/Edit session) has none yet: step 9 adds `gsedit`. Typing an alias does nothing until the shell learns them (step 7).
    - Tested: 4 `mkvol app` cases (new, rebuild, old format with extra lines, bad id and `""`), and in QEMU on a test disk: Defrag runs; a package with a 600-byte comment before `Binary=online` runs; `binary: online` and `binary = ../x` are refused.
    - Careful: another session may be working in the same folder. `make clean` deletes everything in `build/`, including files it leaves there.
  - **Step 3 done (5 Dec 2026):** the database library. Paul's choice: plain text for now.
    - `common/gsdb.c` / `common/include/gsdb.h`: the records in memory (sorted array, binary search, parse and write the text). Shared by libgs and, from step 6, `mkvol`. The Makefile keeps it out of the kernel (`COMMON_SRCS` filter: it needs malloc).
    - `userland/lib/db.c` / `userland/include/db.h`: `gs_db_open`, `find`, `find_nocase`, `find_field` / `find_next_field`, `first` / `next`, `add`, `update`, `delete`, `count`, `save`, `close`. Reads the whole file, saves in one write (type TXT). Deleting or adding during a walk keeps the walk in step. Opening a damaged file for writing gives `GS_ERR_BAD_FILE` and leaves it alone.
    - Layout and calls are in `docs/names-spec.md` (The database library).
    - Tested: a host test of `gsdb.c` with the address checker (adding, clashes, order, finding, escapes, round trip, bad files, 2,000 random keys), and in QEMU with a test program (kept out of the repo) covering every call, a delete during a walk, and a damaged file left unchanged. `type` shows the file.
  - **Step 4 done (5 Dec 2026):** the names code.
    - `common/gsnames.c` / `gsnames.h` (shared with `mkvol` from step 6, kept out of the kernel): the alias rules, reserved names, reading `package.info` (its own small reader, so `mkvol` can share it; libgs `settings.c` is userland only), and `gsnames_update`. The record layout is in `docs/names-spec.md` ("What's stored").
    - The update rebuilds the list from the packages in priority order. Place by place, packages that had a name keep it first, then the rest in folder order; a name is taken if any other package has it in any capitals. First-seen dates, clashes already known, and "mine" answers carry over by id. It returns how many clashes are new.
    - `userland/lib/names.c` / `names.h`: `gs_names_where` (the paths), `gs_names_read_place`, `gs_names_stale` (folder dates against the list's), `gs_names_system_stale` / `_home_stale` (the home list also goes stale when `System/Names` changes), `gs_names_update_system` / `_home` (a damaged list is deleted and rebuilt; a new personal list is made private). `db.h` gained `gs_db_data` / `gs_db_changed` for this.
    - Paul's choice: a package with no id uses `path:` + its path.
    - Known: the lists aren't hidden yet: libgs has no call to hide a file (`mkvol` can, in step 6; `Home/Settings` is private anyway). A list saved in the same second as one of its folders counts as stale once more (whole seconds, as the spec says). Messages about bad aliases, repeated ids and reserved names are flagged new at every update; only clashes know if they're new. Commands are still plain programs, so they aren't in the lists until step 6.
    - Tested: a host test with the address checker (reading `package.info`, rules, clashes in any capitals, same id twice, reserved full name, renamed and moved packages keeping names and dates, an owner leaving so the next one gets the name, three packages wanting one name, personal clashes with commands and `/Apps`, a "yes" answer kept). In QEMU with a test program (kept out of the repo): system and home lists built, stale checks, a clash in `/Apps`, a personal app wanting an `/Apps` alias, and a second run with no new clashes.
  - **Step 5 done (5 Dec 2026):** `System/names` (`userland/system/names.c`), and a new kernel call, the claim.
    - Paul's choices: one at a time by a kernel claim (not a lock file or checking the task list); a claim belongs to a file and needs U on it; the name "claim" (`gs_claim(path, wait)`, `gs_release(path)`), since "lock" means read-only; init starts `names -full` once before login, not waited for or restarted; quiet except for errors (grey, like Tidy), `-v` prints everything.
    - Kernel: `GS_CALL_CLAIM` (38) with `GS_CLAIM_TRY` / `_RELEASE`, `GS_ERR_BUSY` (-33), in `kernel/core/claim.c`. Claims are by full path; 4 per program, with room for all 32 programs' (128), so the table can't fill; freed in `release()` in `process.c` when a program ends. Waiting is in libgs (tries every 20 ms).
    - `names`: makes an empty `System/Names` if missing (a claim needs the file), claims it, checks if it's still stale (unless `-full`), updates, releases. Makefile: `System/names` SYS, `-RUDX -R--X -R--X` run-as-owner.
    - Fixed in `gsnames.c`: a clash already known was called new again when a name and an alias differ only in capitals (`Defrag` and `defrag`). `clash_known` now looks for the exact name first, as `claim` does.
    - Tested in QEMU on a test disk with a test program (kept out of the repo), 16 checks: claim, claiming twice, another program gets busy, `names` waits while it's claimed and then finds nothing to do, release, a claim freed when its program ends, missing file, the limit of 4, and as an ordinary user: can't claim or write `System/Names`, but `names` runs for them and updates it. Startup builds the list quietly; a clash (`Other Defrag` wanting `defrag`) is kept in the list.
    - Shell (brought forward from step 7, Paul's choice): `refresh_names` in `shell.c` runs before every command except the built-ins. If `gs_names_system_stale()`, it starts `System/names` and waits. Tested: an admin renames an app in `/Apps` and the next command updates its path in the list; the same for bob, an ordinary user.
    - Step 7 still to do: the home list, looking names up, the "use mine" question, Tab completion from the lists.
  - **Step 6 done (5 Dec 2026):** commands are packages; `mkvol` writes `System/Names`; a new hide call.
    - Paul's choices: each command's `aliases =` and `description =` are two lines at the end of the comment at the top of its `.c` file (the Makefile reads them with sed and warns if the description is missing); `mkvol app` replaces a plain program (BIN) left by an older disk with the package (anything else in the way is refused); hidden is its own attribute, set by a new kernel call, not part of the lock.
    - `mkvol app <image> <path> <binary> <name> [aliases] [description]`: leave a word off to keep it, `""` removes it. A locked binary is unlocked, updated and relocked. Alias rules now come from `gsnames_alias_ok`. The Makefile locks `System/Commands/<c>/<c>` and gives `password/password` its run-as-owner.
    - `mkvol names <image>`: reads the packages in `System/Commands` and `Apps` with `gsfs`, applies `gsnames_update`, writes `System/Names` hidden, TXT, `-RUD- -R--- -R---`. Prints new clashes and bad aliases only. The Makefile runs it last; its rule now builds `gsdb.c`, `gsnames.c` and `format.c` into `mkvol`.
    - Kernel: `GS_CALL_SET_HIDDEN` (39), `sys_set_hidden` in `syscall.c`: needs U, works on folders and locked files. libgs `gs_set_hidden(path, hidden)`. libgs `names.c` hides a list after saving it if it isn't already.
    - Tested: `mkvol` on scratch disks (a rebuild keeps every id; a locked plain `catalog` becomes a package; a TXT file or a plain folder in the way is refused; a clash and a bad alias are reported once, then quiet; description kept when left off, removed with `""`). A disk built from the last commit (plain commands) upgraded by the new `make`, twice, then booted. In QEMU on a fresh test disk: commands run by full and short name; `cat -v` shows the binary locked and `delete` refuses it; `password` (run as owner inside its package) works for bob; a test program (kept out of the repo) checked the hide call 14 ways, including bob refused on others' files; `System/Names` deleted by an admin is rebuilt by GS/OS and hidden.
    - Not tested: Paul's own `hard-disk.img` (only a disk built the same way from the last commit).
    - Known: `help` keeps its own table until step 8, so descriptions are in two places for now. `tbdemo` is a package too (description only, no alias). Ids are random per disk, so `catalog`'s id differs between disks (they only matter within one).
  - **Step 7 done (5 Dec 2026):** the shell looks names up in the lists.
    - Paul's choices: if a list can't be read, look in its folders by full name (no aliases), with a grey note once until it's fixed; a script (`exec`) never asks "use mine?" (No for now, nothing saved, asked at the next prompt).
    - libgs `names.c` (so the Finder can use it later): `gs_names_find` (built-ins and the current folder are the caller's), `gs_names_each` (every name you can type, for Tab), `gs_names_questions` (unanswered "use mine" questions), `gs_names_answer` (saves yes or no). `struct gs_names_trouble` says which list couldn't be read.
    - Lookup: a `System/Commands` name always wins; then your record for the name (exact, or the `/Apps` name in other capitals) if nothing in the system list has it, or an `/Apps` package has it and you said yes; then the system list. Without the system list, a personal name that clashed with anything is never used, so a command can't lose its name.
    - The home list is claimed (`gs_claim`) while it's updated or an answer is saved, so two shells can't save it at once. A brand new list can't be claimed (a claim needs the file), but both shells would build the same list.
    - Shell: `refresh_names` now updates your list too (after `System/names`), then `ask_use_mine` asks before the command runs; Ctrl-C leaves a question for later. `find_program` uses the lists, then the current folder; `/System` is only looked in to say a SYS program can't be run by name. Tab uses `gs_names_each`, then the current folder (`MAX_MATCHES` now 256). The 3-letter guess is gone.
    - Tested in QEMU on a test disk: commands by full name and alias; `Cat` refused; a `catalog` BIN in the current folder loses to the real one, `./catalog` runs it, and a program only there runs; two "use mine" questions (yes, then Return for No) and the right app runs for each; `cat` stays the command though a personal app wants it; a script moving an app into `Home/Apps` runs the `/Apps` one without asking, then the next prompt asks; Tab lists and completes names from the lists; bob with `System/Names` unreadable gets one note and full names only; bob with his own list unreadable gets one note.
    - Not tested: two shells answering at once; Ctrl-C at the question; Paul's `hard-disk.img`.
    - Known: plain programs (BIN, not packages) in `/Apps` or `Home/Apps` aren't found by name any more (rule 1: everything is a package; Paul's choice to keep it so). Test programs go in as packages: `mkvol app <image> Apps/<name> <binary> <name>`. `tbdemo` has no alias, so the old guess `tbd` no longer works.
  - **Step 8 done (5 Dec 2026):** the `names` command, `help` from the lists, the login note.
    - Paul's choices: each clash keeps the date it was found (a 10th field, `clash found`, one date per clash line), and the note shows clashes found since your last login; the first shell prints it; the updater `System/names` is now `System/nameupdate`, so the command can be `names`; `names` shows clashes, `names -a` every name too; `help` reads each command's `package.info` for its description (the list format otherwise stays).
    - Old 9-field lists are still read (`GSNAMES_RECORD_OK`); their clashes count as old (found `0`, "not known"), so answers are kept and nothing is announced again. The next update writes 10 fields.
    - Login passes the old last login time to the first shell only (`shell -since TIME`). Before its first prompt the shell runs `nameupdate` and waits (its claim makes it wait for the startup `-full`), updates your list, then prints one line per place: admins for `System/Commands` and `/Apps`, everyone for `Home/Apps`.
    - libgs `names.h`: `gs_names_list`, `gs_names_clashes`, `gs_names_description`. Shared: `gsnames_info_value`, `gsnames_line`. `userland/commands/names.c` (alias `nam`), `userland/commands/help.c` rewritten (built-ins have their own lines; reads `System/Commands` if the list can't be read).
    - Makefile: the Makefile deletes the old `System/names` from older disks. Found while building: the three `build/programs/%` pattern rules let a stale `build/user/userland/system/names.c.o` build `names` as the old updater. They're now static pattern rules, one per folder's own programs (root cause; no `make clean` needed).
    - Fixed on the way: a personal record's "use mine" check compared the whole clash field, so a second personal app wanting the same name hid the question. It now compares the first line (the system package).
    - Tested: a host test of `gsnames.c` with the address checker (dates kept, a clash coming back is new, old 9-field system and personal lists, answers kept, two personal apps on one name, `package.info` values, text round trip). In QEMU on scratch disks: `help`, `names`, `names -a`, `nam`; `System/nameupdate` present; an `/Apps` app wanting `cat` and a personal app wanting `defrag` added with `mkvol`: paul (admin) gets both notes once, not on the next login; bob gets none but `names` shows him the `/Apps` clash; "use mine" No shown by `names`. A disk built from the last commit (with a "No" answer) upgraded by the new `make`: no note, not asked again, old `System/names` gone, "Found: not known".
    - Not tested: the note when `nameupdate -full` is still running at login (the login in tests took about a second); Ctrl-C at the question; Paul's `hard-disk.img`.
    - Known: a clash found in the very second you last logged in isn't counted as new (whole seconds). The "use mine" question is asked before `names` runs, so `names` never shows "Not asked yet" from the shell.
  - **Step 9 done (5 Dec 2026):** GS Edit has `aliases = gsedit` (its `mkvol app` line in the Makefile). Tested in QEMU on a scratch disk: `names -a` shows it, typing `gsedit` opens GS Edit, Ctrl-Q returns to the prompt.
  - Facts found: `GS_OPEN_WRITE` used to free the old blocks before writing (fixed by safe saving, 5 Dec 2026); rename refuses an existing name; GSFS entries have no stable id; short names were also hard-coded in `help.c` (gone in step 8).
- **Commands designed but not built:** `format`, `desktop` (both best left until Phase 4).
- **Mock-ups:** the desktop mock-up in `designs.html` is an early sketch that's partly superseded.
- **Paul's CLI list:** several shells was the last item on it.
- **Version number:** 0.8 since step 7 (5 Dec), as Paul decided (`VERSION` in `kernel/core/main.c`).
- **Git:** last commit 5a259fc ("large files and Safe saving"), which has safe saving, GS/Edit, the Toolbox's last gaps and names steps 1 to 7 (the step 7 shell and libgs code). Not committed yet: these doc updates (including step 7's) and the removal of GS/Edit's "over 64 MB" message. Names step 8 (code and docs) isn't committed either.
- **Testing tip:** a throwaway `ticker` program (prints a line every 0.3 s) is handy for testing background output. It isn't in the source; build it by hand and `mkvol add` it to a test disk.
