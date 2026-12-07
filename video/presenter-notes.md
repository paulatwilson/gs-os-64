# Episode 01: A computer of my own

The idea, the architecture, and the first recorded build.

**Snapshot:** `01-first-recorded-boot`. The slides and notes were added after this historical snapshot; the operating system code remains at the milestone. Rehearse before recording. Open `slides.html` in a browser; use arrow keys or the on-screen controls, and fullscreen for capture. Browser print produces one 16:9 page per slide.

## 01 · What if GS/OS had carried on?

**On screen:** A modern ARM system with an Apple II soul.

**Presenter notes:** Open with the question behind the project. GS/OS 64 imagines what ProDOS and GS/OS might have become if they had continued into the modern era. This is a hobby operating system and a design exploration. Explain the thought experiment: what if the Apple II continued, and ProDOS and GS/OS evolved into 2026?

## 02 · From “what if?” to “why not?”

**On screen:** Retro computing, AI and the possibility of making it real.

**Presenter notes:** The project began as a thought experiment about an Apple II series that continued and what ProDOS and GS/OS might look like in 2026. Watching Bazyar Codes use AI in retro-game porting, Action Retro, and a creator building an OS with LLM help encouraged you to try it. The full script includes links for the video description.

## 03 · There’s a story behind the build

**On screen:** Ideas / planning / design / experiments

**Presenter notes:** Set expectations for the series: show the planning, design, choices and experimentation alongside the results and the role AI played. This was more involved than simply asking Claude to build an operating system.

## 04 · An idea with a direction

**On screen:** Small. Reusable. Understandable.

**Presenter notes:** The original design notes describe a small and lean system, with reusable pieces, multitasking from the ground up, and most commands as separate programs. It borrows the spirit of the Apple II and IIgs, while aiming to be its own system. Talk about the appeal of being able to understand the whole machine.

## 05 · A little history, honestly

**On screen:** The first commit is already version 0.7.

**Presenter notes:** The first commit in this repository is already a substantial system. It contains the boot loader, kernel, filesystem, login, shell and commands. Earlier stages are described in the design notes but are not separately preserved in this Git history. The demo today is the earliest recorded snapshot, not the first time the computer ever booted.

## 06 · Built from the ground up

**On screen:** C + a little assembly  /  64-bit ARM

**Presenter notes:** Explain the parts in plain English: assembly handles the hardware-specific entry points; C implements most of the system. The development machine builds ARM binaries and QEMU emulates the target computer. The Raspberry Pi 400 is a future hardware target in this snapshot, not a completed port.

## 07 · From power-on to prompt

**On screen:** QEMU → boot loader → kernel → init → login → shell

**Presenter notes:** Walk the sequence slowly. The loader finds the kernel on the GS/OS disk. The kernel sets up its facilities and starts init. Init starts system startup programs and login. After authentication, login starts the user environment and shell. The bootloader and kernel are projects of their own.

## 08 · Where the boundaries are

**On screen:** Apps & commands  /  libgs  /  system calls  /  kernel

**Presenter notes:** Programs run in user mode with protected memory, and request services through numbered system calls. libgs wraps those calls in functions convenient for C programs. The kernel handles mechanisms such as memory, scheduling and files; user programs handle things such as housekeeping. The original README says the scheduler is preemptive: a timer lets the kernel switch tasks.

## 09 · A filesystem with a memory

**On screen:** ProDOS ideas, designed for this machine.

**Presenter notes:** Introduce GSFS as the project’s own filesystem, inspired by ProDOS rather than presented as the ProDOS disk format. A volume name forms the root. Names can be long, case-sensitive and contain spaces; items carry file types. Files have data and resource forks. Mention that the first README says copying resource forks through the system API is future work at this point.

## 10 · Inside a GSFS volume

**On screen:** 4 KB blocks  /  volume header  /  free-space map

**Presenter notes:** The first design notes describe block zero reserved for a boot block, block one holding the volume header, and a bitmap tracking free blocks. Folder entries hold names, types, times, ownership, access and fork locations. A fork records block runs, with overflow blocks for additional runs. This is the version recorded in the first snapshot; later versions can change.

## 11 · Files belong to people

**On screen:** Owner  /  group  /  everyone / C R U D X

**Presenter notes:** Explain the five rights: create, read, update, delete and execute. They apply separately to owner, group and everyone, and the effect can differ for files and folders. Show the verbose listing in the demo rather than trying to memorise every rule. Home folders are private by default.

## 12 · A shell, not a monolith

**On screen:** Most commands are programs stored on disk.

**Presenter notes:** The shell provides the prompt, command history and navigation; most commands are separate executables in System/Commands. Apps can be APP packages: folders containing the program and package information. Login and the task menu are also programs. This is a good moment to show the on-disk layout before the live session.

## 13 · The commands at a glance

**On screen:** Explore   cat · type · online · prefix · home / Change   create · copy · move · rename · delete / Manage   tasks · user · access · help

**Presenter notes:** Introduce the groups rather than reading a long list aloud. cat lists a folder; cat -v adds ownership and permissions. type displays a text file. online lists volumes. prefix changes folder and home returns home. create makes a folder or typed file. Mention lock, unlock, owner, password, restart, shutdown and logout as other useful commands. The exact syntax is available in help or the command source.

## 14 · Let’s boot it

**On screen:** A fresh disk. A new user. A working system.

**Presenter notes:** Transition to the live demo. Run from a separate checkout and disk. Show first-time setup and login, list volumes, list the home folder, create a disposable folder, inspect cat -v and open the task menu. Close by explaining the next episode will introduce the text toolbox. Rehearse each interaction before recording.

The expanded first-person narration and step-by-step live demo are in `full-script.md`.

## Before recording

- Use this worktree’s own fresh disk image; never reuse the active development disk.
- Rehearse setup, controls and every live interaction in this historical snapshot.
- Record with a disposable account; check screen capture and audio where relevant.
- Adapt the wording to your own voice and add your own motivation and memories.
