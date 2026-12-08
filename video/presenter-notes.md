# Episode 01 · presenter notes

The full narration and demo are in `full-script.md`. Open `slides.html` in a
browser; use the arrow keys and the fullscreen button. Each slide below
corresponds to the number in the deck; each step of a step-through slide
(3–6, 12–15, 16–19, 24–29, 30–34) has its own number.

1. **Welcome to the show.** Introduce yourself as Nibble. Mention the OS build, retro interviews and games, then introduce today’s GS/OS 64 boot.
2. **What is an operating system?** Walk through saving a drawing.
3. **Apple DOS.** Follow the turning cassette reels to the floppy and explain loading a file by name.
4. **ProDOS.** Follow the highlighted path to the SUNSET drawing on the hard disk.
5. **ProDOS 16.** Use the colour monitor and waveform to introduce the 16-bit IIGS and its launch OS.
6. **GS/OS.** Follow the Finder pointer to ART. Explain faster disk access and continuity of the ProDOS format, then advance to the project question.
7. **The idea:** What if the Apple II, ProDOS and GS/OS had continued into 2026?
   From slide entry, cue the first bubble at 0.50 s, the second at 1.50 s and the computer thought at 2.75 s. Each reaches its largest size 0.12 s after its cue. The thought stays on screen after the last pop.
8. **Starting point:** The Apple II and GS/OS ideas that inform the project,
   alongside the move to 64-bit ARM and protected multitasking.
9. **Who inspired me to try?** Eight channels in two rows; follow them left to right, top row first. Bazyar Codes makes GS², an Apple II and IIgs emulator; Action Retro pushes vintage Macs; Wagner’s TechTalk boots WOS; The 8-Bit Guy restores machines and writes games for them. Then RetroBytes digs into computing’s odd corners; Grow Now! Games is building ASCII City, a city sim made of text; Nostalgia Nerd tells the stories behind retro tech; ctrl-alt-rees is always tinkering. Give each a moment.
10. **Building blocks:** What any OS has to do: a boot loader, a kernel with
   memory and a scheduler, system calls, a filesystem and a disk driver.
11. **Design choices:** GS/OS 64’s own split: kernel services, separate
   programs, filesystem code shared by the loader, kernel and Mac disk tool,
   and a small layer for each machine.
12. **C and assembly:** The highlight scans the kernel’s C (`kmain`); the ARM
   assembly window shows `svc` and `eret`.
13. **ARM64 programs:** Bits stream from the Mac into `kernel`. Clang
   cross-compiles for bare 64-bit ARM.
14. **QEMU:** The dashed edge marks the emulated machine: processor, memory,
   serial line and disk.
15. **GS/OS 64:** The text start-up as it is in this episode (no graphical
   screen yet). The Pi 400 is a later goal.
16. **Boot loader:** `System/kernel` lifts off Hard Disk into memory.
17. **Kernel:** Colonel Kernel with memory, the ticking timer, the task queue
   and the disk; he finishes by starting `init`.
18. **init:** Tidy lights, then login. Mention launchd as the Mac comparison.
19. **Login:** User, Password, the welcome, then `Home ]`. Login also starts
   the task menu.
20. **Architecture:** Plays by itself when the slide opens (about 38 seconds,
    then loops). The picture builds up a part at a time: the current part
    lights, the parts still to come wait dimmed, and the numbered caption
    says what each does. The script follows the same eight stops.
21. **Inside the kernel:** Introduce the process scheduler, memory manager,
   file access, GSFS and disk driver, each with its own space on screen.
22. **Timer and scheduler:** ARM timer (the clock) → GICv2 (the chip) →
   interrupt handler (Colonel Kernel) → scheduler (the task queue).
23. **File request:** Plays by itself when the slide opens and loops (about
    25 seconds). The token goes down from the shell to the disk image as a
    yellow request and comes back up as a green page to the terminal; each box
    lights as it’s reached, and the caption under the diagram numbers the
    stage. The script follows the same eight stages.
24. **Names:** The volume name lights up as the root of the path; My Notes
    and my notes are two files (case-sensitive).
25. **Types:** Each row lights in turn: TXT, SYS, BIN, APP. The loader
    refuses a kernel that isn’t SYS.
26. **Packages:** Note Pad is an APP folder (an example); the arrow opens it to
    show the hidden `package.info` and the BIN inside.
27. **Two forks:** The data fork and resource fork drift apart and back.
    Resource-fork copying is still future work in this episode.
28. **Looks after itself:** Split pieces gather into one run (self-
    defragging and Tidy); a new copy fills in beside the old (safe saving).
    Safe saving arrived just after this episode’s build: say so.
29. **Security:** Owner, group and three blocks of C R U D X in the entry; the
    padlock is the ProDOS-style lock on the commands.
30. **Who you are:** Login hands nibble’s user and group to every program.
31. **Three blocks:** Owner, group and everyone light in turn. Only one block
    ever applies.
32. **Five letters:** The highlight runs down C R U D X; folder versus file.
33. **The kernel checks:** Sam’s request walks the path: Hard Disk and Users
    pass, nibble’s private home stops it.
34. **The extras:** Locked, admins, run as owner, hashed passwords, each
    lighting in turn.
35. **On disk:** 4 KB blocks, reserved boot block, volume header, bitmap,
    folder entries and runs of blocks. The diagram is schematic, not to scale.
36. **CLI:** Shell built-ins versus separate commands. Introduce the command
    groups briefly, then show them in use.
37. **Demo:** Boot from the isolated disk; run `help`, `online`, `cat`,
    `cat -v`, `create`, `prefix`, `home` and Ctrl-T. Rehearse first.
    Close with “Next time, the text toolbox”, then roll the outro video
    (`Outro.mp4`), which teases Episode 2 and leaves room for YouTube’s end
    screen.
