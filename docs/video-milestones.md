# GS/OS 64: video milestone guide

A first pass through the Git history, prepared 7 December 2026. The local
`video/` branches point to original commits; they do not include later fixes
or the uncommitted work on `main`. The scripts are outlines, not claims that
every suggested interaction has been rehearsed. Check each snapshot before
recording and adjust the take if it behaves differently.

The first commit already contains a kernel, loader, filesystem, login and
shell. It is the **earliest recorded version**, not necessarily the first time
the OS booted. The filesystem is already present there, so the first two
stories can use the same snapshot.

## Safely preparing a recording

Keep the active development checkout and its `hard-disk.img` separate. Each
snapshot needs its own build directory and freshly created disk: disk formats,
installed programs and startup settings change over time. Never point an old
snapshot at the development disk, and do not run `make new-disk` in the active
checkout: it deletes that checkout's disk image.

For example, from the development checkout, create a separate worktree in a
location of your choice, then run its own build:

```sh
git worktree add /tmp/gsos-video-01 video/01-first-recorded-boot
cd /tmp/gsos-video-01
make run
```

Repeat with a different path and branch for each episode. A fresh worktree
starts without a disk image; first boot asks you to create an administrator.
Use a disposable recording account and password. Consult **that snapshot's**
README for requirements and controls: the first snapshot quits QEMU with
Ctrl-A then X, while later text snapshots use Ctrl-] then X. Later graphical
versions have their own display and serial-terminal behaviour. A worktree
branch can only be checked out in one worktree at a time. When finished, from
the development checkout use `git worktree remove /tmp/gsos-video-01`; this
removes its files and recording disk, so keep anything you want first.

These branches are local and will not automatically track future development.
All candidate snapshots need an interactive rehearsal; a commit's source and
README establish the intended features, not proof that a particular demo will
work on today's machine. If one fails, try a nearby fix commit in a separate
worktree and record which version was actually filmed.

## Episode outlines

### 1. The earliest recorded boot and filesystem

**Branch:** `video/01-first-recorded-boot` · **commit:** `929dbec`

**Show:** Boot in the terminal, first-time setup, login, `help`, `online`,
`cat`, and a folder created with `create "Old Ideas"`. Run `cat` again; show
`cat -v` and the task menu with Ctrl-T if time permits.

**Say:** “This is the earliest version I have in Git. It already boots its own
kernel, logs a user in, and has a filesystem of its own. Let's look around
before the graphical interface existed.”

**Evidence:** Initial README describes the loader, GSFS, shell and task menu;
`userland/commands/create.c` documents the folder command. For a separate
filesystem episode, focus on names, file types and permissions here.

### 2. A toolbox in the terminal

**Branch:** `video/02-text-toolbox` · **commit:** `fb84e54`

**Show:** Run `tbdemo`; use Ctrl-Space to open menus, switch windows from the
Window menu, type in the notes window, then Ctrl-Q to quit.

**Say:** “Before drawing a desktop, I built the shared parts of an interface in
text: menus, windows, controls and an editing area.”

**Evidence:** `d798ee9` introduces the toolbox and demo; `fb84e54` follows with
a Makefile fix. Its README documents these controls.

### 3. A real editor

**Branch:** `video/03-gs-edit` · **commit:** `24ab8c3`

**Show:** Launch GS/Edit from the shell, type a short note and explore its
menus; rehearse opening and saving a disposable file first.

**Say:** “The toolbox is becoming useful: now the system has an editor of its
own, and the filesystem can hold the work.”

**Evidence:** `42381fc` introduces `userland/apps/gsedit.c`; `24ab8c3` contains
subsequent editor updates.

### 4. A first impression: the loading screen

**Branch:** `video/04-loading-screen` · **commit:** `078ab66`

**Show:** Record a cold boot and the loading screen, then arrive at login.

**Say:** “The system is starting to have its own personality before you even
log in.”

**Evidence:** The commit introduces Ada.64 and the loading page. Rehearse the
screen and capture timing; boot can be quick.

### 5. GS/Term arrives

**Branch:** `video/05-gs-term` · **commit:** `5deec2d`

**Show:** Boot with CLI as the start mode and show the graphical GS/Term
screen alongside the serial terminal if useful. Run `help` or `cat`.

**Say:** “The command line has moved onto the system's own graphical screen.
The shell is familiar, but the presentation is changing.”

**Evidence:** This commit adds `userland/system/gsterm.c`; its README describes
GS/Term in CLI mode. Confirm which window receives keyboard input in rehearsal.

### 6. Fonts give the machine a voice

**Branch:** `video/06-fonts` · **commit:** `4494a3b`

**Show:** Capture the boot and terminal typography; compare with the previous
recording and show the font files or specimens if useful.

**Say:** “I wanted the system to have its own typographic identity, so I began
building a family of fonts for it.”

**Evidence:** Ada.64 appears at `078ab66`, Woz.40 at `012f172`, followed by
updates and more fonts. The set present on disk and what is visibly used can
differ; check before naming a font on screen.

### 7. GS/BASIC

**Branch:** `video/07-gs-basic` · **commit:** `b5f86c5`

**Show:** Start GS/BASIC from the shell, enter a tiny numbered program that
prints a greeting and run it. Rehearse the launch command and language syntax
against this snapshot.

**Say:** “An operating system should be a place to make things. Here's the
first recorded GS/BASIC, bringing a little of that home-computer feeling back.”

**Evidence:** This commit introduces GS/BASIC; later commits add graphics and
sound. Keep those later features for later footage.

### 8. The first working windows

**Branch:** `video/08-first-windows` · **commit:** `4a08675`

**Show:** Choose Desktop start mode, launch `windowtest` from the serial shell,
then bring the test windows forward, drag and close them.

**Say:** “The desktop is still sparse, but these are real windows: separate
programs can ask the window server to put them on screen.”

**Evidence:** The commit adds `windowtest` and the window-server implementation;
the README specifically documents the serial-line demo.

### 9. BASIC learns graphics and sound

**Branch:** `video/09-basic-sound` · **commit:** `f765469`

**Show:** Prepare a short compatible BASIC graphics or PLAY example in advance;
record the screen and system audio. The preceding history includes graphics,
shape drawing and sound work.

**Say:** “BASIC can now reach beyond text: it can draw and make music.”

**Evidence:** `8a8e141` describes Super Hi-Res, `5a2041b` shape commands, and
`f765469` completes PLAY. Verify exact syntax and audio configuration in this
snapshot before filming.

### 10. Windows grow up

**Branch:** `video/10-window-resize` · **commit:** `59bf098`

**Show:** Run `windowtest` and drag a resize grip; compare with the earlier
window footage.

**Say:** “Moving windows was only the beginning. Now they can resize live and
the contents have to keep up.”

**Evidence:** This commit changes the window server and test app; its README
describes live resizing.

### 11. Scout and the desktop

**Branch:** `video/11-scout-desktop` · **commit:** `1dad83c`

**Show:** Boot to the desktop, explore Scout and open a folder. Rehearse the
mounting flow separately before including it.

**Say:** “The desktop is becoming a place to explore the computer, with Scout
bringing disks and folders into view.”

**Evidence:** `e00611e` says Scout opens windows; `1dad83c` brings Scout up at
login and adds local-drive visibility. Subsequent commits include fixes.

### 12. Applications and games

**Branch:** `video/12-desktop-apps` · **commit:** `b69eefe`

**Show:** Explore Solitaire and Music Shop, and demonstrate sound if the
snapshot supports it on the recording machine.

**Say:** “The desktop is becoming somewhere to spend time, not just a demo of
window frames.”

**Evidence:** Commit introduces Solitaire and Music Shop. Rehearse app launch
and audio; this follows several windowing fixes.

### 13. Making it yours

**Branch:** `video/13-desktop-personalisation` · **commit:** `e45533d`

**Show:** Explore the setup assistant, desktop backgrounds and context menu;
show a screen saver only after confirming how to activate it.

**Say:** “The system is beginning to feel personal, from setup through to the
look of the desktop.”

**Evidence:** `cae60cd` adds the setup wizard; `e45533d` adds backgrounds,
context menus and a screen-saver framework. A framework does not guarantee a
finished or configured saver.

### 14. The latest committed snapshot

**Branch:** `video/14-latest-committed` · **commit:** `30a10d3`

**Show:** Tour the desktop, Scout and the games available in this snapshot;
choose the features that work best in rehearsal. Oceanus and Rex Rocket are
in development, so describe their state as seen in this recording.

**Say:** “Here's where the recorded history had reached on 7 December 2026,
and there's still plenty more being built.”

**Evidence:** `b5e8734` describes Rex Rocket, early Oceanus and GUI updates;
`30a10d3` follows it. This snapshot deliberately excludes the active
uncommitted changes and will age as development continues.
