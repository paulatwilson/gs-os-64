# GS/OS 64

A hobby operating system for 64-bit ARM, imagined as the modern
successor to ProDOS and GS/OS.

This is **version 0.7**: build plan Phases 1, 2 and 3 are done, plus C R U D X access.

## What it does so far

**Phase 1: Foundations**

- Boots with the rainbow banner; memory protection and caches on
- Heartbeat timer and true preemptive multitasking

**Phase 2: Disks and files**

- Our own boot loader, disk driver and filesystem: volume name as root,
  file types, data and resource forks, owners, permissions, case-sensitive
  long names with spaces
- Fragmentation handled the Linux and macOS way: files placed near their
  folder, in one piece where possible, never refused while there's space

**Phase 3: Programs, the shell, users and the task menu**

- **Programs run in user mode**, each in its own protected memory. One
  that crashes is stopped on its own; nothing else is affected.
- **The system call API**: programs ask the kernel for everything by
  number, like ProDOS, GS/OS, Linux and macOS. See
  `common/include/gs_api.h`.
- **libgs**: the C library programs use (`userland/include/gs.h`).
- **init**: the first program, like launchd on macOS or systemd on Linux.
  It starts everything in `System/Startup`, then **login**, and restarts
  anything that stops (giving up after 5 quick failures).
- **First-time setup**: on a new disk, login asks for the first admin's
  name, password, colour and start mode.
- **Login**: type your user name and password (names are never listed).
  Passwords are stored salted and hashed with PBKDF2-SHA256, never as
  text, in `System/Accounts`, which only the system and admins can read.
- **After login**: your colour, your `Home` (`Users/<name>`, private to
  you), the task menu, and anything in your `Home/Startup` folder (like
  macOS LaunchAgents). `logout` stops everything you started.
- **Access**, enforced by the kernel: the owner, the group and everyone
  else each get five letters, C R U D X:
  - **C** create: add things inside a folder
  - **R** read: open a file; look inside or go through a folder
  - **U** update: change it, or rename it
  - **D** delete: delete it (or move it to another folder)
  - **X** run: run a program or an APP

  For example `-RUD- -R--- -R---` is a file its owner can change and
  everyone can read. Admins can do everything. `System/Users` is a public
  list of names (no passwords) so any program can show "paul" rather
  than a number. Older disks are upgraded automatically.
- **Homes**: each user has `Apps`, `Desktop`, `Documents` and `Startup`
  in their private home. Apps in `/Apps` are for everyone (admins
  install them); apps in `Home/Apps` are just for you.
- **The task menu**: press **Ctrl-T** anywhere. Up/Down to move, S to
  stop a task, Tab for the Activity view, Esc to close. (Over a terminal
  Ctrl+Alt+Esc can't be detected, so Ctrl-T is used, the same key macOS
  and BSD terminals use for task status.)
- **Tidy**: a start-up item that keeps the disk healthy when the computer
  is idle: it makes fragmented files whole and gives back space from
  emptied folders. An ordinary program, using only the public API.
- **The shell**: ProDOS style, with a coloured prompt, `Home`, quotes for
  names with spaces, up/down history, three-letter short names, and Tab
  to finish command and file names (Tab twice lists the choices).
- **`cat -v`** shows each item's owner, group and access: three blocks
  of five letters (owner, group, everyone), always C R U D X. Green is
  allowed, a grey dash is not.
- **Commands**, each a separate program in `System/Commands`:
  `catalog` (`cat`, `cat -v`), `type`, `create`, `delete`, `rename`,
  `copy`, `move`, `lock`, `unlock`, `online`, `tasks`, `user`,
  `password`, `access`, `owner`, `help`, `restart`, `shutdown`, plus
  `prefix`, `home` and `logout` built into the shell. Type `help` to see
  them all.
- **Apps** live in `Apps` as packages: a folder of type APP holding the
  program and a hidden `package.info` that names it. The first is
  **Defrag**: type `Defrag` to make every file whole and give back folder
  space straight away. Deleting the `Defrag` folder removes it completely.

## Run it on your Mac

You only need to do steps 1 and 2 once.

**1. Install Homebrew** (skip if you have it)

Follow the instructions at https://brew.sh

**2. Install the tools**

```
brew install qemu llvm lld
```

**3. Build and run**

Open Terminal in the `gsos64` folder, then type:

```
make run
```

**4. Quit**

Press `Ctrl-A`, let go, then press `X`.

## Commands

| Command           | What it does                                  |
| ----------------- | --------------------------------------------- |
| `make`            | Build everything                              |
| `make run`        | Boot GS/OS 64 through our own boot loader     |
| `make run-kernel` | Boot the kernel directly, skipping the loader |
| `make new-disk`   | Throw away the disk image and start fresh     |
| `make clean`      | Delete build files (keeps the disk image)     |

## The disk image

GS/OS 64's hard disk is the file `hard-disk.img`. It's made the first
time you build. After that, only the system files on it are
updated, so anything GS/OS 64 saves is kept. Disks made by older
versions are upgraded automatically.

You can look inside it or add files from your Mac with `mkvol`:

```
build/tools/mkvol list   hard-disk.img
build/tools/mkvol list   hard-disk.img System
build/tools/mkvol add    hard-disk.img "my notes.txt" "Documents/My Notes" TXT
build/tools/mkvol get    hard-disk.img "Read Me" readme-copy.txt
build/tools/mkvol folder hard-disk.img "Documents/Old Ideas"
build/tools/mkvol delete hard-disk.img "Documents/My Notes"
build/tools/mkvol defrag hard-disk.img
build/tools/mkvol app    hard-disk.img "Apps/My App" my-binary "my app"
build/tools/mkvol access hard-disk.img "Read Me" "-RUD- -R--- -R---"
build/tools/mkvol lock   hard-disk.img "Read Me"
```

`list` also shows how many pieces each file is in.

## If something goes wrong

- **"clang: No such file"**: run `brew install llvm` again.
- **"ld.lld: not found"**: run `brew install lld`.
- **"No available formula with the name lld"**: your Homebrew bundles
  lld inside llvm. Just run `brew install qemu llvm`.
- **"Can't start GS/OS 64"** from the boot loader: run `make new-disk`.

## How the code is laid out

```
kernel/
  arch/aarch64/    ARM-specific: boot, interrupts, memory maps, power
  hal/qemu-virt/   Hardware layer for QEMU (the Pi 400 gets its own)
  core/            The kernel: start-up, timer, memory, scheduler,
                   files, programs and the system calls
  lib/             Kernel helpers
  include/         Kernel headers
common/            Shared by kernel, boot loader, programs and mkvol:
                   filesystem, disk driver, the API, formatting, dates
loader/            The boot loader
userland/
  include/gs.h     libgs: the library programs use
  lib/             libgs itself
  system/          init, login, shell, taskmenu and tidy
  commands/        one file per command
  apps/            one file per app (built into an APP package)
tools/             mkvol, the Mac disk tool
disk/              Files copied onto a new disk image
```

On the disk:

```
/Hard Disk/System/kernel          the kernel (SYS)
/Hard Disk/System/init            the first program
/Hard Disk/System/login           login and first-time setup
/Hard Disk/System/shell           the shell
/Hard Disk/System/taskmenu        the task menu (Ctrl-T)
/Hard Disk/System/Accounts        user accounts (system and admins only)
/Hard Disk/Users/<name>           each user's private home
/Hard Disk/System/Startup/        start-up items (tidy)
/Hard Disk/System/Commands/       one program per command (locked)
/Hard Disk/Apps/Defrag            the Defrag app (an APP package)
```

## Writing your own program

```c
#include "gs.h"

int main(int argc, char **argv)
{
    printf("Hello from GS/OS 64\n");
    return 0;
}
```

Save it as `userland/commands/hello.c` and run `make`. It's built and
copied to `System/Commands` automatically, so typing `hello` in the
shell runs it straight away.

## Next steps

Phase 4: the desktop. Graphics, our font, the startup screen, mouse and
keyboard, windows, the Finder and menus. Also worth adding first: a
system call for resource forks, so `copy` can copy them too.

## Licence

GS/OS 64 is free to use, study, change and share for **non-commercial** purposes,
under the [PolyForm Noncommercial License 1.0.0](LICENSE.md). Anything you
share must include the licence and this notice:

    Required Notice: Copyright (c) 2026 Paul A.T. Wilson (https://github.com/paulatwilson/gs-os-64)

For commercial use, please get in touch.
