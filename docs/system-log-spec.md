# System Log and Crash Log (spec)

Status: planned, not built. Agreed with Paul, 7 Dec 2026.

## Why

On 7 Dec two bugs took a long time to pin down because nothing was kept:

- **Sound:** the card was closed after every sound, so AirPods slept and sounds were lost. Fixed in `kernel/core/sound.c`: the card now stays open.
- **Boot crash** (`ESR 8600000d ELR 0`, about 1 boot in 40): `new_task` marked a task being set up as `TASK_DONE`, and the heartbeat freed its stack. Fixed with `TASK_NEW` in `kernel/core/sched.c`.

The crash report was two lines on the Mac terminal and was lost when QEMU closed. The system log is so the next one is kept.

## Paul's choices

1. A kernel crash report is **saved to disk** by the crash handler itself. Next boot turns it into a file and says so.
2. The everyday log keeps:
   - kernel start-up lines (the `ok` / `--` lines and warnings)
   - messages from system services (Music Shop, bootscreen, init and the rest), through a `gs_log()` call
   - app crashes (which program, why, the address, where).
3. It lives in **System/Logs/System Log** on disk (this boot and the last few), with a **`log`** command in the shell.

## Design

### Kernel log (in memory)

- A ring buffer in the kernel, 64 KB: the newest lines push out the oldest.
- Each line has the time since start-up (ms), where it came from (kernel, or a task id and name) and the text, with colour codes taken out.
- `kprintf` writes to the ring as well as the terminal, so every start-up line goes in with no changes elsewhere.
- App crashes: `sync_handler` (`kernel/arch/aarch64/exceptions.c`) logs the program's name, why it stopped, FAR and ELR, using the line it already prints.

### For programs

- A new call, `GS_CALL_LOG`:
  - `GS_LOG_WRITE (text, length)`: any program. Lines from programs that aren't system programs are marked as such.
  - `GS_LOG_READ (buffer, size, from)`: system programs and admins.
- libgs gets `gs_log(fmt, ...)`. Music Shop, bootscreen and init change their `printf` warnings to `gs_log`, so they are kept.

### Saving to disk

- A system service, **System/Startup/logkeeper** (or a job inside init), reads the ring every few seconds and appends to `System/Logs/System Log`.
- At start-up the old file is renamed `System Log.1` (keep 3). This keeps file writing out of the kernel.

### Crash log (the kernel stopped)

- A fixed, pre-made space on disk, say 64 KB, set aside by `mkvol` (a file `System/Logs/.crash` with known blocks, or blocks the volume keeps back).
- `panic_frame` builds the report:
  - what went wrong, ESR, ELR and FAR
  - the task (id and name), SPSR, LR, x0 to x30 and SP
  - the call chain, walking frame pointers (the kernel is built with `-fno-omit-frame-pointer`)
  - the last 8 KB of the ring.
- It then writes the report with the polled disk driver (`common/virtio_blk.c`, which already works with interrupts off), then stops as now.
- A magic word and a count mark the report as new.
- Next boot: the kernel or logkeeper sees a new report, copies it to `System/Logs/Crash Log <date>`, clears the mark, and puts a line in the log. A note at login says "GS/OS 64 stopped last time: see System/Logs".
- `make crash-log` on the Mac (`mkvol` reading the disk image) prints the last report without booting, for when it crashes again at start-up.

### The `log` command

- `log` shows this boot's log.
- `log -f` follows it.
- `log -c` shows the last crash report.
- `log -p NAME` shows only lines from one program.

## Testing

- Boot many times headless (`-display none`, `-audiodev wav`), as on 7 Dec.
- Force a kernel crash with a test call (system only, e.g. `GS_LOG_CRASH_TEST`) and check that the report survives a fresh QEMU.
