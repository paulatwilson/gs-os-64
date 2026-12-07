# Episode 01 · presenter notes

Open `slides.html` in a browser. Use the arrow keys to move through the deck,
F11 or the fullscreen button for a clean recording, and browser print for a
16:9 PDF. The longer first-person narration and live demo are in
`full-script.md`. This deck describes the operating system at the episode's
historical milestone. Rehearse the demo before recording.

## 01 · What if GS/OS had carried on?

Introduce the thought experiment: what would the Apple II, ProDOS and GS/OS
look and feel like in 2026 if they had kept evolving? Introduce GS/OS 64 as a
hobby project exploring that question.

## 02 · What would have changed?

Explain the inspiration and the tension between keeping the character of the
Apple II and using modern ideas. Named volumes, file types and resource forks
are inspirations; ARM, memory protection and multitasking are part of the
new design. This is its own system rather than a claim of compatibility.

## 03 · Curiosity, with a plan

Describe watching Bazyar Codes, Action Retro and a creator building an OS with
LLM help. That encouraged you to try. Explain that the series will cover the
planning, design, decisions and experiments as well as collaboration with AI.
See the full script for the original links.

## 04 · A small system with deliberate boundaries

Discuss the design goals: small and understandable parts, reusable tools,
multitasking from the beginning and a familiar spirit with its own identity.

## 05 · From source code to a running computer

Most of the OS is written in C with assembly where hardware needs it. The Mac
builds ARM64 binaries and QEMU emulates the target machine. Point out the
custom boot loader, kernel and filesystem. The Pi 400 is a future target in
this snapshot, not a completed port.

## 06 · From power-on to prompt

Walk through the loader, kernel, init, login and shell in order. The loader
finds the kernel on disk; the kernel starts init; init starts startup programs
and login; login starts the user environment and shell.

## 07 · Programs ask. The kernel does.

Use the layered diagram to explain user programs, libgs wrappers, system
calls and kernel services. Programs run in protected memory and request
services from the kernel. The timer supports preemptive multitasking.

## 08 · A filesystem with a history

Introduce GSFS as a new format inspired by ProDOS and GS/OS. The volume name
forms the root. Names can be long, contain spaces, and are case-sensitive;
items carry types. Explain data and resource forks. The first snapshot's README
notes that a system call for copying resource forks was still future work.

## 09 · Inside a GSFS volume

The illustration is schematic, not to scale. The original design notes
describe 4 KB blocks, block zero reserved for a boot block, a volume header in
block one, and a bitmap of free space. Entries record metadata and locations
of fork data as runs; overflow blocks hold additional runs. The loader,
kernel and host disk tool share the filesystem implementation.

## 10 · Files belong to people

Explain the three permission sets and the five rights: create, read, update,
delete and execute. Their practical meaning differs for files and folders.
Use `cat -v` in the demo to show an actual listing.

## 11 · Small tools, working together

Explain that most commands are separate programs; `prefix`, `home` and
`logout` are shell built-ins. Group the commands by what a user can do, rather
than reading every name aloud. `help` provides a useful starting point.

## 12 · Let’s boot the system

Switch to the live demo in `full-script.md`: boot with an isolated disk, set
up a disposable account, explore with `help`, `online` and `cat -v`, create
and enter a folder, and show the task menu with Ctrl-T. Mention that the next
episode introduces the text toolbox.
