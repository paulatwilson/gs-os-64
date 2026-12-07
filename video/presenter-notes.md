# Episode 01 · presenter notes

The full narration and demo are in `full-script.md`. Open `slides.html` in a
browser; use the arrow keys and the fullscreen button. Each slide below
corresponds to the number in the deck.

1. **The idea:** What if the Apple II, ProDOS and GS/OS had continued into 2026?
2. **Starting point:** The Apple II and GS/OS ideas that inform the project,
   alongside the move to 64-bit ARM and protected multitasking.
3. **How it started:** Bazyar Codes, Action Retro and Wagners Tech Talk; using
   Claude alongside learning OS concepts, planning and design. Links are in the full script.
4. **Design choices:** Kernel services, separate user programs, shared
   filesystem code and a layer for hardware-specific code.
5. **Building blocks:** Explain what a boot loader, kernel, scheduler,
   filesystem and disk driver do. System calls let programs request services.
6. **The machine:** C and ARM assembly, cross-compilation on the Mac and the
   emulated machine in QEMU. The Pi 400 is a later goal.
7. **Boot:** Loader mounts GSFS and loads the kernel; kernel sets up and
   starts init; init starts startup programs and login; login starts the shell.
8. **Architecture:** Use the buttons above the diagram to highlight the file,
   timer or memory paths. User programs call libgs; system calls enter the
   kernel; GSFS and the block driver provide disk access. Mention protected
   memory, the timer and scheduling.
9. **Inside the kernel:** Introduce the process scheduler, memory manager,
   file access, GSFS and disk driver, each with its own space on screen.
10. **Timer and scheduler:** ARM timer → GICv2 → interrupt handler → scheduler.
11. **File request:** Follow `type <file>` through the shell, program, libgs,
   kernel, GSFS and disk driver, then back to the terminal.
12. **GSFS:** Named volume roots, long names, type codes and data/resource
   forks. Explain that full resource-fork copying was still future work.
13. **On disk:** 4 KB blocks, reserved boot block, volume header, bitmap,
    folder entries and runs of blocks. The diagram is schematic, not to scale.
14. **Access:** Owner, group and everyone; C R U D X. Point out `cat -v` in
    the demo.
15. **CLI:** Shell built-ins versus separate commands. Introduce the command
    groups briefly, then show them in use.
16. **Demo:** Boot from the isolated disk; run `help`, `online`, `cat`,
    `cat -v`, `create`, `prefix`, `home` and Ctrl-T. Rehearse first.
