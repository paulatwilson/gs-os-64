# Episode 01 — full script and demo plan

This is a first-person draft to make your own. The project’s personal origin
is not recorded in the source, so add your own story at the marked point.
Technical details below describe the first recorded commit, `929dbec`.

## Opening — slide 1

“Today I want to show you a project I’ve been building: an operating system
called GS/OS 64. The idea is to imagine what Apple’s ProDOS and GS/OS might
have become if they had continued into the modern era — and then actually
build something inspired by that idea.

“This is a hobby project, and it’s also a way to explore how a computer works
when you start at the bottom. In this first episode I’ll explain the design,
the pieces that make it work, and the filesystem. Then we’ll boot the earliest
version I have recorded and try it out.”

**Personal insert:** Say what drew you to this project, what the Apple II or
IIgs means to you, and what you hope to learn or make. These are yours to tell.

## The design — slides 2–3

“I wanted a system that feels small enough to understand, with parts that can
be reused. Multitasking is part of the design from the start. And most of the
commands you type are individual programs, rather than features permanently
built into the shell.

“An important bit of context: the first commit I have is already labelled
version 0.7. By then, there was a boot loader, a kernel, a filesystem, user
accounts and a command line. The earlier steps are described in my design
notes, but I can’t honestly show each of them as separate commits. What you’re
about to see is the earliest recorded version.”

## Building the machine — slides 4–6

“GS/OS 64 is written mostly in C, with a little assembly for the parts that
need to speak directly to the processor. It targets 64-bit ARM. For this
episode I’m developing on a Mac and running the system inside QEMU, which
provides an emulated computer. The design also has a Raspberry Pi 400 in mind
for later; in this version that’s a goal, not a completed hardware port.

“When the machine starts, my boot loader finds the kernel on the disk and
starts it. The kernel gets the foundations ready — memory, the timer, tasks,
and access to the disk — then starts the first user-space program, init.
Init starts the system’s startup programs and login. After a user logs in,
their shell starts and we finally get a prompt.

“Programs run in user mode, each in its own protected memory. When a program
needs the kernel to do something, it makes a system call. A small library,
libgs, wraps those calls so C programs can use them more conveniently. The
timer drives preemptive multitasking: the system can switch between tasks,
rather than waiting for one program to give up control.”

## The filesystem — slides 7–9

“The disk is not just a Linux filesystem with a different name. GS/OS 64 has
its own filesystem, GSFS. It takes ideas from ProDOS and GS/OS but has its own
format. A disk’s name is the root of its paths. Names can be long and contain
spaces, and they are case-sensitive. Files carry type codes, so the system
doesn’t have to rely on a filename extension to know what something is.

“Files can have a data fork for their contents and a resource fork for other
associated data — an idea familiar from the Apple world. In this early build,
the README still lists the system call needed for copying resource forks as
future work, so I won’t pretend every operation supports them yet.

“Underneath, the disk is organised in four-kilobyte blocks. There’s a volume
header and a bitmap that records which blocks are free. Folders hold entries
with the item’s name, type, dates, ownership, access and the locations of its
forks. Space for a fork is recorded as runs of blocks, with overflow blocks
when more runs are needed. The same filesystem implementation is shared by
the boot loader, kernel and the host-side disk tool.

“Files and folders also have an owner, a group and permissions for the owner,
the group and everyone else. The five letters are C, R, U, D and X: create,
read, update, delete and execute. What a permission means depends on whether
we’re talking about a file or a folder. I’ll show the listing in a moment.”

## The command line — slides 10–11

“The shell gives us the prompt, remembers previous commands and lets us move
around. Most commands are separate programs stored on the disk. That makes a
nice distinction: the shell runs a tool, the tool asks the kernel for a
service, and the kernel does the protected work.

“For looking around there’s `cat`, `type` and `online`; `prefix` changes the
current folder and `home` brings us back. For changing things there’s
`create`, `copy`, `move`, `rename` and `delete`. There are also commands for
users, permissions and tasks. You don’t need to remember them all — `help` is
there on the machine.”

## Live demo — slide 12, then switch to the OS

**Before recording:** Use a separate worktree and its own new disk image.
`make run` builds and starts this snapshot. On its first boot, create a
disposable administrator and select CLI mode. Rehearse the prompts and keep
any credentials off camera. The first version’s QEMU escape is Ctrl-A, then X.

1. **Boot and setup.** Let the boot and first-time setup be visible; log in.
   Say: “That’s our boot loader, kernel, setup and login getting us to a
   working shell.”
2. **Discover the system.** Enter `help`, then `online`. Explain that the
   first lists commands and the second shows volumes.
3. **Explore home.** Enter `home`, `cat`, then `cat -v`. Point out item types,
   ownership and the three groups of permissions in the verbose listing.
4. **Create and navigate.** Enter `create "Old Ideas"`, `cat`, then
   `prefix "Old Ideas"`. Run `prefix` to show the current path and `home` to
   return. Use a fresh recording disk or a different name if the folder exists.
5. **Tasks.** Press Ctrl-T, show the list, use Tab for the Activity view if
   available, and Escape to close. Avoid stopping essential system tasks.
6. **Close.** “That is the earliest snapshot: a real shell on top of a
   custom kernel and filesystem. Next time I’ll start building a shared text
   toolbox — menus, windows and controls before we have a desktop.”

Commands and controls are backed by this snapshot’s README and source, but
should still be tested interactively on the recording machine.
