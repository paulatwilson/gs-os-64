# Episode 01 — GS/OS 64

A draft for the first video. Slide numbers match `slides.html`. The demo uses
this branch's operating system and its own disk image.

## 1–2 · The idea

“What if the Apple II had never been discontinued? What if ProDOS and GS/OS
had continued to evolve? What would they look and feel like in 2026?

“That thought experiment is where GS/OS 64 started. I wanted to take some of
the ideas I liked from those systems and see what I could build for modern
hardware.

“In this episode I’ll explain the design, the filesystem and how the pieces
fit together. Then I’ll boot it and show you around the command line.”

## 3 · How I got started

“I’d been watching Bazyar Codes use AI to help port retro games to the Apple
IIgs, as well as videos from Action Retro. Then I saw Wagners Tech Talk
building an operating system with the help of large language models. That
convinced me to give this a try.

“I’ve used Claude to help build GS/OS 64. To do that, I’ve had to learn how
operating systems work, make decisions about the design and work through the
results. I’ll share that process in this series, including the concepts I’ve
had to understand along the way.”

**Links for the video description:**

- Bazyar Codes: https://www.youtube.com/@BazyarCodes
- Action Retro: https://www.youtube.com/watch?v=HEheu_r9UGw
- Wagners Tech Talk: https://www.youtube.com/watch?v=OnTmXMM7lDE

## 4 · The design

“GS/OS 64 has its own boot loader, kernel and filesystem. The kernel has
plenty to keep it busy: memory, scheduling and file access, for a start.
Login, the shell and the commands run as separate programs.”

## 5 · The building blocks

“Before looking at the code, it helps to understand the jobs an operating
system has to do. Something has to start it: that’s the boot loader’s job.
The kernel then manages memory and gives programs time on the processor. It
also provides a way for programs to ask for the services they need.

“A filesystem keeps track of files and where their contents are stored. A
disk driver handles the reads and writes to the device. Those are the main
pieces we’ll follow through the system in a moment.”

## 6 · The machine

“The system is written mostly in C, with some ARM assembly for the parts
that need it. I build it on my Mac and run it in QEMU, which gives it an
emulated 64-bit ARM computer and a virtual disk. The Raspberry Pi 400 is a
future target.”

## 7 · Starting the system

“Let’s see how we get from boot to a prompt. The boot loader mounts the
GS/OS filesystem, finds `System/kernel`, loads it into memory and starts it.

“The kernel sets up memory, interrupts and the scheduler, then mounts the
disk. It starts `init`, which runs the system startup programs and starts
login. Login sets up the user’s session and starts the shell.”

## 8 · The architecture

“Programs run in user mode, with their own protected memory. When a program
needs to use a file or another system service, it asks the kernel through a
system call. The `libgs` library provides C functions for those calls.”

## 9 · Inside the kernel

“Here’s Colonel Kernel’s department. The process code starts programs, and
the scheduler decides which task runs. The memory manager keeps track of
pages and gives each program its own address space. File access checks who
can open what.

“GSFS knows how the disk is organised; the virtio driver reads and writes
the blocks. The hardware-specific layer keeps the QEMU board details in one
place, which should help when I come to support another machine.”

## 10 · The timer and scheduler

“The ARM timer raises an interrupt through the GICv2 interrupt controller.
The kernel’s interrupt handler updates the timer and calls the scheduler,
which can save the current task’s state and switch to another task.”

## 11 · Following a file request

“Let’s give one of these little files something to do. If I type `type`
followed by a filename, the shell finds and starts the `type` program.

“The program calls `gs_open` and `gs_read` through libgs. Those become system
calls. The kernel resolves the path and checks whether the user can read it.
GSFS looks up the file and reads its data fork; the virtio block driver reads
from the virtual disk. The data comes back through the kernel and libgs to
the program, which writes it to standard output and the serial console.”

## 12–13 · The filesystem

“GSFS is the filesystem I’ve built for GS/OS 64. It takes ideas from ProDOS
and GS/OS: the volume name forms the root of a path, files have type codes,
and a file can have both a data fork and a resource fork. Names can be long,
contain spaces and are case-sensitive.

“On disk, GSFS uses four-kilobyte blocks. Block zero is reserved for a boot
block. Block one holds the volume header, including the root folder entry.
After that is a bitmap that records which blocks are in use.

“Folders contain entries for their files. An entry holds the name, type,
dates, ownership and permissions, along with the locations of the file’s
forks. Each fork records its first four runs of blocks in the entry; if it
needs more, it can use overflow blocks. A run is a sequence of consecutive
blocks, which lets the filesystem describe a file without listing every
block individually.

“The boot loader, the kernel and the host-side disk tool share the filesystem
implementation, so they all understand the same format. The format supports
resource forks at this stage; copying them through the system API is still
work for later.”

## 14 · Users and access

“Each item has an owner, a group and permissions for those two and for
everyone else. The rights are create, read, update, delete and execute.
They apply differently to files and folders: create, for example, lets you
add things inside a folder. We’ll look at the permissions in a listing.”

## 15 · The command line

“The shell gives us a prompt and keeps command history. `prefix` changes the
current folder and `home` takes us back. Most of the other commands are
separate programs stored on the disk.

“There are commands to list and read files, make folders, copy and move
things, and manage users and access. Let’s try a few.”

## 16 · Live demo

**Preparation:** Run `make run` from this episode’s worktree, using its own
fresh disk. Create a disposable administrator on first boot and choose CLI
mode. Keep credentials off camera. QEMU quits with Ctrl-A, then X. Rehearse
the commands before recording.

1. **Boot and log in.** Show the startup messages and first-time setup.
2. **Find the commands.** Run `help`. “This lists the commands available.”
3. **Find the disk.** Run `online`. “This shows the available volumes.”
4. **Look at home.** Run `home`, then `cat`. “This lists the current folder.”
   Run `cat -v` and point out the type, owner and access columns.
5. **Make a folder.** Run `create "Old Ideas"`, then `cat` to show it.
   Run `prefix "Old Ideas"` to enter it, `prefix` to show the current path,
   then `home` to return. Use a fresh disk or a different name if needed.
6. **Show running tasks.** Press Ctrl-T. Use the arrow keys to move around,
   Tab for Activity, then Esc to close.
7. **Finish.** “That’s the command-line system so far. Next time, we’ll look
   at the text toolbox: menus, windows and controls for programs.”
