# Episode 01 architecture baseline

This is a source map for the operating system at the episode-one milestone,
`929dbec`. The video branches add presentation files after the milestone;
those commits do not change its OS implementation. Use this baseline when
explaining later changes. Diagrams summarise actual call paths; they do not
show every internal function or imply that every arrow is a direct call.

## Boot

1. The QEMU `virt` machine starts the loader. `loader/main.c` initialises the
   virtio block device, mounts GSFS, looks up `System/kernel`, loads its ARM64
   ELF segments and jumps to its entry point.
2. `kernel/core/main.c` sets up exception vectors, the MMU and caches, page
   allocation, interrupt controller, scheduler and timer. `files_start()`
   initialises the disk and mounts GSFS. A kernel session task starts
   `System/init`.
3. `userland/system/init.c` starts programs in `System/Startup`, including
   Tidy, then login. Login starts the user's shell and task menu.

## Program requests and a file read

- User programs run in their own address spaces. Their C library is
  `userland/lib/gs.c`; it puts the call number in ARM register x8, arguments
  in registers and enters the kernel with `svc #0`.
- `kernel/arch/aarch64/exceptions.c` handles the exception;
  `kernel/core/syscall.c` dispatches requests. The kernel implements process,
  memory, console and file operations; `kernel/core/access.c` checks access.
- The shell resolves a command and starts it. `userland/commands/type.c`
  calls `gs_open`, then repeatedly calls `gs_read` and writes the result to
  standard output. `sys_open` resolves the path and uses `checked_lookup` for
  access. The read path calls `gsfs_read` on the data fork.
- GSFS in `common/gsfs.c` uses the block-device interface and
  `common/virtio_blk.c` to reach the emulated disk. Console output goes via
  `kernel/core/console.c` and the QEMU board's PL011 serial routines in
  `kernel/hal/qemu-virt/board.c`.

## Timer and multitasking

The ARM generic timer (`kernel/core/timer.c`) generates interrupts. The QEMU
board's GICv2 handler acknowledges them; `irq_handler` calls `timer_tick` and
`sched_tick`. The scheduler saves the current frame and selects a runnable
task, switching address space where needed (`kernel/core/sched.c`).

## Disk format

`common/include/gsfs_format.h` specifies 4 KB blocks. Block zero is reserved,
block one holds the volume header and root entry, and a bitmap tracks blocks
in use. Folders hold 512-byte entries. Each entry carries metadata and both
data and resource fork descriptors. A fork stores its first four extents in
the entry; overflow blocks hold additional extents. The loader, kernel and
host tool share the filesystem implementation. At this milestone the format
has resource forks, but a system call needed for copying them is future work
(see `README.md`, “Next steps”).

## Continuity for later episodes

Use the same concepts and labels when drawing later diagrams. Each item below
is a starting point for source verification at that branch, not a claim that
all later features are complete or stable.

- **Episode 02 — text toolbox:** `d798ee9` adds `userland/toolbox/` and
  `tbdemo`. Place the toolbox in user space above libgs and the text console;
  it does not replace the kernel or GSFS.
- **Episode 04 — startup presentation:** `078ab66` adds
  `userland/system/bootscreen.c`. Check that branch's startup sequence before
  drawing its role.
- **Episode 05 — graphical terminal:** `5deec2d` adds
  `userland/system/gsterm.c` and `userland/system/windowserver.c`. Trace the
  graphics, input and startup code in that snapshot rather than carrying over
  assumptions from the text console.
- **Episode 07 — BASIC:** `b5f86c5` introduces `userland/apps/gsbasic.c`.
  Show it as a program using the services available in that version.
- **Episode 08 — desktop windows:** `4a08675` adds `windowtest` and extends
  the window server and its client library. Verify the client/server and
  shared-memory path at that commit.
- **Episodes 10–11 — window resizing and Scout:** `59bf098` changes the window
  server and `windowtest`; `1dad83c` changes Scout and desktop components.
  Trace each change at its selected snapshot before filming.
- **Later episodes:** compare their milestone source against the previous
  diagram, then mark what was added or changed. Do not present planned
  features as working ones.

## Audit and demo rehearsal

The slide illustrations represent the architecture at `929dbec`; the characters
and moving paths are explanatory graphics, not interfaces in the OS. The
diagrams simplify calls and omit details such as locks and buffer handling.
Source checks cover the boot loader, kernel startup, exceptions and system
calls, timer and scheduler, filesystem format, file access and the `type`
command. A source review is not proof that every possible path works.

An isolated copy of `929dbec` was built and booted in QEMU with a fresh disk.
First-time setup and login worked; `help`, `online`, `cat -v`, `create`,
`prefix`, `home`, Ctrl-T, Tab for Activity and Esc were exercised. This is a
rehearsal of those interactions, not a full system test.
