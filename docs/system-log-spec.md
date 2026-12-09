# System Log and Crash Log (spec)

Status: **built 7 Dec 2026**, tested in QEMU (text and desktop), waiting for Paul's hand test. Agreed with Paul, 7 Dec 2026.

## Why

On 7 Dec two bugs took a long time to pin down because nothing was kept:

- **Sound:** the card was closed after every sound, so AirPods slept and sounds were lost. Fixed in `kernel/core/sound.c`: the card now stays open (committed in a04625c).
- **Boot crash** (`ESR 8600000d ELR 0`, about 1 boot in 40): `new_task` marked a task being set up as `TASK_DONE`, and the heartbeat freed its stack. Fixed with `TASK_NEW` in `kernel/core/sched.c` (committed in 35fd380).

The crash report was two lines on the Mac terminal and was lost when QEMU closed. The system log is so the next one is kept.

## Paul's choices

1. A kernel crash report is **saved to disk** by the crash handler itself. Next boot turns it into a file and says so.
2. The everyday log keeps:
   - kernel start-up lines (the `ok` / `--` lines and warnings)
   - messages from system services (Music Shop, bootscreen, init and the rest), through a `gs_log()` call
   - app crashes (which program, why, the address, where).
3. It lives in **System/Logs/System Log** on disk (this boot and the last 3).
4. **The Log Viewer app replaces the planned `log` command** (Paul's choice, 7 Dec 2026). Its short name is `log`, so typing `log` in a shell opens it in text. Logout's short name, which was `log`, is now **`bye`** (Paul's choice, 7 Dec 2026).
5. **Services' warnings are logged and still printed** (Paul's choice, 7 Dec 2026): the screen stays byte for byte the same.
6. **Stop alerts go to the log** too (Paul's choice, 7 Dec 2026), as design-notes always said.
7. **The crash report lives in blocks the volume keeps back**, not a file (Paul's choice, 7 Dec 2026): a file can move (safe saving writes it to new blocks; Defrag moves it), the blocks can't.
8. **The app is called Log Viewer** (Paul's choice, 7 Dec 2026), in `System/Utilities`; moved into `System/Utilities/Control Panel` the same day (Paul's Control Panel folder; desktop-spec, "Stage 8").
9. **Shift-arrows pick several list rows** in the Toolbox, text and desktop (Paul's choice, 7 Dec 2026), so Copy works from the keyboard.
10. **Icon: sketch B**, a magnifying glass over the log's lines (Paul's choice, 7 Dec 2026).

## What was built

### Kernel log (in memory): `kernel/core/log.c`

- A ring of 64 KB of `struct gs_log_line` records; a new line pushes out the oldest. Each has a number that only goes up, the time since start-up (ms), where it came from (`kernel`, or the task's id and name), a kind (ordinary, warning, crashed) and the text (up to 400 bytes).
- `kprintf` hands every character to `log_kernel_putc` as well (`kernel/lib/kprintf.c`), so every start-up line goes in with no changes elsewhere. Colour codes are taken out and the indent trimmed; a line coloured red, yellow or orange counts as a warning. The boot loader shares `kprintf.c` and has a weak, empty stand-in.
- App crashes: `sync_handler` (`kernel/arch/aarch64/exceptions.c`) prints "logdump stopped: bad memory access (address 8, at 100000154)" and, since 9 Dec 2026, hands it to `program_stopped`, which logs the same words and keeps a report (see "Programs that stop").

### For programs: `GS_CALL_LOG` (52)

| Op | Who | What |
| --- | --- | --- |
| `GS_LOG_WRITE (text, length, kind)` | anyone | one line; newlines become spaces, control codes go. A program that isn't a system program is marked `GS_LOG_APP` |
| `GS_LOG_READ (buffer, size, from)` | system, or admin with admin on | whole records numbered `from` on |
| `GS_LOG_CRASH (buffer, size)` | system, or admin with admin on | the crash report waiting from last time |
| `GS_LOG_TAKE ()` | system | the report is saved: clear its mark |
| `GS_LOG_CRASH_TEST ()` | system | stop the kernel on purpose (a real data abort in EL1) |
| `GS_LOG_STOPS (buffer, size, from)` | system | the next report of a program that stopped (9 Dec 2026) |
| `GS_LOG_STOPS_BELL (bell)` | system | ring my bell when a program stops; -1 to stop (9 Dec 2026) |

libgs (`userland/lib/log.c`, in `gs.h`): `gs_log`, `gs_log_warning`, `gs_log_line`, `gs_log_printf(kind, fmt, ...)` (prints exactly as `printf` and logs the same line with colours, spaces and a leading `[name] ` taken out), `gs_log_read`, `gs_log_crash`, `gs_log_take`, `gs_log_crash_test`. `systemlog.h` (`userland/lib/systemlog.c`) turns records into the file's lines and back.

Switched to `gs_log_printf`: Music Shop, bootscreen, init and Tidy (every warning they print). The Toolbox's `tb_alert` logs Stop alerts.

### The file: System/Logs/System Log

A TXT file. The first line says when this start-up began (the number in brackets is seconds since 1970, so logkeeper can tell it's the same start-up). Then one line per log line, four fields with a tab between:

```
# GS/OS 64 system log, started 7 Dec 2026, 17:12:58 (1796663578)
0.002	-	kernel	ok  Volume: /Main Drive, 46 MB free of 64 MB
9.698	!	logdump (app)	a test warning from logdump
11.250	!!	logdump	logdump stopped: bad memory access (address 8, at 100000154)
```

- Seconds since start-up; a mark (`-` ordinary, `!` warning, `!!` crash); where it came from (` (app)` after a program that isn't a system program); the text.
- `System/Logs` is `CRUD- ----- -----`: only the system and admins with admin on can look in it (`Makefile`).

### logkeeper: `userland/system/logkeeper.c`

- `System/Startup/logkeeper`, started by init, as the system.
- At start-up: System Log.2 becomes .3, .1 becomes .2, System Log becomes .1, and a new file starts. If init restarts it later in the same start-up, it carries on with the same file.
- Every 2 seconds it reads new lines from the ring and, if there were any, saves the file again. GS/OS can't add to the end of a file (a save replaces it, safely), so the file is kept in memory too. **Past 1 MB the oldest lines are left out**, keeping the newest 768 KB, with a line saying so (my choice, for Paul to check).

### Crash log (the kernel stopped)

- **The crash area:** 16 blocks (64 KB) the volume keeps back, in no folder. `mkvol crash-area` sets it aside on `make` (any disk, no new disk needed); the volume header's spare bytes say where (`crash_start`, `crash_blocks` in `gsfs_format.h`). The kernel never changes the layout.
- `panic_frame` builds the report in memory: what went wrong, ESR, ELR, FAR, SPSR, LR, SP, the task (id and name), how long it had run, x0 to x30, the call chain (walking frame pointers in the task's own stack; the kernel is now built with `-fno-omit-frame-pointer`), and the last 8 KB of the log. It writes it with the polled disk driver (`common/virtio_blk.c`), then stops as before.
- A header (`struct gsfs_crash_head`) marks the report as new: `GSCRASH1`, a count (more than 1 means it stopped again before one was saved), the time and the uptime.
- **Next boot:** the kernel reads the area at mount and says "GS/OS 64 stopped last time: the report is kept in System/Logs". logkeeper saves it as `System/Logs/Crash Log 2026-12-07 17.13.52` (no colons, so names sort by date and other systems take them), adds the name to the hidden list `System/Logs/Unseen`, logs a warning and calls `GS_LOG_TAKE`. Taking clears only the mark: the report stays in the area.
- **Login** says "GS/OS 64 stopped last time: see System/Logs" while `Unseen` lists a report no admin has opened.
- **`make crash-log`** on the Mac reads the image directly (no mounting, nothing written) and prints the last report, saying whether GS/OS has saved it yet, then names each address in the call chain with `llvm-symbolizer` and `build/gsos64.elf`.

### The Log Viewer: `userland/apps/logviewer.c`

`System/Utilities/Control Panel/Log Viewer` (moved from `System/Utilities` by the Makefile, keeping its id), short name `log`, icon `disk/icons/app-logviewer.svg` (also in `tools/icons.py`). A Toolbox app: text from a shell, windows on the desktop.

- **This Boot:** the lines logkeeper has saved (if the file is this start-up's), then the ring; newest at the bottom. Every half second new lines arrive; the highlight follows them if it was on the last line. **View > Pause** (^P) stops reading; again carries on.
- **View > System Log.1 to .3:** the earlier start-ups; the title says when each began.
- **View > Crash Logs** (^R): the reports, newest first; Return opens one in a read-only text area (Find and Copy work there). Esc goes back.
- **Each line:** time since start-up, a mark (`!` warning, `!!` crash), where it came from, the text. Warnings are yellow, crashes red (in text too).
- **Filter:** All Programs (^U), Kernel Only (^K), One Program… (^O: a small list of the programs in the log; Return shows only that one's lines). **Find…** (^F) and Find Again (^G) look in the text and the program's name.
- **Copy** (^C) puts the picked lines on the Scrap, as TXT in the file's layout. Shift with the arrows picks several (Toolbox change, choice 9); Select All (^A).
- **Access:** without admin on, it says "The system log can only be read by admins, with admin turned on. In a shell, type: addo log", and ends.
- **Crash alert:** if `Unseen` lists a report, the app opens on the newest, which takes it off the list.

## Programs that stop (9 Dec 2026)

Paul's choices: a program opened on the desktop that stops is named in a Stop alert, by the system, for any program (A); a stop is a crash, or a program giving up with its reason, never just an error code (A); each stop leaves a crash report file (A); the alert has Show Report for admins (A).

- **What counts:** a crash (the kernel ends the program), or `gs_give_up("reason")` (libgs; `GS_CALL_GIVE_UP`, 55). A command that only fails (`exit 1`) hasn't stopped. Tinker's stops give up, with `out of memory (line 38 of Points)` as the reason. (`gs_stop` was taken: it stops another task.)
- **The kernel** (`program_stopped` in `kernel/arch/aarch64/exceptions.c`) builds one report for both: who (program, person, task), why, the registers, the call chain (read from the program's own memory) and the last lines of the log; it logs a `!!` line, `Points stopped: out of memory (line 38 of Points)`. It keeps the newest `GS_STOP_KEPT` (4) in memory (`log_stop_add` in `log.c`), each `struct gs_stop_report` (`gs_api.h`) and up to 12 KB of text. The kernel's own report shares the register, call-chain and log-tail code (`report_registers`, `report_chain`, `report_tail`).
- **Reading them** (system only): `GS_LOG_STOPS` (`gs_log_stops`), the next report from a number on; `GS_LOG_STOPS_BELL` (`gs_log_stops_bell`), a bell rung when one is added (up to 4 programs listen).
- **logkeeper** saves each at once (it waits on the bell, or 2 seconds for new lines) as `System/Logs/Crash Log 2026-12-09 14.46.56 Boom` (`gs_log_crash_name` in `systemlog.c`, shared). These don't go in `Unseen`: that list stays for the kernel's own stops, which login notes.
- **login**, during a session with a screen, listens too. For each new report of a program the person opened on the desktop, it starts **`System/stopnote`** as them, on the desktop: a Stop alert, `Boom stopped: divided by zero (line 6 of Boom)`. Someone in the admin group gets **Show Report** and OK; Show Report opens Log Viewer on that report (found by name with `gs_names_find`; Log Viewer asks for the password itself, as reading the logs needs admin on). Anyone else gets OK.
- **Log Viewer** opens on a report given as its argument or handed to its running copy (`TB_EVENT_OPEN`). Its Crash Logs list shows When and What stopped (`GS/OS 64` for the kernel's own).
- **In text** nothing changes on screen: a crash still prints its red line; Tinker still prints `Points, line 12: stopped: ...` (so every `.expected` is unchanged), and now leaves a report too.
- Tested in QEMU (9 Dec 2026): `Boom` (a Tinker window whose button divides by zero) opened on the desktop gave the alert; Show Report, then the password, opened the report. `Points` with a release taken out on purpose stopped with the alert `Points stopped: out of memory (line 38 of Points)` on screen (before, the window just went). A C program reading address 8: the red line in text, and the alert with `open`. The reports were in `System/Logs`. `make test-tinker` passes.
- *Claude's, for Paul to check:* program crash reports are never pruned, so `System/Logs` grows; `gs_give_up` prints nothing itself (a program says its words first); the alert shows for the person's own programs only, and only those started during this session.

## Testing (7 Dec 2026, in the cloud workspace)

Headless QEMU, serial on a socket, `-audiodev wav`, a test driver typing into the shell; screens checked with pyte (text) and `screendump` (desktop). Test programs kept out of the tree: `crashtest` (calls `GS_LOG_CRASH_TEST`; added to a test disk owned by the system, run-as-owner) and `logdump` (prints the ring; `-w` writes lines, `-c` crashes).

- Ring: start-up lines, an app's line and warning marked `(app)`, an app crash marked `!!`; `logdump` refused without admin on.
- File: header and lines; after 7 boots, System Log and .1 to .3 only.
- Forced crash: the report was written; `make crash-log` printed it with `log_call`, `syscall_dispatch`, `el1_sync` named; a fresh QEMU turned it into a Crash Log; login showed the note; `make crash-log` then said it was saved.
- Log Viewer in text: the access note; opening on the unseen crash; Esc to the list and back; Up, Shift-Up twice, Copy, and `scrap` showed the three lines; Kernel Only; One Program; Find; Pause; the menus.
- Log Viewer on the desktop (`addo open log`): the same, with colours; Shift-Up with `sendkey`; the One Program window; the report window.
- 6 boots in a row with no failures (the 7 Dec boot crash fix).

Not tested: logkeeper restarted by init in the same start-up (carrying on), the file passing 1 MB, two crashes before a boot saves one (count 2), and the Mac (hvf, the real AirPods).
