# GS/OS 64

A hobby operating system for 64-bit ARM, imagined as the modern
successor to ProDOS and GS/OS.

This is **version 0.8**: build plan Phases 1, 2 and 3 are done, plus C R U D X access,
and the Toolbox for windowed programs.

## What it does so far

**Phase 1: Foundations**

- Boots with the rainbow banner; memory protection and caches on
- Heartbeat timer and true preemptive multitasking
- Each program has its own memory map with its own ASID. With PAN on
  (QEMU now runs a Cortex-A76), the kernel can only touch a program's
  memory through checked copies, so a kernel bug can't quietly read or
  write it

**Phase 2: Disks and files**

- Our own boot loader, disk driver and filesystem: volume name as root,
  file types, data and resource forks, owners, permissions, case-sensitive
  long names with spaces
- Fragmentation handled the Linux and macOS way: files placed near their
  folder, in one piece where possible, never refused while there's space
- A folder's modified date changes when something in it is created,
  deleted, renamed or moved in or out, as in Unix
- Saving is safe: a file's new contents go to free space first, and the
  file switches over only when they're complete, so a crash or a full
  disk mid-save keeps the old file. There's no size limit but the disk
  (the old 64 MB limit is gone). Not yet tested in QEMU

**Phase 3: Programs, the shell, users and the task menu**

- **Programs run in user mode**, each in its own protected memory. One
  that crashes is stopped on its own; nothing else is affected.
- **The system call API**: programs ask the kernel for everything by
  number, like ProDOS, GS/OS, Linux and macOS. See
  `common/include/gs_api.h`.
- **libgs**: the C library programs use (`userland/include/gs.h`). It's
  a real library (`libgs.a`): each program keeps only the parts it uses,
  down to single functions (`USER_LDFLAGS` in the Makefile), so most
  commands are about 35 to 50 KB.
- **Memory while running**: programs can ask for more memory and give it
  back. libgs has `malloc`, `calloc`, `realloc` and `free`. Big pieces
  go straight back to the system when freed. A program that runs off the
  end of its memory is stopped.
- **Full-screen programs**: libgs can move the cursor, clear, find the
  screen size and read arrow keys and other special keys as single keys.
  A full-screen program is asked to redraw itself when you switch back
  to its shell, and the shell's screen comes back when it ends. These
  are the building blocks for a text editor. Keys held with Shift,
  Ctrl or Alt are read too (Shift-Left, Ctrl-Page Up), and Ctrl-Space
  reaches programs.
- **App settings**: each app keeps each person's settings in
  `Home/Settings/<app>.ini`, private to them, as `name = value` lines.
  libgs reads and writes them (`userland/include/settings.h`), keeping
  comments and any lines the app doesn't know.
- **Databases**: libgs keeps files of records, each found by a key, like
  Btrieve (`userland/include/db.h`). The file is plain text, one record
  per line, sorted, so `type` shows it. The name lists will be the first
  to use it; `mkvol` shares the same code (`common/gsdb.c`).
- **Name lists** (built 5 Dec 2026): libgs reads every app package, checks
  its aliases and settles clashes, keeping `System/Names` and your own
  `Home/Settings/Names` up to date (`userland/include/names.h`).
  `System/nameupdate`, a SYS program that runs as the system, updates
  `System/Names` at startup, and the shell starts it before a command
  if `System/Commands` or `/Apps` has changed. It's quiet unless
  something goes wrong (`nameupdate -v` prints everything). `mkvol` writes
  `System/Names` too, so a new disk starts with it. The lists are hidden.
  The shell finds commands and apps by name and alias in the lists,
  keeps your own list up to date, and asks once if your app wants a
  name an `/Apps` app has ("use mine?"). If a list can't be read, it
  looks in the folders by full name instead, with a grey note.
  The `names` command lists name clashes (`names -a`: every name too),
  and `help` builds its list from `System/Names` and each command's
  description. At login, your first shell notes clashes found since
  your last login: in `System/Commands` and `/Apps` for admins, in your
  `Home/Apps` for everyone. Each clash keeps the date it was found.
  GS Edit runs as `gsedit` too, Defrag as `defrag`, and System
  Settings as `settings`.
- **System Settings** (`/Main Drive/System/Utilities/System Settings`, or `settings`): your own
  settings, like macOS: panels down the left, the chosen one on the
  right. Appearance has your CLI colour and your picture for the login
  screen; Startup has CLI or GUI. Apps shows who
  may run each app, for everyone; an app's owner or an admin can change
  it there, picking people and groups from dropdowns (that changes the
  app's own `package.info`). Every other change is saved at once to your
  private `Home/Settings/System Settings.ini`, so every person has their
  own. The shell shows a new
  colour at its next prompt
- **Hidden files**: `gs_set_hidden(path, yes/no)` hides a file or folder
  (needs U). It's its own attribute, apart from the lock. `cat -h` shows
  hidden files.
- **Claims**: a program can claim a file, "I'm using this, wait your
  turn" (`gs_claim`, `gs_release`). Only one program at a time holds a
  claim; it needs U on the file, and it's freed when the program ends.
  Claims are binding: while one is held, no other program (admins
  included) may save over, rename, move, delete or retype the file
  ("In use by GS Edit", naming the program holding it); reading and
  copying still work. A claim
  is on the file itself (its id), whatever path names it. Up to 64 per
  program. `nameupdate` uses it so only one copy updates the list at a
  time.
- **File ids**: every file and folder has its own id, a UUID (version 7),
  kept when it's renamed, moved or saved; a copy gets a new one.
- **People and groups are ids too** (disk format 4): each person gets a
  UUID, and each disk makes its own for the system and the built-in
  groups. A new person who takes a removed person's name gets nothing of
  theirs. Older disks are refused: `make new-disk`.
- **Bells**: a program can sleep until any of several things happens,
  like the Amiga's signals. Each has 32 bells; it gives each thing it
  waits on a bell (a letterbox, the keyboard, the screen coming free),
  then `gs_bell_wait` sleeps until one rings. The window server uses
  them, so it only wakes when there's something to do.
- **Shares** (Phase 4 stage 6, 6 Dec 2026): memory two programs can
  both see. A program makes one (`gs_share_make`), gives it to another
  program (`gs_share_give`, read-only if it likes) and posts it the
  number; that program opens it (`gs_share_open`) and sees the same
  pages. It lasts until everyone has dropped it (`gs_share_drop`) or
  ended. The maker pays for it. A window's pictures will reach the
  window server this way. Code: `kernel/core/share.c`.
- **Windows** (Phase 4 stage 6, piece 2, 6 Dec 2026): Desktop mode shows
  the menu bar (Log Out, Restart and Shut Down in the badge menu) and starts
  Scout with Apps, Home, Common, personal desktop items and the startup drive.
  Programs open windows with
  `gs_window_new` (`windowserver.h`); the window server stacks them,
  draws their frames, and lets them be dragged, brought forward and
  closed. Try `windowtest` from the serial line (`/Apps/Window Test`,
  temporary). CLI mode is unchanged.
- **Music Shop, the sound server** (6 Dec 2026): `System/musicshop` plays every program's
  sound, mixed: each program's own Ensoniq chip, Apple II speaker clicks and WAV
  files, asked for with libgs calls (`musicshop.h`). init starts it first.
  GS/BASIC, the startup chime and Solitaire use it; GS/Term no longer makes sound.
- **Circuit Stack**: falling circuit boards in `/Apps/Games/Circuit Stack`.
  Complete rows to power their connections, blink their LEDs and clear them;
  little circuit creatures and a friendly computer visit as you play. Use the
  arrows to move and rotate, Space to drop, and P to pause.
- **Solitaire** (6 Dec 2026): Klondike on the desktop, in `/Apps/Games/Solitaire`
  (`userland/apps/solitaire.c`, drawn with Ink through the window server). The
  suits are four retro computers drawn as little machines: Apple ][ and ZX
  Spectrum in red, Commodore 64 and IBM PC in black; the backs carry the GS/OS
  64 badge. Drag cards, click the deck, double-click to send a card up,
  right-click to send everything up. Game menu: New Game, Undo, Draw One or
  Draw Three (kept in `Home/Settings/Solitaire.ini`). Moves and time in the
  info bar. Winning starts a feast: the deck spills across the table and the
  court cards' gorilla, wisp and alien jump out and eat it, to our own 8-bit
  tune.
- **Rex Rocket** (7 Dec 2026): a side-scrolling run-and-gun in `/Apps/Games/Rex Rocket`
  (`userland/apps/rexrocket.c`, spec in `docs/rexrocket-spec.md`), in the spirit of
  the early 90s shareware platformers, all our own. Four levels (text files in the
  package's `Levels` folder) and a boss, laid out at 320 by 200 and drawn smooth by Ink
  at any window size (SVG pictures in the package's `Pictures` folder, text in Ada.64). Run, jump, fire, duck, key cards, crates, cracked walls, conveyors, acid,
  one-liners. Sound through Music Shop. New for every game: held keys
  (`tb_key_held`, with the window server's new `WS_KEY_UP`). Shared game pieces in
  `userland/apps/common/`: `chiptune.h` (tunes and effects) and `letters.h` (5 by 7
  letters). Draft 2 (being built): pushable crates and steel boxes. Its test harness
  and level checker are in `tools/rexrocket/`: run `tools/rexrocket/run.sh` on Linux.
- **Little Foxcroft** (8 Dec 2026): "The Unmaking of Little Foxcroft", a Sierra-style
  graphical adventure in `/Apps/Games/Little Foxcroft` (`userland/apps/foxcroft.c`, spec in
  `docs/foxcroft-spec.md`), and the start of our own AGI-like engine. Walk Evelyn Highblossom
  round five rooms of an English village with the arrow keys or the mouse, and type what she
  should do. Rooms are text files (words, ground, exits, depth), pictures SVG, music MIDI and
  sounds WAV, all in the package. Art, music and sounds are made by `tools/foxcroft/` and
  `sounds/foxcroft/`.
- **Toolbox programs on the desktop** (Phase 4 stage 6, piece 3, 6 Dec 2026): in
  Desktop mode, `open PROGRAM` (for example `open gsedit notes.txt`) launches a
  Toolbox program in real windows, with dialogs and alerts centred over their
  window; typed without `open` it runs in text, as before. Its menus are in the
  desktop's bar (click a title, or the system key and Space; Left
  reaches the badge menu), greyed while a dialog is up. Windows resize live in whole steps with the grip,
  and tuck away into the switcher with the green tuck box or the Window menu's Tuck Away
  (the system key and M);
  each program's place and size are kept in `Home/Settings/Windows.ini`.
  Each person has one copy of each program on the desktop (7 Dec 2026): `open`
  again, or a drop on the app in Scout, hands the running copy the files (it
  opens each in a window) or, with no files, brings it forward.
  See `docs/desktop-spec.md`.
- **The Toolbox** (finished for text in 0.8): windows, menus, controls and dialogs
  for programs, written once to run in text now and on the desktop
  later. Quit is the same in every program: Ctrl-Q in text, the system
  key and Q on the desktop, at the bottom of the first menu. Done so far: the screen grid, which sends only what changed,
  the Event Manager, full-screen windows, menus, what the task menu
  needs (floating windows, tabs, lists, bars and alerts), and TextEdit,
  the editing area (typing, Shift-arrow selection, undo by word, find,
  replace, cut, copy and paste, word wrap, line numbers), and controls
  and dialogs (buttons, check boxes, radio buttons, text fields,
  `tb_new_dialog` and `tb_run_dialog`), and Standard File, the Open and
  Save dialogs (`tb_open_file`, `tb_save_file`), laid out like macOS with
  places down the left and the folder on the right. Try `tbdemo`:
  Ctrl-Space opens the menus (arrow keys, Return, Esc), shortcuts like
  ^B work without opening them, the Window menu switches between its
  three windows (the third, notes.txt, is a TextEdit area), and ^Q
  quits. Window 1 has a button, a check box and radio buttons (Tab
  moves between them, Space presses). ^F (Find…), ^G (Go to Line…) and
  View > Text Settings… open dialogs. File > Open… (^O), Save (^S) and
  Save As… use the Open and Save dialogs with the third window.
  `tbdemo FILE` opens a file in it. On the desktop a program can also
  place a window's controls in points (`tb_new_window_at` and an `_at`
  call for every control, 9 Dec 2026): such a window is desktop only.
  One text cursor for everything (11 Dec 2026): the Apple IIe's
  checkerboard, lit while typing, then blinking in step everywhere, as
  `cursor blink` in System Settings.ini says (250 ms; Appearance's
  Cursor drop-down). Text areas and fields have it; a program drawing
  its own text calls `tb_draw_cursor` (Tinker's `drawCursor`). GS/Term,
  the login window, the startup screen, Beagle and the games use it
  too. See `docs/toolbox-spec.md`.
- **init**: the first program, like launchd on macOS or systemd on Linux.
  Once the startup screen has finished, it starts everything in
  `System/Startup`, then **login** and the window server, and restarts
  anything that stops (giving up after 5 quick failures).
- **Safe mode**: hold Command-Esc (or Ctrl-Option-Esc) while the startup
  screen shows. GS/OS 64 then starts on the serial line, in text: no
  window server, no login screen, nothing from `System/Startup` or your
  own `Startup` folder. The startup screen says so and stays up. Log in
  in Terminal. Keys already held before QEMU starts don't count.
- **First-time setup**: on a new disk, the login screen runs the setup
  assistant: welcome, keyboard layout, user name, password, picture and
  colour, start mode, then the computer's name and drive 0's name. Login
  saves it all (the first admin, `System/Settings/System Settings.ini`,
  and renames drive 0 if asked). With no screen, or Return on serial, the
  same questions come as text. The person's colour and mode go into their
  own `Home/Settings/System Settings.ini` at their first login; change
  them later in System Settings.
- **Login**: type your user name and password (names are never listed).
  Passwords are stored salted and hashed with PBKDF2-SHA256, never as
  text, in `System/Accounts`, which only the system and admins can read.
- **After login**: your colour (from your own System Settings), your `Home` (`Users/<name>`, private to
  you), the task menu, and anything in your `Home/Startup` folder (like
  macOS LaunchAgents). `logout` stops everything you started. Toolbox
  programs are asked first, so they can save; Cancel calls the logout
  off. `shutdown` and `restart` ask the same way.
- **Several shells at once**: each shell has its own console, so a
  program keeps running in one shell while you use another. Up to 7.
  - `newshell` or **Ctrl-E** opens a new shell and switches to it
  - **Ctrl-N** goes to the next shell. (Ctrl-Tab is the plan, but over a
    terminal it arrives as a plain Tab. It comes with the Pi keyboard
    driver.)
  - Switching back puts the shell's recent output back on screen,
    including anything printed while you were away. Clearing the
    screen clears that record too, so after logout the login screen
    starts fresh
  - With more than one open, the prompt starts with the shell's number:
    `2 Home ]`
  - `exit` closes this shell; closing the last one logs you out.
    `logout` closes them all
- **Access**, enforced by the kernel: the owner, the group and everyone
  else each get five letters, C R U D X:
  - **C** create: add things inside a folder
  - **R** read: open a file; look inside or go through a folder
  - **U** update: change it, or rename it
  - **D** delete: delete it (or move it to another folder)
  - **X** run: run a program or an APP

  For example `-RUD- -R--- -R---` is a file its owner can change and
  everyone can read. Admins can do everything, except where an app's run
  list leaves them out (below). `System/Users` is a public
  list of names (no passwords) so any program can show "paul" rather
  than a number.
- **Run lists and rights**: who may run an app lives inside the app, in
  its hidden `package.info`, so deleting the app takes its rules with it:
  ```
  run groups = admin
  run people = paul, sam
  rights     = power
  ```
  The package's owner and owner group may always run it; anyone else must
  be listed, admins too. No run lines: open to everyone. `rights` are the
  powerful things its program may do (`power`: shut down and restart),
  and only a package the system owns can give them, so a copied program
  gets none. The kernel checks both. `shutdown` and `restart` are for
  admins; at the login prompt, at the computer itself, anyone can type
  `shutdown` as the user to turn off.

  To see or change a run list without a text editor:
  ```
  access "/Main Drive/Apps/GS Edit"                     show it
  access "/Main Drive/Apps/GS Edit" run people + sam    sam may run it too
  access "/Main Drive/Apps/GS Edit" run people - sam    not any more
  access "/Main Drive/Apps/GS Edit" run groups + admin  so may admins
  access "/Main Drive/Apps/GS Edit" run owner           owner and owner group only
  access "/Main Drive/Apps/GS Edit" run open            anyone with X
  ```
  Tab completes people and group names, and only real ones are taken.
  System Settings > Apps does the same with dropdowns. Changing a list
  needs U on the app's `package.info` (its owner and admins, by default).
  Rights can't be changed inside GS/OS: they're set when it's built.
  Someone given `power` who isn't an admin can ask everyone's programs to
  quit before turning off. `shutdown -f` and `restart -f` turn off at
  once, asking nothing (Y to confirm if other people's programs are
  running).
- **Homes**: each user has `Apps`, `Desktop`, `Documents`, `Settings` and
  `Startup` in their private home. Apps in `/Apps` are for everyone (admins
  install them); apps in `Home/Apps` are just for you.
- **The task menu**: press **Ctrl-T** anywhere. It's the first program
  built on the Toolbox: a centred box over whatever is on screen. Three tabs, Tasks,
  Shells and Activity: Tab (or Left/Right) moves between them, Esc
  closes.
  - Tasks: Up/Down to move, S to stop a task
  - Shells: every shell and what's running in it. Return switches to
    it, N opens a new one, S stops it and everything in it

  Over a terminal Ctrl+Alt+Esc can't be detected, so Ctrl-T is used,
  the same key macOS and BSD terminals use for task status.
- **The system log** (`docs/system-log-spec.md`): the kernel keeps its
  start-up lines, programs' lines (`gs_log`) and crashes in memory;
  `System/Startup/logkeeper` saves them in `System/Logs/System Log`
  (this start-up and the last 3). If the kernel stops, its report is saved
  to the disk and becomes a `Crash Log` at the next start-up;
  `make crash-log` prints it on the Mac. A program that crashes or gives up
  (`gs_give_up`) leaves a Crash Log too, and one opened on the desktop is
  named in a Stop alert (Show Report for admins). Read them with the **Log
  Viewer** (`System/Utilities/Log Viewer`, or `log`; admins, with
  `addo log`).
- **Tidy**: a start-up item that keeps the disk healthy when the computer
  is idle: it makes fragmented files whole and gives back space from
  emptied folders. An ordinary program, using only the public API.
- **The shell**: ProDOS style, with a coloured prompt, `Home`, quotes for
  names with spaces, up/down history, moving along the line with Left, Right, Home, End and Delete, short names (aliases, such as `cat`), and Tab
  to finish command and file names (Tab twice lists the choices; after
  `prefix` it offers only folders).
- **`cat -v`** shows each item's owner, group and access: three blocks
  of five letters (owner, group, everyone), always C R U D X. Green is
  allowed, a grey dash is not. `cat -i` shows each item's id; the
  letters go together, as in `cat -vi`.
- **Commands**, each a package in `System/Commands` (like an app), with
  its program locked inside:
  `catalog` (`cat`, `cat -v`), `type`, `create`, `delete`, `rename`,
  `copy`, `move`, `lock`, `unlock`, `online`, `tasks`, `user`,
  `password`, `access`, `owner`, `filetype`, `newshell`, `exec`, `names`, `help`, `restart`,
  `shutdown`, `scrap`, plus `prefix`, `home`, `exit` and `logout` (`bye`) built into the
  shell. Type `help` to see them all.
- **The Scrap** (copy and paste between programs): each person's, kept in
  memory by `System/Scrap`, which login starts; logging out empties it.
  `scrap` shows its text, `scrap notes.txt` puts a file's text in it,
  `scrap -v` lists what's in it and `scrap -e` empties it. Every Toolbox
  program's Cut, Copy and Paste use it (GS Edit, dialogs, fields), in a
  window or in text, and a right click on any text area or field on the
  desktop gives Cut, Copy, Paste and Select All. GS/Term pastes it into the
  shell: Edit > Paste in a window, or the system key and V (Ctrl-Option-V
  on a Mac) in either kind.
- **GS/Term runs as you**, not as the system: on the desktop each window
  is yours, and in CLI mode it draws into a picture the window server
  shows, so no program of yours ever touches the screen itself.
- **GS/Term on the desktop is a Toolbox program** (7 Dec 2026): one for
  each person, with a window for each shell. Ctrl keys are the shell's,
  exactly as on the serial line (Ctrl-N brings the next shell's window
  forward, Ctrl-E opens one, Ctrl-T is the task menu); the system key
  (Ctrl-Option on a Mac) works the menus. Its menus, resizing and tucking
  are the Toolbox's.
- **Full-screen windows** (7 Dec 2026): the blue box beside the tuck box
  (or the system key and Return, or Window > Full Screen) fills the whole
  screen with the window, no frame or bar. Rest the pointer at the top to
  bring its title bar down; its blue box takes it back.
- **`addo user remove bob`** removes a person and everything they own,
  anywhere on the drive, after showing what that is and asking for their
  name to be typed. It asks about anything locked or in use; anything
  kept becomes yours, and a kept home is renamed "bob (removed ...)".
- **File types**: every file has a type. About 100 are listed, with
  their extensions and MIME types, in `System/File Types`, which admins
  can add to:
  - **SYS** part of the system (kernel, init, login, shell, task menu,
    tidy); the system starts these, and the prompt won't run them by name
  - **BIN** a program you run; **APP** an app package
  - **EXEC** a script: type its name to run it
  - **TXT**, **MD**, **PNG**, **PDF** and so on; **DAT** for data the
    system couldn't identify
  - `filetype "Notes"` shows a file's type; `filetype "Notes" MD`
    changes it, after a warning. A file whose header says what it is (a
    PNG, a PDF, a program) can only have a type that matches it
- **Scripts**: `exec "Set Up"` runs a text file of commands, one per
  line, as if each were typed. Blank lines and lines starting with `#`
  are skipped, and each line is shown in grey as it runs. The script runs
  in a shell of its own, so a `prefix` inside it doesn't move you. If a
  command fails, the script stops and says which line it was.
- **Exact decimals**: libgs has `strtod` and printf's `%e`, `%f` and `%g`,
  exactly as C has them, from David Gay's `dtoa.c` (borrowed unchanged, in
  `userland/third_party/dtoa`, with its licence notice). A precision works
  too: `%.3f`, and `%.*s` for strings. Its maths functions (`sin`, `pow`,
  `log` and the rest) are musl's, borrowed unchanged in
  `userland/third_party/musl-math`, within a unit in the last place. The
  kernel still uses whole numbers only.
- **Where a program is**: `gs_my_package(path, size)` gives a program
  its own package's path, wherever it has been moved, so an app finds its
  own files without a hard-coded path.
- **Making packages**: `gs_make_package(path, program, len)` (`package.h`)
  makes an APP package inside GS/OS, or replaces the program in one,
  keeping its id and `package.info`. A folder's type is set when it's
  made: `gs_create_folder_type(path, "APP")` (`gs_create_folder` still
  makes a plain DIR folder).
- **Tinker**, GS/OS 64's own language (`docs/tinker-spec.md`), built a
  slice at a time: `tinker Counting` reads, checks and builds a Tinker
  program into `Home/Apps/Counting`, so typing `Counting` runs it. So far:
  whole numbers, decimals, bools, strings (joined with `+`, compared,
  counted so none is lost), templates (`` `Lives: ${lives}` ``),
  `.length` in characters, `s[i]` and `.bytes`,
  lists (`[...names, "Sam"]`, `names.with(1, "Jo")`, `names.toSpliced(2, 1)`,
  `for (const x of list)`),
  records (`{ ...p, lives: 2 }`, `p.lives += 1`), `if`, loops, `i++` and `i--`, `switch`, functions,
  functions as values and arrows (`(n: int) => { return n * n; }`) that see
  the variables around them live, `list.filter(...)` and `list.map(...)`
  (handed each item, its index and the list, as in JavaScript),
  the modern string and list functions (`s.split(",")`, `list.toSorted(...)`
  and more), `none` (`Player | none`, `int | none`), `a ? b : c`, `??`, `?.`,
  errors as values with `try`, `readFile`, `writeFile`, `input`, `args`,
  `int("42")`, and
  printing (`print` takes any string, number or bool), and `import { sqrt } from "Maths";` for maths (a Tinkle file
  in `/Libraries`). Windows too: `import { newWindow, newButton, onClick, run } from "Toolbox";`
  gives a window with every Toolbox control (buttons, labels, check boxes, radio sets,
  dropdowns, text fields, tabs, bars, lists and text areas, with word wrap, line
  numbers and the rest) and menus with shortcuts, the
  same program in text or on the desktop; their handlers are handed the new value
  (`onCheck`, `onChoose`, `onEdit`), and one that gives back an error shows it in an alert. On the desktop,
  `newWindowAt` and the other `...At` calls place things in points, and
  `onResize` moves them as the window is resized, and `onPaint` with
  `import { rect, circle, text } from "Ink";` draws a window's own picture
  (colours as `0xAARRGGBB`, so `0x80FF0000` is half see-through red;
  any outline with paths, lines with `stroke`, cut-outs, clips and
  gradients, blurs, words as shapes; `onGpuPaint` has the GPU draw it,
  and `import { newSprite, drawSprite } from "Foundry";` gives sprites, drawn
  once and then moved, stretched, turned and faded, by the GPU or Ink;
  `newLayer` and `drawLayer` give layers, kept and scrolling, drawn again
  only where they changed; `newMesh` and `draw3d` draw 3D on the GPU)
  (SVG files too, with `openPicture`, or an SVG's own text with `pictureOf`,
  freed by Tinker once nothing holds them),
  with the mouse (`onMouseDown` and the rest) to draw with; `onFrame` and
  `isKeyDown("ArrowLeft")` run a game, `onKeyDown` hands over each key pressed,
  and `drawCursor` draws GS/OS's text cursor after text a program draws;
  `import { random } from "Maths";` gives random numbers;
  `import { now, dateOf } from "Clock";` gives the time and date where the
  computer is (UK time, with summer time); and
  `import { playSong } from "MusicShop";` plays sound, with `playMusic` playing
  music written in Tinker itself (and `saveSong` saving it as a MIDI file),
  `songBeat()` says where the song is as it's heard, so pictures keep time, and
  `say("Hello", plainVoice())` speaks: VoxBox, a robot voice made by rules, with a
  British accent, that can sing a song's lines in time (`docs/voxbox-spec.md`). A program that goes wrong (overflow, dividing by zero,
  a decimal too big) stops with its file and line, in the system log too.
- **Apps** live in `Apps` as packages: a folder of type APP holding the
  program and a hidden `package.info` that names it, with `name = value`
  lines like other settings (`binary = defrag`). The first is
  **Defrag**: type `Defrag` to make every file whole and give back folder
  space straight away. Deleting the `Defrag` folder removes it completely.

**Networking** (8 Dec 2026, see [docs/network-spec.md](docs/network-spec.md))

- **TCP/IP, IPv4 and IPv6**: GS/OS gets its addresses by itself (DHCP,
  and IPv6's SLAAC) and can reach the Mac and the internet.
- **netserver** runs it, as a system program outside the kernel. If it
  goes wrong it is restarted, and the computer carries on. It uses lwIP,
  a proven TCP/IP we borrow rather than write.
- **Programs use the standard sockets calls** (`socket`, `connect`,
  `send`, `recv`, `getaddrinfo`...), the same as on a Mac, so other code
  can be brought over easily.
- **New commands**: `netinfo` (addresses and counts), `ping` and `fetch`
  (get a file from a web server).
- **Network shares (SMB)**: open Mac, Windows and NAS file sharing.
  The Network icon on the desktop finds servers by itself (Bonjour), so
  you don't type an address: double-click one, sign in, and browse its
  shares and copy files in and out. File > Connect to Server is for one
  that doesn't announce itself. The `smb` command does the same in
  the shell: `smb //alice@192.168.0.7/Media ls`. It uses libsmb2, also
  borrowed.

## Run it on your Mac

### Set up (once)

1. **Install Homebrew**, the Mac's tool installer: follow the steps at
   https://brew.sh
2. **Install the tools GS/OS 64 is built with.** In Terminal, type:
   ```
   brew install qemu llvm lld
   ```
3. **Check you have Python 3:**
   ```
   python3 --version
   ```
   If it isn't there, your Mac offers to install Apple's command line
   tools. Say yes, then try again.
4. **Go to the GS/OS 64 folder** (wherever you put it):
   ```
   cd ~/Documents/gs-os-64
   ```
5. **Build it:**
   ```
   make
   ```
   The first time takes a few minutes and needs the internet: it sets
   up the font tools, builds everything, and makes GS/OS 64's disk,
   `hard-disk.img`.

### Start it

Always from the GS/OS 64 folder in Terminal. `make run` builds anything
that has changed first, so after an update just run it again.

| To start GS/OS 64…                     | Type                          |
| -------------------------------------- | ----------------------------- |
| in a window (the usual way)            | `make run`                    |
| in a window of another size            | `make run SCREEN=3840x2160` (see Screen sizes below) |
| with no window, in Terminal only       | `make run-text`               |
| emulated, not on the M1 itself (on a Mac `make run` uses hvf, which is much faster) | `make run ACCEL=tcg` |
| on a fresh, empty disk                 | `make new-disk`, then `make run` |

`make new-disk` throws away everything on the old disk, people and
files included.

### Browse a Mac folder in Scout

On macOS, start GS/OS with the usual `make run`. In Scout, choose
**Jump → Host Computer** to browse the Mac home folder inside GS/OS.
Open folders in Scout and use **Jump → Up a Folder** to go back.
Choose **File → Copy to Home** to import a selected file, or
**File → Refresh Host Folder** to see changes.

Host browsing is available to GS/OS administrators. It begins in the
Mac account's home folder. Set `GS_HOST_ROOT` when starting QEMU to use
a different starting folder. `exchange put <GS/OS path> <Mac name>`
sends a file to the last Mac folder opened in Scout.

### The first time: make your account

A new disk has nobody on it yet. The window says "Welcome to GS/OS 64.
Finish setting up in the terminal." In Terminal, answer the questions:

1. your user name
2. a password, typed twice
3. a colour (1 to 6)
4. 1 for the command line (CLI), or 2 for the desktop (not built yet,
   so you get the command line for now)

Then log in in the window.

### What you'll see

- The startup screen and the chime, then the login screen.
- **To log in:** click your picture (or use the arrow keys and press
  Return), type your password, and press Return.
- The command line appears in the window. Type `help` to see the
  commands.
- **Terminal** shows the start-up messages, then "GS/OS 64 is on the
  screen. Press Return here to use this terminal." Press Return there
  if you'd like the command line in Terminal too; you can then type in
  either. Terminal also comes back by itself if the window stops
  working, and always shows messages about programs that were stopped.
  In safe mode (above) Terminal is the only way in.

### Stop it

- Type `logout`, then choose **Shut Down** from the disk badge at the
  top left of the login screen.
- Or, in Terminal: press `Ctrl-]`, let go, then press `X`. Closing the
  window does the same. (QEMU normally uses Ctrl-A for this; GS/OS 64
  changes it so Ctrl-A can reach programs, for Select All.)

### Screen sizes

GS/OS uses whatever size the window asks for. From 2560 by 1440 up, it
draws 2 dots for every point, so things stay their usual size and look
sharper (like a Mac's Retina screen). On a Mac, `make run` uses 2560 by
1440, which gives a window about 1280 by 720 on a Retina screen.
Elsewhere it uses 1920 by 1080. To pick another size, add `SCREEN=`
with the width and height:

| Command                        | Size        | Dots a point | On a Retina Mac          |
| ------------------------------ | ----------- | ------------ | ------------------------ |
| `make run SCREEN=1280x720`     | 720p        | 1            | small (640 by 360)       |
| `make run SCREEN=1920x1080`    | 1080p       | 1            | half size (960 by 540)   |
| `make run SCREEN=2560x1440`    | 2K          | 2            | the Mac's default (1280 by 720) |
| `make run SCREEN=3840x2160`    | 4K          | 2            | big (1920 by 1080)       |

Any size from 640 by 480 to 3840 by 2160 works; anything else falls
back to 1920 by 1080. Terminal's start-up list shows what it chose, e.g.
`Screen: 2560 by 1440, 32-bit colour (14 MB), 2 dots a point`.
Resizing the window afterwards stretches the picture (and distorts the
pointer); choose the size you want with `SCREEN=` instead.

## Commands

| Command           | What it does                                  |
| ----------------- | --------------------------------------------- |
| `make`            | Build everything                              |
| `make run`        | Boot GS/OS 64 through our own boot loader, with a window for the screen |
| `make run SCREEN=3840x2160` | The same at another screen size (see Screen sizes above) |
| `make run-text`   | The same with no screen: text only, for a quick CLI or test scripts |
| `make run-kernel` | Boot the kernel directly, skipping the loader |
| `make run NET=bridged` | Put GS/OS on your home network like any other computer (needs `sudo`; `NET=shared`, `NET=none` too: see docs/network-spec.md) |
| `make new-disk`   | Throw away the disk image and start fresh     |
| `make clean`      | Delete build files (keeps the disk image)     |
| `make sounds`     | Build our sounds (the startup chime) into `build/sounds` (needs Python 3, nothing else) |
| `make fonts`      | Build our fonts, Ada.64, Ada.64 Mono, Estridge.64, Woz.40, Woz.40 Inverse and Estridge.86, into `build/fonts` (needs Python 3; sets up fontTools the first time) |
| `make test-decimals` | Check libgs's decimals (exact `strtod`, and printf's `%e` `%f` `%g`, from David Gay's `dtoa.c`) against the Mac's own C library, then build `build/decimals.elf` to try in GS/OS |
| `make test-tinker` | Check Tinker (needs Python 3): every instruction it writes against clang's assembler, every kind of fix-up its linker fills in against ld.lld, mistakes and damaged files, then two programs built by hand into `build/tinker-test` (`hello.elf`, `mixed.elf`); then the parser, against the trees and messages its test files should give, and 20,000 damaged files (`TINKER_PARSE_ROUNDS`); then the type checker, against the types and messages its test programs should give, and as many damaged programs, with their code made; then `tinker/tests/run/*.tnkr` built into GS/OS programs in `build/tinker-test` |

## The disk image

GS/OS 64's main drive is the file `hard-disk.img`. It's made the first
time you build. After that, only the system files on it are
updated, so anything GS/OS 64 saves is kept. Disks made by older
versions aren't upgraded: GS/OS 64, the boot loader and `mkvol` refuse
them, and `make` stops with "Made by an older GS/OS 64: make a new
disk". Run `make new-disk` (this throws away what's on the disk).

You can look inside it or add files from your Mac with `mkvol`:

```
build/tools/mkvol list   hard-disk.img
build/tools/mkvol list   hard-disk.img System
build/tools/mkvol add    hard-disk.img "my notes.txt" "Documents/My Notes" TXT
build/tools/mkvol add    hard-disk.img "photo.png" "Documents/Photo"     (type worked out)
build/tools/mkvol get    hard-disk.img "Read Me" readme-copy.txt
build/tools/mkvol folder hard-disk.img "Documents/Old Ideas"
build/tools/mkvol delete hard-disk.img "Documents/My Notes"
build/tools/mkvol defrag hard-disk.img
build/tools/mkvol app    hard-disk.img "Apps/My App" my-binary "my app" myapp "What it does"
build/tools/mkvol names  hard-disk.img
build/tools/mkvol volume hard-disk.img "Main Drive"   rename the drive, then run names
build/tools/mkvol move   hard-disk.img "Apps/My App" System/Utilities
build/tools/mkvol icon   hard-disk.img "Apps/My App" icon.svg
build/tools/mkvol access hard-disk.img "Read Me" "-RUD- -R--- -R---"
build/tools/mkvol lock   hard-disk.img "Read Me"
```

`list` also shows how many pieces each file is in. Leave the type off
`add` and it's worked out from the file, using the disk's own
`System/File Types` list (see File types below).

`app` makes or updates a package. The last two are optional: short names
(aliases) for the app, such as `myapp`, separated by spaces or commas,
and a one-line description for `help`. Its hidden `package.info` gets
`binary`, `name`, `aliases`, `description` and a random `id`. Updating
keeps the id, the name and any other lines; leave a word off to keep the
old value, or give `""` to remove it. A plain program already where the
package goes (each command on older disks) is replaced by the package.

`setting` sets one line of a package's `package.info`, keeping the rest;
with no value it takes the line out:

```
build/tools/mkvol setting hard-disk.img System/Commands/restart "run people" "paul, sam"
```

`runlist` does the same for `run groups` or `run people`, but leaves a
line alone if it was changed inside GS/OS since `mkvol` last set it (the
Makefile uses this for each command's run list):

```
build/tools/mkvol runlist hard-disk.img System/Commands/restart "run groups" admin
```

`names` brings the hidden `System/Names` list up to date from the
packages in `System/Commands` and `Apps`, and reports any clashes. `make`
runs it after updating the disk.

## If something goes wrong

- **"clang: No such file"**: run `brew install llvm` again.
- **"ld.lld: not found"**: run `brew install lld`.
- **"No available formula with the name lld"**: your Homebrew bundles
  lld inside llvm. Just run `brew install qemu llvm`.
- **"Can't start GS/OS 64"** from the boot loader: run `make new-disk`.
- **"hard-disk.img is in use"** from `make`: GS/OS is still running in
  QEMU. Quit it (Ctrl-], then X), then run `make` again. (QEMU locks the
  disk while it runs, so `make` can't change it underneath GS/OS, which
  would damage files.)

## How the code is laid out

```
kernel/
  arch/aarch64/    ARM-specific: boot, interrupts, memory maps, power
  hal/qemu-virt/   Hardware layer for QEMU: serial, interrupts, the
                   screen and pointer (virtio-gpu), sound
                   (virtio-sound), keyboard and mouse (virtio-input);
                   the Pi 400 gets its own
  core/            The kernel: start-up, timer, memory, scheduler,
                   files, programs and the system calls
  lib/             Kernel helpers
  include/         Kernel headers
common/            Shared by kernel, boot loader, programs and mkvol:
                   filesystem, disk driver, the API, formatting, dates,
                   databases and name rules (gsdb.c, gsnames.c:
                   libgs and mkvol only)
loader/            The boot loader
userland/
  include/gs.h     libgs: the library programs use
  include/toolbox.h  the Toolbox: windows, menus, controls, dialogs
  toolbox/         the Toolbox itself (built into libtb, linked only
                   into programs that use it); the managers say what to
                   draw through drawing calls; text_draw.c draws them in
                   text, graphics.c and graphics_draw.c on the desktop
  include/settings.h  app settings files (Home/Settings)
  include/db.h     databases: records found by a key
  include/names.h  the name lists (names and aliases)
  include/ink.h    Ink: smooth shapes, drawn in points
  include/math.h   decimal maths (sqrtf, sinf and so on)
  ink/             Ink itself (built into libink, linked only where used),
                   with its font code (our font checker and stb_truetype)
                   and its SVG reader (svg.c)
  include/bootscreen.h  what init tells the startup screen
  include/json.h   reading JSON (our own reader)
  include/keyboard.h  keyboard layouts: key numbers into letters
  include/windowserver.h  what's sent to the window server
  lib/             libgs itself (gs.c calls, memory.c malloc,
                   screen.c full-screen helpers and keys,
                   settings.c app settings, db.c databases,
                   names.c name lists, json.c JSON,
                   keyboard.c keyboard layouts)
  system/          init, bootscreen, windowserver, login, loginwindow, shell,
                   taskmenu, gsterm, tidy, nameupdate and scrapserver
                   (System/Scrap)
  commands/        one file per command
  apps/            one file per app (built into an APP package)
tinker/            Tinker, GS/OS 64's own language (docs/tinker-spec.md):
                   lex.c and parse.c read Tinker text into a tree
                   (tree.c), check.c checks its types, gen.c makes the
                   code, runtime/ is what programs are linked with
                   (libtinker), lib/Tinker.tnkl declares the built-in
                   functions, a64.c writes ARM64 instructions, link.c
                   joins them with libgs and other libraries, elf.c
                   writes program files; tests/ checks them (make
                   test-tinker). Built into the tinker command
                   (userland/commands/tinker.c), which runs inside GS/OS
                   games/ holds games written in Tinker
                   (code-person: Little Code Person, a Tinker project:
                   the short intro, the title and the game, and the
                   promo film; source/him draws him, room his room,
                   cast the cast and Scout, music/theme the song;
                   jetmobile: Jetmobile, the milk round, a folder a job:
                   dairy, road, doorstep, round, hud, title, music;
                   art/cast is made by tools/jetmobile/tinkerart.py)
sounds/            Our sounds as recipes (startup.py: the chime)
tools/             mkvol, the Mac disk tool; build-sounds.py for our
                   sounds; build-fonts.py and
                   font-preview.py for our font; user-pictures.py for
                   the people's pictures; rexrocket/, Rex Rocket's
                   test harness, level checker and picture makers
fonts/ada64/       Our font Ada.64 (both faces), as source
fonts/woz40/       Woz.40, in the style of the Apple II text screen (normal and inverse)
fonts/estridge86/  Estridge.86, in the style of the IBM PC's VGA text (code page 437)
fonts/estridge64/  Estridge.64, a modern take on the IBM PC's VGA text (code page 437)
disk/              Files copied onto a new disk image (keyboards/: the
                   keyboard layouts, JSON)
```

On the disk:

```
/Main Drive/System/kernel          the kernel (SYS)
/Main Drive/System/init            the first program
/Main Drive/System/bootscreen      the startup screen
/Main Drive/System/windowserver    owns the screen, keyboard and pointer
/Main Drive/System/Keyboards/      keyboard layouts (JSON): British (Mac), British, US
/Main Drive/System/Time Zones/     time zones (JSON): London (GMT and BST); the computer's
                                  "time zone" setting names one, London if none
/Main Drive/System/login           login and first-time setup
/Main Drive/System/loginwindow     the login screen and the setup assistant
/Main Drive/System/Settings/       the computer's own settings: computer name, keyboard
/Main Drive/System/shell           the shell
/Main Drive/System/taskmenu        the task menu (Ctrl-T)
/Main Drive/System/Scrap           the person's Scrap, for copy and paste
/Main Drive/System/nameupdate      keeps System/Names up to date (runs as owner)
/Main Drive/System/Names           the list of command and app names (hidden)
/Main Drive/System/Accounts        user accounts (system and admins only)
/Main Drive/System/File Types      the known file types (admins can add)
/Main Drive/Users/<name>           each user's private home
/Main Drive/System/Startup/        start-up items (tidy)
/Main Drive/System/Fonts/          Ada.64 and Ada.64 Mono (TrueType)
/Main Drive/System/Sounds/Startup  the startup chime (WAV)
/Main Drive/System/Pictures/People/ the people's pictures (SVG), one each on the login screen
/Main Drive/System/Commands/       one package per command (program locked)
/Main Drive/System/Utilities/     the system's apps: Scout, GS Term, Log Viewer, and Control Panel
                                  (System Settings, Defrag)
/Main Drive/System/Icons/         the standard icons (SVG): folders, drives, Bin, documents
/Main Drive/Apps/                 apps for everyone: GS Edit, GS BASIC; games in Apps/Games (Solitaire)
/Main Drive/Libraries/            Tinkle files for every Tinker program: Maths, Toolbox, Ink, MusicShop,
                                  Foundry, Programs, Clock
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
packaged in `System/Commands` automatically, so typing `hello` in the
shell runs it straight away. Give it a short name and a description at
the end of the comment at the top of the file; the Makefile reads them
into its `package.info` (it warns if the description is missing):

```c
/* hello: say hello.
 *
 * Its package.info (read by the Makefile):
 *   aliases = hi
 *   description = Say hello
 */
```

A command can also say who may run it and what rights it needs, with
`run groups`, `run people` and `rights` lines there (see `shutdown.c`).
The Makefile writes them into its `package.info`, and takes them out
again if they're removed from the source. Rights always follow the
source. A run list changed inside GS/OS (with `access` or System
Settings) is kept: `mkvol runlist` remembers what it last wrote, in a
`built run groups =` line, and only updates a line nobody has changed.
For one that was changed it prints a note, e.g.
`mkvol: restart: run people changed in GS/OS (sam), kept`.

Every file has two forks: the data, and the resources (icons, menus and
so on). Add `GS_OPEN_RESOURCE` to the open mode to use the resource fork;
reading and writing then work just the same:

```c
int fd = gs_open("Notes", GS_OPEN_READ | GS_OPEN_RESOURCE, NULL);
```

Every file and folder also has an id (`gs_file_info.id`) that never
changes. `gs_open_id` opens a file by its id wherever it has moved to,
with the same access checks as its path, and `gs_info_open` says where
an open file is now. A save always goes to the file itself: moved while
open, it's saved in its new place; deleted, the save is refused.

```c
int fd = gs_open_id(info.id, GS_OPEN_READ);
char where[GS_PATH_MAX];
gs_info_open(fd, &info, where);
```

## Next steps

Phase 4: the desktop. Planning has started in `docs/desktop-spec.md`.
Stage 1, piece 1 is built: GS/OS 64 has a screen (virtio-gpu, 1080p,
32-bit colour), and `System/bootscreen` fills it with our dark grey.
Piece 2 is built too: Ink, our drawing library, draws the badge and the
empty bar on the startup screen. Programs can use decimal numbers now.
Pieces 3 and 4 finish stage 1: the bar fills with real progress as init
starts things (through letterboxes, a new way for programs to send each
other messages), the screen fades to black, and "GS/OS 64" is written
under the badge in Ada.64.
Stage 2 is built: the boot chime. GS/OS 64 has a sound card (virtio-sound),
and the startup screen fades in, glides its bar along and plays "Swell",
our own chime, before fading out.
GS/Term is built too: with Start in set to CLI, the shell appears on the
GS/OS screen in Ada.64 Mono. Keys come over the serial line, and (since
stage 3) from the keyboard in QEMU's window. (Since 7 Dec 2026 CLI mode is
the desktop without Scout: each shell is a full-screen GS/Term window,
looking as before, and `open`, Task Manager and alerts open as windows
over it.)
Stage 3 is built: the keyboard and the pointer. In `make run`, QEMU's window
has a keyboard and a tablet. The window server shows the pointer (black, with
a white edge) on a dark grey screen and follows it, and turns keys into
letters with your keyboard layout (`System/Keyboards`, British (Mac) for
now). When you log in to the CLI, it lends the screen to GS/Term and types
what you type in the window into the shell. (Since 7 Dec 2026 GS/Term runs
as you and draws into a picture the window server shows for it.) Before anyone logs in, keys and
clicks are shown in grey in Terminal.
Stage 4 is built: the login screen. After the startup screen, each person
shows as their own picture in a ring of their colour (20 pictures in
`System/Pictures/People`; a new account gets one at random, and you can
change yours in System Settings), with the time and date and the
badge in a menu bar at the top. Click one (or use the arrow keys), type
the password and press Return. The badge's menu has Restart and Shut
Down. Serial still works: Terminal keeps quiet while GS/OS is on the
screen, and Return there brings the serial login back.
Phase 4 continues with [Scout](docs/scout-spec.md), the desktop file manager. Scout browses in a sortable detail list or a resizable icon grid. Double-click a folder or app in either view or on the desktop to open it. The Apps view combines shared apps, personal apps and system utilities.

## Licence

GS/OS 64 is free to use, study, change and share for **non-commercial** purposes,
under the [PolyForm Noncommercial License 1.0.0](LICENSE.md). Anything you
share must include the licence and this notice:

    Required Notice: Copyright (c) 2026 Nibble (https://github.com/paulatwilson/gs-os-64)

For commercial use, please get in touch.

GS/OS 64 includes code from other projects (lwIP, Mbed TLS, libsmb2,
libhubbub, libparserutils, dtoa.c, musl's maths and jsbasic) under their own licences:
see [NOTICES.md](NOTICES.md). On the disk they're in `System/Licences.txt`,
shown by About GS/OS 64's Licences button.
