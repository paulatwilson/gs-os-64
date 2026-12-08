# Episode 01 — GS/OS 64

A draft for the first video. Slide numbers match `slides.html`, where each step of a step-through slide (3–6, 12–15, 16–19, 24–29, 30–34) has its own number. The demo uses
this branch's operating system and its own disk image.

## 1 · Welcome to My Life in 8-Bits & Pieces

“Welcome to My Life in 8-Bits and Pieces. You can call me Nibble. On this show I’m building my own operating system, chatting with people who keep old computers running, and playing 8-bit games, including ones people are still writing today.

“First up is my homebrew project, GS/OS 64. I’ll boot it up and show you around. Before we get to the prompt, though, what does an operating system actually do?”

## 2 · What is an operating system?

“Say you’ve just drawn a picture and you want to keep it. You give it a name and hit Save. The paint program knows what you drew. The operating system knows how to put it on disk so you can open it tomorrow. Looking after the hardware and giving programs a way to use it is what an operating system does.”

## 3 · Apple DOS

“The original Apple II could save programs on an ordinary cassette recorder. Imagine your program is halfway along the tape. First you have to wind to the right spot. With the Disk II drive and Apple DOS in 1978, you could ask for a file by name. DOS worked out where it lived on the floppy.

## 4 · ProDOS

“Now put a whole box of floppies’ worth of work on a hard disk. One long catalogue would be a pain. ProDOS let you organise files into directories. On my disk called WORK, the sunset drawing goes in ART.

## 5 · ProDOS 16

“In 1986 Apple introduced the IIGS. GS stood for graphics and sound. Imagine painting that sunset from a palette of 4,096 colours, or writing a tune with sampled instruments on the Ensoniq sound chip. Those were features of the new machine. It had a 16-bit processor, and ProDOS 16 gave programs written for it a way to load and save their work on the familiar ProDOS disks.

## 6 · GS/OS

“Underneath, ProDOS 16 still handed disk requests to 8-bit code. In 1988 GS/OS replaced that with a native 16-bit system. Files loaded faster, and your hard disk still used the same ProDOS format. The IIGS already had a graphical Finder. Now picture opening WORK with the mouse, double-clicking ART, and there’s the sunset. That’s the desktop I had in mind when I started asking…”

Background reading for the presenter. [Computer History Museum on Apple II DOS](https://computerhistory.org/blog/apple-ii-dos-source-code/), [the 1986 Apple IIGS brochure](https://www.cvxmelody.net/Introducing%20the%20Apple%20IIGS%20brochure%20%281986%20UK%29%20%26%20Apple%20UK%20Retail%20Price%20List%20Autumn%201986.pdf) and [Apple II History on ProDOS and GS/OS](https://www.apple2history.org/history/ah15/).

## 7 · The idea

“What if the Apple II had never been discontinued? What if ProDOS and GS/OS
had continued to evolve? What would they look and feel like in 2026?

## 8 · The starting point

“That thought experiment is where GS/OS 64 started. I wanted to keep the ideas
I liked from those systems: named volumes, file types, resource forks, and a
system that feels approachable. And I wanted to build it for modern hardware:
64-bit ARM, with protected programs and proper multitasking.

“In this episode I’ll explain the design, the filesystem and how the pieces
fit together. Then I’ll boot it and show you around the command line.”

## 9 · Who inspired me to try?

“Bazyar Codes is Jawaid Bazyar, and he makes GS², or GSSquared: an emulator for the Apple II and the IIgs. It runs on a Mac, Windows, Linux or straight in a web browser, so anyone can boot a IIgs without owning one. He’s also been using AI to help with Apple IIGS game ports, and that caught my attention.

“Action Retro scratches a different itch. Give him a vintage Mac and pretty soon the case is open. How much faster can you make it? I love that willingness to take the lid off and find out.

“Then there’s Wagner’s TechTalk. Watching him build his own operating system with AI, and seeing it actually boot, made me want to sit down and try it for myself.

“The 8-Bit Guy gets at why I care about these machines in the first place. You can spend hours bringing one back to life, and then put a *new* game in it. He wrote *Petscii Robots* and brought it to the Apple II. I love that there’s still something new to play.

“RetroBytes digs into the strange corners of computing history: the machines and ideas that didn’t quite make it. I can never resist a good rabbit hole.

“Grow Now! Games is a UK indie developer building *ASCII City*, a whole cyberpunk city you can walk around, drawn entirely in text characters, on an engine he wrote himself. Proof that you don’t need fancy graphics to make something you can lose hours in.

“Nostalgia Nerd tells the stories behind old tech, and makes the history as much fun as the hardware.

“And ctrl-alt-rees is always tinkering with something on the bench. That ‘let’s see what this does’ feeling is exactly what this channel’s about.”

**Links for the video description**

- [Bazyar Codes](https://www.youtube.com/@BazyarCodes) and [GSSquared](https://gssquared.net)
- [Action Retro](https://www.youtube.com/watch?v=HEheu_r9UGw)
- [Wagner’s TechTalk on building WOS](https://www.youtube.com/watch?v=OnTmXMM7lDE)
- [The 8-Bit Guy](https://www.the8bitguy.com/)
- [RetroBytes](https://www.youtube.com/@RetroBytesUK)
- Grow Now! Games: https://www.grownowgames.com
- [Nostalgia Nerd](https://www.youtube.com/@nostalgianerd)
- [ctrl-alt-rees](https://www.youtube.com/@ctrlaltrees)

## 10 · The building blocks

“Before I show you mine, it helps to know the jobs any operating system has
to do. Something has to start it: that’s the boot loader’s job. The kernel
then manages memory and gives programs time on the processor. It also
provides a way for programs to ask for the services they need: system calls.

“A filesystem keeps track of files and where their contents are stored. A
disk driver handles the reads and writes to the device. Those are the main
pieces we’ll follow through the system in a moment.”

## 11 · The design

“So what goes where in GS/OS 64? It has its own boot loader, kernel and
filesystem. The kernel has plenty to keep it busy: memory, scheduling, access
checks and system calls, for a start. Login, the shell and the commands run
as separate programs, outside the kernel.

“The boot loader, the kernel and the disk tool on my Mac all share the same
filesystem code, so they can’t disagree about the format. And everything
that’s specific to one machine lives in its own small layer.”

## 12 · C and assembly

“So how does it get from source code to a running computer? Most of GS/OS 64
is written in C. A little ARM assembly handles what C can’t: the very first
instructions, and the switch from one task to another.”

## 13 · ARM64 programs

“I build it on my Mac with a cross-compiler, Clang. It turns the C into
64-bit ARM machine code, which the Mac itself won’t run.”

## 14 · QEMU

“So it runs in QEMU, which pretends to be a 64-bit ARM computer. It gives
GS/OS 64 a processor, memory, a virtual disk and a serial line to type on,
all made of software.”

## 15 · GS/OS 64

“From there, my own boot loader, kernel and filesystem take over. For now it
talks through a text terminal. One day I’d like the same code running on real
hardware: a Raspberry Pi 400.”

## 16 · The boot loader

“Let’s see how we get from switching on to a prompt. The boot loader is the
first GS/OS 64 code to run. It mounts the disk, finds `System/kernel`, loads
it into memory and starts it.”

## 17 · The kernel

“Colonel Kernel takes charge. He sets up memory, interrupts, the scheduler
and the timer, mounts the disk, then starts the first program, `init`.”

## 18 · init

“`init` is a bit like launchd on a Mac. It starts the background programs in
`System/Startup`, such as Tidy, which keeps the disk in order. Then it starts
login.”

## 19 · Login

“Login asks for a user name and password. If they match, it welcomes you,
starts your shell and the task menu, and there’s the prompt.”

## 20 · The architecture

“So here’s the big picture, one piece at a time.

“One: every program runs in user space, each in its own protected memory:
init, login, the shell, and commands like `type`. If one crashes, nothing
else is hurt. Two: programs never touch the hardware. They call libgs, the C
library, which turns each request into a system call.

“Three: `svc #0` hands over to the kernel, which runs with full privileges.
Its dispatcher reads the call’s number and passes the job on. Four: process
and scheduler starts programs and shares the processor between them,
switching on every tick of the timer. Five: the memory manager hands out
memory a page at a time, and gives each program its own address space, so one
can’t touch another’s. Six: files and access opens files on a program’s
behalf, and checks who may do what. Seven: GSFS knows how the disk is laid
out, and the drivers talk to the virtual disk and the serial line.

“And eight: under it all, QEMU plays the hardware: an ARM processor with its
timer, memory, a virtual disk and a serial terminal.”

## 21 · Inside the kernel

“Here’s Colonel Kernel’s department. The process code starts programs, and
the scheduler decides which task runs. The memory manager keeps track of
pages and gives each program its own address space. File access checks who
can open what.

“GSFS knows how the disk is organised; the virtio driver reads and writes
the blocks. The hardware-specific layer keeps the QEMU board details in one
place, which should help when I come to support another machine.”

## 22 · The timer and scheduler

“The ARM timer raises an interrupt through the GICv2 interrupt controller.
The kernel’s interrupt handler updates the timer and calls the scheduler,
which can save the current task’s state and switch to another task.”

## 23 · Following a file request

“Let’s give one of these little files something to do, and follow it all the
way down and back. I type `type "Read Me"`.

“One: the shell finds `type` in System/Commands and starts it as a new
program. Two: `type` asks to open the file with `gs_open`, then to read it
with `gs_read`. Three: libgs turns each of those into a system call. The
call’s number goes in a register, and `svc #0` hands over to the kernel.

“Four: the kernel walks the path, folder by folder, and checks I’m allowed to
read each one, and the file. Five: GSFS finds the file’s entry and the runs of
blocks that hold its data. Six: the disk driver asks the virtual disk for
those blocks. And seven: QEMU reads them from the disk image, which is just a
file on my Mac.

“Then it all comes back up the same way, and the kernel copies the data into
`type`’s own memory. Eight: `type` writes it out, and there’s the text in the
terminal.”

## 24 · Names

“GSFS is the filesystem I’ve built for GS/OS 64, and it’s where a lot of the
Apple II comes through. As in ProDOS, the disk’s name is the root of every
path: my notes live at `/Hard Disk/Users/nibble/My Notes`. Unlike ProDOS,
names can be long, have spaces and care about capitals, so My Notes and
my notes are two different files.”

## 25 · Types, not extensions

“Like ProDOS, every file carries a type code, so names don’t need .txt or
.exe on the end. TXT is text. BIN is a program you can run. SYS is the system
itself: the boot loader won’t even start a kernel that isn’t marked SYS.”

## 26 · Apps are packages

“Then there’s APP. An APP is a folder that behaves like one program. Say I’ve
written Note Pad: the Note Pad folder holds the program and a hidden file,
`package.info`, that says which program to run. Type its name and it runs.
Delete the folder and the app is gone, every last piece of it. No installer,
nothing left behind.”

## 27 · Two forks

“Like GS/OS, a file can have two parts. The data fork is what’s in it: the
words, or the picture. The resource fork holds the extras, such as its icon,
its menus and its sounds. The format has both today; copying resource forks
from program to program is still work for later.”

## 28 · Looks after itself

“GSFS also looks after itself. It defragments itself: when a file’s saved,
it goes near its folder, in one piece wherever it can. And if a file does end
up in bits, Tidy quietly puts it back together when the computer isn’t busy.

“Since this build I’ve added safe saving too. When you save, the new copy is
written beside the old one, and it only takes over once it’s complete. So if
the power goes halfway through a save, you still have your old file, whole.”

## 29 · Security from the start

“And this is the one I’m proudest of. ProDOS was built for one person at one
computer. GSFS was built for several people from day one. Every file and
folder has an owner, a group and its own access, kept right in its entry,
and the kernel checks it on every request. Let me show you how that works.”

## 30 · Who you are

“It starts at login. When I log in as nibble, every program I start runs as
me: my user, and my group, users. So when `type` asks to open a file, the
kernel knows exactly who’s asking.”

## 31 · Three blocks

“Every file and folder carries three blocks of five letters: one for its
owner, one for its group and one for everyone else. Here, My Notes is mine,
so I get the first block. The kernel only ever uses one block: the owner’s
if it’s yours, the group’s if you share its group, otherwise everyone’s.”

## 32 · Five letters

“The letters are C, R, U, D and X: create, read, update, delete and run.
They mean slightly different things on a folder. R on a folder lets you look
inside it and go through it, so if my home folder is private, everything in
it is private too, however it’s set.”

## 33 · The kernel checks

“So say Sam tries to open my notes. The kernel walks the path one folder at
a time. Hard Disk: Sam can read it. Users: fine. Then my home: that’s private
to me, so Sam’s stopped right there, before the file’s even looked at. If he
got that far, the kernel would check the letter for the job: R to open it, U
to change it, D to delete it.”

## 34 · The extras

“A few extras on top. Admins, and the system itself, can do anything. A
locked file can’t be changed until it’s unlocked, ProDOS-style, and all the
commands come locked. Run as owner lets a program act as its file’s owner,
which is how `password` can update the accounts file for you. And passwords
are never stored: only a salted hash of them.”

## 35 · On disk


“So what does that look like on the disk itself? GSFS uses four-kilobyte
blocks. Block zero is reserved for a boot block. Block one holds the volume
header, including the root folder entry. After that is a bitmap that records
which blocks are in use.

“Folders contain entries for their files. An entry holds the name, type,
dates, ownership and permissions, along with the locations of the file’s
forks. Each fork records its first four runs of blocks in the entry; if it
needs more, it can use overflow blocks. A run is a sequence of consecutive
blocks, which lets the filesystem describe a file without listing every
block individually.

“The boot loader, the kernel and the host-side disk tool share the filesystem
implementation, so they all understand the same format.”

## 36 · The command line

“The shell gives us a prompt and keeps command history. `prefix` changes the
current folder and `home` takes us back. Most of the other commands are
separate programs stored on the disk.

“There are commands to list and read files, make folders, copy and move
things, and manage users and access. Let’s try a few.”

## 37 · Live demo

**Preparation:** Run `make run` from this episode’s worktree, using its own
fresh disk. Create a disposable administrator on first boot and choose CLI
mode. Keep credentials off camera. QEMU quits with Ctrl-A, then X. Rehearse
the commands before recording.

1. **Boot and log in.** Show the startup messages and create the recording account as `nibble`.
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
   at the text toolbox: menus, windows and controls for programs.” Then roll
   the outro (`Outro.mp4`).
