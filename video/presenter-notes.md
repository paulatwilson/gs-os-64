# Episode 01 · presenter notes

The full narration and demo are in `full-script.md`. Open `slides.html` in a
browser; use the arrow keys and the fullscreen button. Each slide below
corresponds to the number in the deck.

1. **The idea:** What if the Apple II, ProDOS and GS/OS had continued into 2026?
2. **Starting point:** The Apple II and GS/OS ideas that inform the project,
   alongside the move to 64-bit ARM and protected multitasking.
3. **How it started:** Bazyar Codes, Action Retro and Wagners Tech Talk; using
   Claude alongside the planning and design. Links are in the full script.
4. **Design choices:** Kernel services, separate user programs, shared
   filesystem code and a layer for hardware-specific code.
5. **The machine:** C and ARM assembly, cross-compilation on the Mac and the
   emulated machine in QEMU. The Pi 400 is a later goal.
6. **Boot:** Loader mounts GSFS and loads the kernel; kernel sets up and
   starts init; init starts startup programs and login; login starts the shell.
7. **Architecture:** User programs call libgs; system calls enter the kernel;
   GSFS and the block driver provide disk access. Mention protected memory,
   the timer and scheduling.
8. **File request:** Follow `type <file>` through the shell, program, libgs,
   kernel, GSFS and disk driver, then back to the terminal.
9. **GSFS:** Named volume roots, long names, type codes and data/resource
   forks. Explain that full resource-fork copying was still future work.
10. **On disk:** 4 KB blocks, reserved boot block, volume header, bitmap,
    folder entries and runs of blocks. The diagram is schematic, not to scale.
11. **Access:** Owner, group and everyone; C R U D X. Point out `cat -v` in
    the demo.
12. **CLI:** Shell built-ins versus separate commands. Introduce the command
    groups briefly, then show them in use.
13. **Demo:** Boot from the isolated disk; run `help`, `online`, `cat`,
    `cat -v`, `create`, `prefix`, `home` and Ctrl-T. Rehearse first.
