# GS/OS 64 Design Notes

4 Dec 2026 · Paul Wilson

Exported from the live design doc: https://claude.ai/artifact/Bnp7wNc7ekD8s5BBywc2kL

## Vision

GS/OS 64 imagines what Apple's ProDOS and GS/OS might have become if they had carried on into the modern era. It is a fun hobby project, not a production system.

- Small and lean
- Parts built to be reused wherever possible
- Multitasking from the ground up
- Most tools are separate programs, not commands built into the shell
- Retro GS/OS feel, modernised, but its own thing: not macOS, Windows or Linux

## Technical foundations

GS/OS 64 is written in C, with a little assembly where the hardware needs it, and runs on 64-bit ARM.

- Own boot loader, own kernel, own filesystem
- Development target: QEMU on an M1 Mac
- Real hardware target: Raspberry Pi 400 (same chip as a Pi 4)
- All hardware code lives in one small layer, so a new machine means swapping that layer only
- On the Pi, its firmware starts first and our boot loader runs straight after
- Early Pi work uses a serial cable on the GPIO pins; the Pi 400's built-in USB keyboard needs a USB driver, which comes later

## Modes, startup and login

GS/OS 64 has two modes, and supports several users with their own logins.

- **CLI mode:** text only, for people who just want a command line
- **Desktop mode:** the graphical desktop with Scout, the file manager
- **Switching:** the default mode comes from settings; you can swap between CLI and Desktop at any time while running
- **Startup screen:** dark screen, the disk badge in the centre, "GS/OS 64" beneath with a cursor (the Apple IIe's checkerboard) flashing twice a second after the 4, and a slim progress bar that fills in the rainbow colours
- **Boot chime:** original, plays at startup: "Swell", E-flat major seventh with a ninth, a mellow organ-like swell (Paul's choice, 5 Dec 2026). A standard WAV, `System/Sounds/Startup`, built on the Mac from `sounds/startup.py`
- **Login** (built 5 Dec 2026, `System/loginwindow`): a slim menu bar with the badge on the left and the time and date on the right; each person as their round picture with a ring in their colour (or their first letter until they have one: see "People's pictures"); pick one (click, or Left/Right and Return) and the others fade as it glides to the middle, with the password field under it and a ← back button. A wrong password shakes the field. Shut Down and Restart are in the badge's menu (Paul's change from buttons at the bottom) and act at once. Nobody is picked unless there's only one person. Only `System/login` checks passwords; serial and the screen are both open, and the first one used wins. Desktop mode goes to GS/Term until the desktop exists
- **CLI login:** banner with a rainbow strip and version, then type a user name and password; no user list is shown, so a future SSH server never gives user names away. At the computer itself (console 0) a grey line says to type `shutdown` as the user to turn off, with no login needed; anywhere else (SSH) it's just a name that doesn't match. `shutdown` can't be a user name
- **After CLI login:** the disk badge in text (half-block dots, drawn in `login.c`): the startup screen's dark grey disk, the rainbow, and a white label under it with GS/OS 64 written on it (Paul's choice, 5 Dec 2026), then a welcome line with the last login time, then the prompt in the user's home folder

**Access groups** (starting set, to expand later)

- **admin:** everything, including settings and all tasks
- **users:** their own files and tasks
- **guest:** their own tasks only; nothing is kept after logout

**Accounts and access** (accounts built in 0.6; C R U D X access in 0.7)

- Accounts live in `System/Accounts`, readable only by the system and admins; `System/Users` is a public list of names, ids and groups, with no passwords
- **People and groups are ids** (format version 4, 6 Dec 2026, questions 64 to 66): every person, group, owner and group on disk, and every running program's identity, is a 16-byte UUID (`common/include/gs_id.h`). Only all zeros is fixed, meaning "not set". Each disk makes its own ids for the system and the built-in groups (system, admin, users, guest) when `mkvol` builds it, kept in the volume header; `gs_volume` gives them (`struct gs_volume_info.builtin`). A new person gets a new id from `user add` or setup. The account files write ids in full, lowercase with hyphens (Paul's choice): `name:id:group id:colour:mode:salt:hash:last login`, and `System/Users` is `name:id:group id`
- Programs never compare against the built-in ids: the kernel works out "the system" and "an admin" and says so with `GS_WHO_SYSTEM` and `GS_WHO_ADMIN`, in `gs_user_info.who`, `gs_task_info.who` and each letter's `from_who` (Paul's choice). Letters also carry the sender's id, `from_user`
- Someone with no account on this disk (a file from another disk, or a removed person) shows as "unknown" and gets everyone's access only, until an admin uses `owner`. A new person who takes a removed person's name gets nothing of theirs: run lists and owners hold the old id
- Passwords are never stored: only a random salt and a PBKDF2-SHA256 hash
- Every program runs as a user and group. Each item has an owner and a group, and five letters each for the owner, the group and everyone else:

| Letter | Means | On a folder | On a file |
| --- | --- | --- | --- |
| C | Create | add things inside | (not used) |
| R | Read | look inside, go through | open it |
| U | Update | rename it | change it, rename it |
| D | Delete | delete it | delete it |
| X | Run | (APP packages only) | run a program |

- Deleting needs D on the item itself; renaming needs U on the item; moving it to another folder needs D on the item and C on the new folder
- New items start as: folders `CRUD- -R--- -R---`, files `-RUD- -R--- -R---`, programs `-RUDX -R--X -R--X`, APP packages `CRUDX -R--X -R--X`
- A program needs X to run; with no X for anyone, not even an admin can run it
- Homes (`Users/<name>`) are `CRUD- ----- -----`, private all the way down. Each has `Apps`, `Desktop`, `Documents`, `Settings` and `Startup`, added at login if missing (`Settings` is private: `CRUD- ----- -----`)
- Apps: `/Apps` is for everyone and only admins install there; `Home/Apps` is just for you. The system's own apps (Scout, System Settings, Defrag) are in `System/Utilities` (Paul's choice, 6 Dec 2026); since 7 Dec 2026 its tools (System Settings, Defrag, and later Task Manager and Log View) are in `System/Utilities/Control Panel`, which Scout's Apps view shows as a folder. Whoever installs an app owns it, so they can always delete it
- Admins can do everything, except run a package whose run list leaves them out (below), but only with admin on: login never turns it on, and `addo` ("admin do") turns it on for one command after asking for their password (built 7 Dec 2026). Full design in `docs/addo-spec.md`
- A "run as owner" flag (like Unix setuid) lets `password` update the accounts file for ordinary users; only admins may set it
- Login runs as the system; it starts the user's task menu, their `Home/Startup` items and their first shell, then any more shells they ask for. `logout` stops everything they started
- Older disks are not upgraded: since format version 3 (6 Dec 2026, Paul's choice) the kernel, the boot loader and `mkvol` refuse them with "Made by an older GS/OS 64: make a new disk (make new-disk)". There is no upgrade code anywhere while the format is still settling

**Run lists and rights** (Paul's design, 5 Dec 2026: the security lives in each APP package)

- Who may run an app is kept inside the app, in its hidden `package.info`, so deleting the app takes its security with it: nothing is left hanging around
- `run groups = admin` and `run people = paul, sam` list who may run it. The package's owner, and anyone in its owner group, always may. Anyone else must be listed, admins included (an admin can still change the list)
- A package with no run lines is open to everyone with X, as before
- `rights = power` lists the powerful things the app's program may do (like macOS entitlements). Only `power` exists so far: shut down and restart
- The kernel checks the run list when the app is started, and checks rights when the program asks to do the powerful thing, so no program can get round either
- Rights are only given by a package the system owns (the package, its `package.info` and its program). A copy of the program elsewhere, or someone's own package claiming `rights = power`, gets none: it runs, but can't shut down
- A program inside a package only runs through its package: running it by its own path is refused, so the run list can't be stepped round
- The system itself (init, login) needs no rights: that's how `shutdown` at the login prompt works, at the computer itself only
- Starting set: `shutdown` and `restart` are `run groups = admin`, `rights = power`. Everything else is open
- People are matched by user name (capitals count), groups by name (capitals don't)
- **Editing run lists (built 5 Dec 2026).** Paul's decisions: both a command and a panel, sharing one piece of libgs (`runlist.h` / `runlist.c`), so the two can't disagree; the command is part of `access`, so "who may do what" is in one place; anyone with U on `package.info` may change a list (the same rule as any file, so a text editor and the tools agree; by default the owner and admins); rights are shown but only set at build time; a run list changed in GS/OS survives `make`; only real people and groups can be added, picked from drop-downs in the panel (so names can't be wrong) and refused if unknown in the command, with Tab completing them
- `access <app>` shows the run list and rights under the letters. `access <app> run people + sam` (or `- sam`), `run groups + admin`, `run owner` (owner and owner group only: both lines, empty), `run open` (both lines taken out: anyone with X). `access <app> rights ...` says rights are set when GS/OS is built
- System Settings > Apps: every app in `/Apps`, `Home/Apps` and `System/Commands`; who may run the chosen one; Person and Group drop-downs (only those not already listed) with Add; Remove; "Anyone Can Run It" and "Owner Only", each after a Caution alert with Cancel the default. Everyone may look; without U on the app's `package.info` the controls are greyed out with a note
- `make` and GS/OS changes: `mkvol runlist` keeps a note of what it last wrote (`built run groups = admin`, or `(none)` for no line). At `make`, a line that still matches it gets the source's value; one that doesn't was changed in GS/OS and is kept, with a note. Rights always come from the source
- Someone given `power` who isn't an admin may ask anyone's programs to quit, and stop them, during a shutdown or restart (Paul's decision), since turning off ends them anyway. The kernel's rule (`may_quit` in `process.c`): an admin, the person who started it, or a program with `RIGHT_POWER`. The right is never passed on, so the task menu's Stop still needs admin
- `shutdown -f` and `restart -f` (Paul's call) turn off at once without asking programs; if other people's programs are running, a yellow warning says how many and needs Y
- Next: rights for other powerful things (stopping other people's tasks, changing settings), and people in more than one group, as in Linux

**First-time setup**

The first boot with no user accounts runs a setup assistant, which creates the first admin. Built 7 Dec 2026 (Paul's choices): it's part of the login screen (`System/loginwindow`, `userland/system/loginwindow/setup.c`), not its own program or a Toolbox window.

1. Welcome: the six rainbow stripes sweep across and the badge lands on them
2. Keyboard: the layouts in `System/Keyboards`; the choice works at once, with a field to try it
3. Name: the user name, with their round icon as it'll look
4. Password: typed twice
5. You: their picture (from `System/Pictures/People`) and colour
6. Start in: Command line or Desktop, shown as two little pictures
7. Computer: the computer's name, and drive 0's name
8. Finish: login saves it; confetti and "Welcome, Paul!"; Start shows the login screen with them picked

- A rainbow ribbon along the bottom fills as you go. Return continues, Esc goes back, Tab moves between things; everything can be clicked
- The assistant saves nothing itself: it sends the answers to login in two letters (`LOGIN_SETUP_COMPUTER`, `LOGIN_SETUP_PERSON`, `loginwindow.h`), and login, the only program that writes accounts, checks and saves them (`apply_setup` in `login.c`), then answers `LOGIN_SETUP_DONE` or `LOGIN_SETUP_FAILED` with the reason
- Text setup on serial asks the same questions except the keyboard (a terminal sends letters, not keys). It runs when there's no screen, or when Return is pressed on serial while the assistant is up (the login screen then goes)
The colour and mode are stored with the account at first, then copied into the person's own `Home/Settings/System Settings.ini` at their first login (5 Dec 2026). From then on that file is what counts, and System Settings changes it.

- Runs on the login screen, or as text questions on serial
- Guest is off by default; an admin can turn it on in the Users panel
- Setup never runs again once an admin exists
- Setup runs only when `System/Accounts` is missing (Paul's choice, 6 Dec 2026). If the file is there but damaged, empty or unreadable, login stops and names the bad line, and both account files are left alone. `user add` refuses too, rather than treating the file as empty
- **Removing a person** (7 Dec 2026, Paul's rules; desktop-spec, "Bit 5, removing a person"): `addo user remove bob` shows what bob owns and asks for his name to be typed. Then anything running as bob is stopped, he comes off every run list, and everything he owns is deleted, anywhere on the drive (found through the index's owner records, `gs_open_owned`). A locked item is deleted only if the admin says so; one in use by a program is never forced (try again, or keep). Anything kept becomes the admin's, including a folder of his that still holds someone else's things, and a kept home is renamed "bob (removed 7 Dec 2026)". The account goes last. `user add` won't take over a folder already where the new home would go. The work is in libgs (`removal.h`), so a System Settings page can share it

**The computer's own settings** (7 Dec 2026, Paul's choice)

- `System/Settings/System Settings.ini`, the same name and layout as each person's `Home/Settings/System Settings.ini`, read with the same libgs code (`gs_settings_open_system`)
- `computer name = Paul's Pi`, `keyboard = British (Mac)` so far. Setup writes them
- Access: the folder `CRUD- -RU-- -R---`, the file `-RUD- -RU-- -R---`: everyone reads, admins and the system change it
- The window server uses the `keyboard` line at start (`gs_keyboard_chosen`), and a system program can switch layouts at once with `WINDOWSERVER_KEYBOARD` (`struct ws_keyboard`; an empty name means "read the setting again")

**Drive 0 can be renamed** (7 Dec 2026, Paul's choice)

- Drive 0 is always the one GS/OS starts from, whatever it's called: the loader reads block 1, never a path. It's called Main Drive on a new disk
- `gs_rename_in_folder("/Main Drive", "Paul's Drive")` renames it: admins and the system only. The kernel (`sys_rename`, `process_drive_renamed`) moves every program's current folder, home and open files' paths to the new name
- init now starts its services by paths from its own current folder (`./System/login`), so they're still found after a rename
- After a rename, setup runs `nameupdate -full`, since `System/Names` holds full paths
- Renaming after setup isn't offered yet: a full path a program kept itself (Windows.ini, reopen lists, a shell's own copy) would still have the old name


## Command line

The command line is based on ProDOS, with modern long file names.

- Commands work like ProDOS for now
- Each command is its own program, not built into the shell
- Full long file names, spaces allowed
- Prompt: the current path in colour, then a white `]`
- A pop-up text menu lets you switch between tasks or stop a background task; it opens with Ctrl-T in the CLI, the key macOS and BSD terminals use for task status. A terminal can't detect Ctrl+Alt+Esc, so the true three-key combo, a nod to the IIgs Ctrl + Apple + Esc, comes with the Pi keyboard driver and the desktop
- Commands are case sensitive, like file names; lower case is the default for commands (`catalog`, `prefix`), and ProDOS-style all-capital names are not used
- A possible future 8-bit compatibility mode may revisit capitals
- `Home` stands for the user's own folder: the prompt shows `Home ]`, and inside it `Home/Projects ]`
- The `home` command always takes you back to your home folder
- Each user has a colour, used for their welcome line and prompt path. It's their own setting (System Settings > Appearance), private to them; the shell rereads it at each prompt, so a change shows at once
- Built into the shell, because only the shell can change its own current folder: `home` and changing folder (`prefix`). Everything else is a separate program
- `Home` is the one agreed exception to "what you see is what's on disk"

**Several shells** (built after 0.7)

- You can have up to 7 shells at once, so programs in one keep running while you use another
- Each shell has its own console: its own keys, and a record of its last 16 KB of output. Only the front one is on screen, like the Linux text consoles
- Console 0 is the system's (init, login, the task menu and start-up items); shells use 1 to 7
- Switching clears the screen and plays the shell's record back, so you see what it printed while you were away
- Clearing the screen (ESC [ 2 J) starts a console's record afresh, so cleared text never comes back. Login clears console 0 once the first shell is up and again at logout, so the next person at the login prompt doesn't see the last one's login or start-up items' output (fixed 5 Dec 2026: the old login text used to replay after logout)
- `newshell` (short `new`) or **Ctrl-E** opens a new shell and switches to it
- **Ctrl-N** goes to the next shell. Ctrl-Tab is the intended key, but over a terminal it arrives as a plain Tab, so it can't be told apart from Tab completion. Ctrl-Tab comes with the Pi keyboard driver, like Ctrl+Alt+Esc
- With more than one shell open, the prompt starts with its number in grey: `2 Home ]`
- `exit` closes this shell; closing the last one logs you out. `logout` ends the whole session, every shell included
- Closing a shell stops everything running in it
- Login runs the session: it opens a console for each new shell, notices when one ends, and closes its console
- Ctrl-T, Ctrl-N and Ctrl-E never reach programs; Ctrl-N and Ctrl-E do nothing while the task menu is open

**Task menu**

- A boxed text window pops up, centred, over the current screen, styled after the IIgs desk accessory menu. It's built on the Toolbox
- A rainbow strip runs along the top, with the title, such as "GS/OS 64 Tasks", below it and the three tabs on the right
- Three tabs: Tasks, Shells and Activity. Tab, or Left and Right, moves between them
- **Tasks:** each task with its state: Active, Background or Waiting. Arrow keys move a blue highlight bar; S stops the task, after a Caution alert (Stop or Keep; Keep is the default). Stop is a force quit: the program isn't asked first
- **Shells:** each shell, what's running in it, and which is on screen. Return switches to it, N opens a new one, S stops it and everything in it, after a Caution alert
- Esc closes the menu

**Line editing**

- Up and down arrows bring back earlier lines
- Left and Right move along the line, Home and End jump to its ends, and Delete removes the character under the cursor. Typing and backspace work where the cursor is; Tab completes the word just before it
- Long lines wrap onto more rows and can be edited across the wrap: the shell asks the screen width at each prompt and moves between rows as needed
- Tab finishes a command or file name; names with spaces are quoted for you, folders get a `/`
- When several names match, Tab fills in what they share; Tab again lists them
- After `prefix` (or `pre`), Tab offers only folders, since that's all it can go into

**Access in `cat -v`** (GS/OS 64's own style)

- Columns: Name, Type, Size, Modified, Owner, Group, Access
- Access is three blocks of five letters: owner, group, everyone, always in the order C R U D X, e.g. `-RUD- -R--- -R---`
- Green is allowed, a grey dash is not; "runs as owner" and "locked" show after it when set
- Names come from `System/Users`, a public list with no passwords

**Scripts** (`exec`, built after 0.7)

- `exec FILE` runs a text file of commands, one per line, as if each were typed
- It's a separate program: it starts a shell of its own that reads the script (`shell -script FILE`), so the script uses exactly the same command handling as the prompt
- Because the script has its own shell, `prefix` and `home` inside it don't change your folder, like running a script in Unix
- Blank lines and lines starting with `#` are skipped; each line is shown in grey, after a `]`, as it runs
- The first command that fails stops the script, with the line number; `exec` then fails too, so a script that calls another stops as well
- `logout` can't be used in a script; `exit` ends the script early
- Scripts can be up to 64 KB

**Running programs**

- Type a program's name and it runs, if its type is BIN or APP; a script (EXEC) runs the same way. No ProDOS dash needed
- SYS programs are part of the system: typing one's name says so instead of running it, and Tab doesn't offer them
- Search order (from 5 Dec 2026, names step 7): the built-ins, then the name lists (`System/Commands`, then `System/Utilities`, then `/Apps`, then `Home/Apps` with your "use mine" answers), then the current folder last, so a file there can't stand in for a real command. A name with a `/` runs from that path
- **Names and aliases (designed 5 Dec 2026, all 9 steps built):** full design in `docs/names-spec.md`. Every command becomes an APP package whose `package.info` lists its name, aliases and a random id; no installer; `System/Commands` names always win, then `/Apps`, then `Home/Apps`; the current folder moves to last; the 3-letter guess goes; the name lists are `System/Names` and `Home/Settings/Names`, kept in a small Btrieve-style libgs database. Build steps 1 to 6 (folder dates, `package.info` format, the database library, the libgs names code, `System/names` (now `System/nameupdate`), `mkvol`) done 5 Dec 2026. Every command is now a package with its program locked inside; its aliases and description are two lines in the comment at the top of its `.c` file, which the Makefile passes to `mkvol app` (Paul's choice). `mkvol app` replaces a plain program from an older disk with its package (Paul's choice), and `mkvol names` writes `System/Names`. `System/nameupdate` runs at startup, and the shell starts it before a command when `System/Commands` or `/Apps` has changed. A package with no id uses its path as its id, so it still works (Paul's choice); renaming or moving it then counts as a new app. Step 7 done 5 Dec 2026: the shell looks names up in the lists, keeps your own list up to date, asks "use mine?" once, and Tab offers names from the lists. If a list can't be read, the shell looks in its folders by full name, with a grey note (Paul's choice). A script (`exec`) never asks "use mine?": it uses No for now and the question waits for the prompt (Paul's choice). Plain programs (not packages) in `/Apps` and `Home/Apps` are no longer found by name (Paul's choice: every app is a package). Step 8 done 5 Dec 2026: the `names` command shows clashes (`names -a` adds every name; Paul's choice), `help` builds its list from `System/Names` and each command's `description =` line, and the first shell after login notes clashes found since your last login (Paul's choices: each clash keeps the date it was found; the first shell prints the note, after waiting for the startup check). To free the name for the command, the updater `System/names` became `System/nameupdate` (Paul's choice). Step 9 done 5 Dec 2026: GS Edit runs as `gsedit`

**Commands**

Every command has a short name (an alias, in its package). A future 8-bit or 16-bit compatibility mode may revisit ProDOS names and behaviour.

| Command | Short | What it does |
| --- | --- | --- |
| `catalog` | `cat` | List a folder; `-v` for the full listing, with owner, group and access |
| `prefix` | `pre` | Change folder (built into the shell) |
| `home` | | Go to your home folder (built into the shell) |
| `create` | `cre` | Make a folder |
| `delete` | `del` | Delete a file |
| `rename` | `ren` | Rename a file |
| `copy` | `cop` | Copy a file |
| `move` | `mov` | Move a file |
| `type` | `typ` | Show a text file |
| `lock` / `unlock` | | Protect a file from changes |
| `filetype` | `fil` | Show a file's type, or change it (with a warning) |
| `access` | `acc` | See or set access, e.g. `access "My Notes" everyone R` |
| `owner` | `own` | Set owner and group |
| `online` | `onl` | List disks |
| `format` | | Format and name a disk |
| `exec` | `exe` | Run a script of commands |
| `user` | `use` | Show who you are |
| `password` | `pas` | Change your password |
| `desktop` | `des` | Switch to Desktop mode |
| `newshell` | `new` | Open another shell and switch to it (or Ctrl-E) |
| `exit` | | Close this shell (built into the shell) |
| `logout` | `bye` | Log out, closing every shell (`log` opens the Log Viewer: Paul's choice, 7 Dec 2026) |
| `restart` | `res` | Restart |
| `shutdown` | `shu` | Shut down |
| `help` | `hel` | Help |

Dropped from ProDOS: `bload`, `bsave`, `brun`, `pr#`, `in#`, `load`, `save`, `chain`, and the file commands `open`, `read`, `write`, `close` and similar.

## Desktop look and feel

The desktop is dark, with the six retro rainbow colours as highlights.

- Dark desktop, flat surfaces, soft rounded corners
- Smooth vector icons
- One menu bar at the top: system badge, then File, Edit, View, Special
- No app list at the top right; switching happens in the system menu
- Font: our own, Ada.64, inspired by the IIgs Shaston font. Smooth outlines on a whole-dot grid, 1-dot strokes; a fixed-width face, Ada.64 Mono, for text. Includes MouseText (with the IIe's running man). Made 5 Dec 2026; details in `docs/desktop-spec.md`
- Original boot chime
- **One text cursor** (Paul, 11 Dec 2026): the Apple IIe's checkerboard, U+F814, in the text's own font and colour. Lit while typing, then blinking; every cursor blinks together, as `cursor blink` in System Settings.ini says (250 ms). The Toolbox owns it, as AppKit does on macOS: text areas and fields draw it, and a program drawing its own text asks for it (`tb_draw_cursor`, Tinker's `drawCursor`). Every program uses it now: GS/Term, the login window, the startup screen, Beagle's address bar, Foxcroft, Oceanus and Little Code Person (11 Dec 2026). The speed is System Settings > Appearance > Cursor: Steady, Slow, Normal or Fast. `docs/toolbox-spec.md`, "The text cursor"

**System menu** (opens from the disk badge)

- Top: About GS/OS 64, Control Panel, System Info
- Middle: a Running section listing running programs with small coloured icons
- The list shows up to four programs and scrolls for more; pick one to switch to it
- If nothing is running, the Running section and its divider are hidden
- Bottom row: Switch to CLI and Log Out
- Shut Down, Restart and Empty Bin stay in the Special menu, as in GS/OS
- The Running section has a Task Manager item that opens the full task manager

**Task Manager** (opened from the Running section of the system menu)

- One window, two tabs: Tasks and Activity, so no separate activity program is needed
- **Tasks tab:** each task with icon, user, state, CPU and memory; click a heading to sort
- States are colour-coded: Active green, Background yellow, Waiting grey
- Switch To and Stop buttons; Stop asks to confirm with a Caution alert
- System tasks are shown; stopping them needs an admin
- **Activity tab:** CPU graph, memory bar (apps, system, free), disk read and write, network in and out
- Which tasks a user can see depends on their access group
- The CLI task menu has the same Activity view, switched with the Tab key

**Control Panel**

- Panel list on the left, the chosen panel's settings on the right
- Panels: Display, Sound, Mouse, Keyboard, Date and Time, Users, Colours, Startup, Network
- Each panel is a separate small program, like the GS/OS CDevs, so new ones can be added later
- In CLI mode, the same panels open as text menus
- Startup panel: start in CLI or Desktop, boot chime on or off, chime volume, log in as a set user or ask each time
- Access: changing settings is admin only to start; wider access can come later
- **Built first (5 Dec 2026): System Settings**, for each person's own settings, like macOS's System Settings. Panels so far: Appearance (CLI colour, and your picture for the login screen), Startup (start in CLI or GUI) and File Colours (the colour each file type shows in, in cat; defaults match the Finder folder colours, and only changed colours are written to the file). These live in `Home/Settings/System Settings.ini`, not the shared `System/Accounts`, so each person has their own. Also Apps (5 Dec 2026): who may run each app, for everyone, changed in each app's `package.info` (see Run lists and rights). Panels are built into the app for now, not separate CDev programs

**Alerts**

- Three types, each with its own colour for the top strip, icon and default button
- Note: blue circle with an i
- Caution: yellow triangle with an exclamation mark
- Stop: red octagon with a cross
- The default button has a thick ring, as in GS/OS; Return presses it, Esc always cancels
- A soft beep plays with each alert, a nod to the Apple II
- Stop alerts are also saved to the system log (built 7 Dec 2026: `tb_alert` calls `gs_log_warning`; see `docs/system-log-spec.md`)
- In CLI mode, alerts show as text boxes with the same keys

**Colour palette** (used everywhere: badge, pinstripes, folders)

| Colour | Hex |
| --- | --- |
| Green | #61BB46 |
| Yellow | #FDB827 |
| Orange | #F5821F |
| Red | #E03A3E |
| Purple | #963D97 |
| Blue | #009DDC |

**System badge:** a slim 3.5" floppy disk with a six-stripe rainbow label. A large round bite replaces the usual sloped top-right corner, cutting into the shutter. Note: rainbow plus bite is close to Apple's old logo; fine privately, worth revisiting if the project goes public.

## Windows

Windows keep the GS/OS parts, drawn flat and dark.

- Title bar with pinstripes in the six rainbow colours
- Title sits in a gap in the stripes
- Square close box on the left, in red
- Tuck box on the right, in green (it was the box-in-box zoom button): tucks the window into the switcher. A box with a filled bar along its bottom; in the Retro style, an outlined flat strip (Paul, 10 Dec 2026). See `docs/appearance/appearance-styles.md`
- Info bar under the title: item count and free space
- Auto-hide: title and info bar slide away when the mouse leaves the top; a thin rainbow strip stays as a handle
- Scroll bar: slim pill over the content, no arrows
- Resize grip in the bottom-right corner
- Other title bar styles, controls and pointers: see Appearance styles

## Appearance styles

In `docs/appearance/appearance-styles.md`, with the pictures beside it. The theme file format is in `docs/theme-format-spec.md`.

## Sound

Every program's sound goes through one place (Paul's choice, 6 Dec 2026): `System/musicshop`, the only program that calls the kernel's sound call. init starts it first, before the startup screen.

- Programs ask through its letterbox, with libgs calls (`musicshop.h`): Ensoniq chip registers, memory and volume; Apple II speaker clicks; WAV files (`gs_play_sound`, in a share). No escape codes.
- Each program gets its own chip and speaker, made when first used and dropped when the program ends (a bell from GS_BELL_ON_END).
- Everything is mixed and heard, in front or not (Paul's choice). Stereo, 48,000 a second, 20 ms pieces, about 120 ms kept ready.
- The chip and speaker code moved from GS/Term (which used to make GS/BASIC's sound from escape codes in its output; that route is gone) into the server. GS/BASIC and the startup chime use the server; so does Solitaire.
- Later: a program asking to go quiet while it's behind; a volume per program.
- VoxBox, the voice (11 Dec 2026, Paul's name and choices: British, no voice banks or models, part of Music Shop): a formant synthesiser by rule. The speaking program reads its words into sounds (libgs: a British word list on the disk, then spelling rules); Music Shop only makes the sound, from numbers it checks. Singing is started from the song's own clock, so it keeps time and loops with it. Within a line, each vowel lands on its note: the breath after P, T or K comes out of the vowel's own time when sung, not added after it (found by Paul's ear, 11 Dec 2026: "person" came in late). `docs/voxbox-spec.md`, "Singing in time".
- Songs made by a program (10 Dec 2026): written as a MIDI file in memory (`gs_midi_write`, the reader's other half) and handed over like a file's (`gs_play_song_data`), so Music Shop still has one kind of song and nothing new to trust. Tinker's `playMusic` and `saveSong` are built on it.

## The Scrap (copy and paste)

One Scrap for each person, for copy and paste between every program (Paul's choices, 6 and 7 Dec 2026; desktop-spec, "Piece 4, step 6"):

- Kept in memory by `System/Scrap`, which login starts for each session, as the person; logging out ends it, so the Scrap is emptied. Nothing is written to disk.
- It holds several kinds of the same thing at once, each labelled with its file type (TXT now; pictures later), up to 64 MB in all.
- It keeps its own copy, so a paste still works after the program copied from has quit.
- Programs use libgs (`gs_scrap_put`, `gs_scrap_get`, `gs_scrap_list`); the Toolbox's Cut, Copy and Paste use it, so apps don't change (if the Scrap can't be reached, a program keeps its own, as before). From a shell: the `scrap` command (`-v` lists it, `-e` empties it).
- Paste in the menu bar is never greyed: a program can't know when another one copies.
- A right click on any text area or field (desktop) gives Cut, Copy, Paste and Select All, made and done by the Toolbox for every program.
- GS/Term pastes by typing the Scrap's text into the shell (a new line is Return, other control keys left out): Edit > Paste in a window, the system key and V in either kind.

## Desktop-only calls in text

The Toolbox knows which of its calls only work on the desktop (`tb_set_painter`, `tb_set_size_limits`, `tb_set_zoom_size`, `tb_keep_place_as`, `tb_start_drag`). In text, one made while a program handles a menu choice shows a Note, "This needs the desktop.", and greys that item for the rest of the run; any other time it's quietly ignored (Paul's choice, 6 Dec 2026; built 7 Dec 2026). Programs needn't check.

## GS/Term runs as the person

Paul's choices (7 Dec 2026; desktop-spec, questions 89 and 90): GS/Term reads what the person's programs print, escape codes and icon paths included, so it mustn't have the system's rights.

- The kernel lets a shell's owner use its window calls (size, the copy of what's printed, typing into it), only from the program holding the window.
- In CLI mode, login names GS/Term as the terminal (`GS_CONSOLE_TERMINAL`): only it reads the screen's text, only from the person's own consoles (never console 0, the system's). It doesn't open the screen: it draws into a share and the window server copies it on (`WINDOWSERVER_SHOW_PICTURE`), so "a person's program never touches the screen" stays true.
- A terminal isn't asked to quit at logout (it ends with its shells).

## GS/Term on the Toolbox (stage 8)

Paul's choices (7 Dec 2026; desktop-spec, "Stage 8", questions 103 to 107): GS/Term follows the same rules as every other window, and CLI mode becomes full-screen GS/Term windows on the window server (not built yet). Ctrl keys are the terminal's and work exactly as on the serial line; the system key is the GUI's.

- On the desktop there's one GS/Term for each person, a Toolbox program with a window for each shell (question 107). Login starts it with `gsterm --window N...` and hands it each new shell in a letter (`gsterm.h`); if it ends with shells open, login starts it again and the windows come back.
- The Toolbox gained what it needed, for any program: terminal windows (`TB_WINDOW_TERMINAL`: keys as the bytes a terminal sends, `TB_EVENT_TYPED`; only the system key works shortcuts and menus), painting only the part that changed (`tb_redraw_part`, `tb_painting_part`), and letters from system programs (`TB_EVENT_LETTER`).
- Closing a window closes its shell: the person's program holding a console's window may close it (`GS_CONSOLE_CLOSE`).
- **Ctrl is the terminal's, the system key the GUI's** (Paul, questions 105 and after 113): on the desktop a plain Ctrl key never works menus, fields or the bar; it goes to the program as a key. Shortcuts there are the system key's (Ctrl-Option or Command on a Mac), and key bars show "^" as the tiny badge. In text, Ctrl works as always.
- **CLI mode is the desktop without Scout** (questions 103, 104, 113 to 115; built 7 Dec 2026): with a screen, login starts a session on the window server in both modes; in CLI mode each shell is a full-screen GS/Term window (`gsterm --cli`) in the CLI's own look, and other programs, Task Manager and alerts open as windows over it. The screen saver and its lock work there too. Console 0's lines go to the system log (and the serial line).
- **Full-screen windows** (questions 108 to 112): any window that can zoom can fill the whole screen, bar and all, with no frame, and stacks like any other. A blue box (a box filled to its edges) beside the zoom box, Full Screen in the Window menu, or the system key and Return switch it; resting the pointer at the top edge slides its title bar down, whose blue box takes it back where it was. While it's in front the system key and Space brings the bar up. `TB_WINDOW_FULL_SCREEN`, `tb_set_full_screen`; `WINDOWSERVER_FULL_SCREEN`, `WS_FULL_SCREEN`.

## Solitaire

The first game (6 Dec 2026). Klondike, Windows-style. Paul's choices:

- Suits are retro computers: Apple ][, Commodore 64, IBM PC, ZX Spectrum. Drawn as the machines themselves, not their makers' logos (trademarks).
- Classic red and black: Apple ][ and Spectrum red, C64 and IBM PC black.
- The backs carry the GS/OS 64 badge (`ink_badge`).
- Draw 1 by default, Draw 3 in the Game menu. A change applies from the next game (at once if nothing's been played).
- Moves and time in the info bar, nothing else. Undo counts as a move.
- No Toolbox drawing area exists yet, so it draws its own window with Ink through the window server, like Window Test.
- Pips only in the middle; the corners show just the rank. Each machine has a splash of GS/OS colour.
- Court cards are our own 8-bit characters, in the suit's red or black with gold crowns: King a gorilla, Queen a wisp, Jack a one-eyed alien.
- Winning: the deck spills over the table and the three characters, in GS/OS colours, jump out of the foundations and eat it, then line up over the banner.
- It lives in `Apps/Games`, which has the Games folder icon.
- Music for the win: our own tune on its own Ensoniq chip (lead, bass, hi-hat), looping through the feast, then a fanfare for the bow. Played through Music Shop.
- Apps in subfolders of /Apps (like Apps/Games) aren't in the name list, so `solitaire` isn't found at a prompt; they're opened from Scout (Paul's choice, 6 Dec 2026).

## Rex Rocket

The third game (7 Dec 2026), built overnight; every call was made without Paul and is listed in [rexrocket-spec.md](rexrocket-spec.md) with **(to check)** marks.

- A side-scrolling run-and-gun, Duke Nukem and Commander Keen in spirit, our own hero (Rex), villain (Dr Sprocket), robots, city and tune.
- Laid out at 320 by 200 game units. Since draft 2's step 1b, everything is an SVG drawn by Ink at the window's own scale, filling the window at any size with black bars only where its shape differs. Each picture is drawn once into a cache per size and copied each frame, so Ink's cost is paid on a resize, not every frame. A cached tile covers every dot of its box, rounded up, so tiles meet with no seams at any scale.
- Fixed steps of 1/60 s; positions in 1/256ths of a pixel.
- Levels are text files in the package (`Levels/1.txt` to `4.txt`), so they can be changed in GS Edit. A bad file shows its line, never crashes.
- **Held keys**, for every game: the window server now tells the front window when a key is let go (`WS_KEY_UP`, 17), and the Toolbox keeps which keys are down, `tb_key_held(usb)`, by USB key number, so it's the same key on any layout. All are let go when the window goes to the back. Doom will need the same.
- **Shared game pieces** in `userland/apps/common/`: `chiptune.h` (tunes and effects on the game's own Ensoniq chip, through Music Shop) and `letters.h` (our 5 by 7 letters). Ratbags uses both now (`letters.h` since its art was redone, 8 Dec 2026). Oceanus still carries its own copies; moving it over is for Paul to decide.
- **Draft 2** (7 Dec 2026): Paul's decisions from his first play, in the spec. Built one step at a time, Paul playing each.
- **Crates are tiles** while still. A push or a fall moves one a whole tile: it's put in the map where it's going at once, and drawn short of it until it arrives. So levels stay a grid, and shots, walls and the checker need no new cases. One piece of code moves and drops both kinds; a steel box is just a crate that shots don't open.
- **No dead ends** (Paul's rule): the level checker plays every move with the game's own code and proves the exit can still be reached from anywhere Rex can get to. Dying to get out counts as stuck. A move only depends on the map near Rex, so its result is kept and reused when that part of the map is the same.
- **Weapons are a table** (step 2): each row says how it fires (straight, a chaining spark, a lob, a flash, a ring), how often, what it costs and how hard it hits. One `fire()` and one `step_shots()` read it. Robots and tiles are hit through `hit_thing` and `hit_tile`, so every weapon breaks walls and opens crates the same way.
- **One battery meter, and the Keytar is free** (Paul's rules, 7 Dec): no ammo to count, and since any weapon breaks walls, a flat battery can never trap Rex.
- **Rex holds things by picture:** each of his nine poses is drawn once per thing in his hand (none plus six weapons), named `rex-POSE-HOLD`. That keeps the knee-bend's body bob and the hand in step without the game knowing where his hand is.
- **The tools test the code that ships:** the harness and the checker #include `rexrocket.c` against the real headers, with stand-ins only for the GS/OS and Toolbox calls.

## Scout, folders and Bin

[Scout](scout-spec.md) is the desktop file manager. Folders are colour-coded automatically.

Desktop login starts Scout. Apps, Home and Common sit alongside the contents of the person's Desktop folder. The startup drive sits on the right.

Click an item to select it. Double-click to open a folder or launch an app, on the desktop or in either Scout view.

- Disk icons stack down the right of the desktop, each with its own colour
- The Bin sits bottom right, under the disks
- The Bin changes when full: lid tips open, coloured scraps show
- Scout draws and handles the disk and Bin icons on a layer the window server keeps behind ordinary windows
- Empty the Bin from the Special menu
- Plain folders take the colour of what is mostly inside them
- Users can change any folder's colour; their choice always wins

| Folder type | Colour | Icon |
| --- | --- | --- |
| System | Blue | Gear |
| Apps | Orange | Box |
| Documents | Purple | Page with lines |
| Games | Green | Gamepad |
| Music | Red | Note |
| Pictures | Yellow | Mountains |

**Scout menus**

- **File:** New Folder, Open, Close Window, Get Info (type, size, owner, permissions, colour), Duplicate, Rename, Move to Bin, Find, Eject
- New Folder, Rename, Duplicate ("name copy") and read-only Get Info work in both views. Find and Eject are for later. Rename keeps the item in its folder. Folder colour editing is planned.
- **Edit:** Undo, Cut, Copy, Paste, Select All (built 7 Dec 2026, on the desktop: Select All works; the others are greyed until files can be copied and pasted)
- **View:** As Icons, As List, sorting by any detail column, and Show Hidden Files (one switch for every window, kept in Scout.ini; built 7 Dec 2026)
- **Jump:** Home, Apps, Common, System, the Bin, disks; recent folders later. Apps combines shared, personal and system application packages, labelling names that clash.
- **Special:** Empty Bin, Restart, Shut Down (built 7 Dec 2026: Scout asks the window server with `gs_end_session`, which tells login, as the badge menu does)
- The Toolbox adds the Window menu when two or more Scout windows are open.

**Shortcut key**

- Shortcuts use the system key, not Ctrl: Command on a Mac, the Pi key on the Pi 400, the Windows key on PCs
- Menus show it as a tiny disk badge, as the IIgs showed an Apple

## Filesystem

The filesystem is a modern successor to the ProDOS volume format.

- Every file carries a type code, as in ProDOS (TXT, SYS, BIN and so on), so names need no extensions
- File names are case sensitive
- Long names with spaces are allowed
- Each file has an owner and a group, with C R U D X access for the owner, group and everyone else (see Accounts and access)
- Files have two parts, as in GS/OS: a data fork (the content) and a resource fork (icon, menus, layouts, words, sounds)
- Programs reach the resource fork by adding `GS_OPEN_RESOURCE` to the open mode; reads and writes then work as for the data fork. Writing one fork leaves the other alone. A folder's resource fork can't be opened
- `copy` copies both forks
- `cat -v` shows a file's size as both forks together, as ProDOS did
- A folder's modified date changes when an item in it is created, deleted, renamed, or moved in or out (both folders), as in Unix. Built 5 Dec 2026 (names step 1) in `common/gsfs.c`, so the kernel and `mkvol` both have it. No disk format change. An item's own date doesn't change when it's renamed or moved
- **Saving safely, with no size limit but the disk** (built 5 Dec 2026, Paul's decision; tested on the Mac side, not yet in QEMU): a file's new contents go into free space a piece at a time (1 MB at a time from the kernel) while the old contents stay untouched; only when the whole file is written does its entry switch over, and only then is the old space freed (as Defrag does). If a write fails, the disk fills up, or the program crashes or is stopped mid-save, the new pieces are freed and the old file is still whole. A file of 1 MB or less is still placed in one go, in one run; bigger ones go piece after piece, so they usually end up in one run too. Saving needs room for both copies while it happens. The old 64 MB limit (`WRITE_MAX`) is gone. Code: the writer in `common/gsfs.c` (`gsfs_writer_start` / `_add` / `_finish` / `_abort`; `gsfs_write_all` uses it, so `mkvol` saves safely too); the kernel's `file_write` / `close_file` in `kernel/core/syscall.c`; `process_abandon` for crashes and stops
- Copying to FAT or exFAT disks: a hidden `.resource` folder is written alongside, holding each file's resource fork, type code and permissions, so nothing is lost on the round trip
- Standard folders are named with capitals by default (System, Apps, Documents)
- The desktop shows the real filesystem names: no translated or display-only names
- Each disk is named when it is formatted, and that name is its root, as in ProDOS: `/Main Drive/Projects`
- The startup drive is called **Main Drive** (Paul's choice, 6 Dec 2026; it was Hard Disk), since most drives today are SSDs. `mkvol volume <image> <name>` renames an existing disk; run `mkvol names` after it so the names list has the new paths
- File types are up to 5 characters, to leave room for many more types
- Types follow GS/OS style (see File types below)
- All applications, text or graphical, come as a self-contained package: everything they need is inside, nothing to install, and deleting the package removes the app
- A package is a folder with the file type APP; the Finder shows it as one app
- A folder's type is set when it's made, as a file's is (8 Dec 2026, Paul's choice): `gs_create_folder_type(path, "APP")`, or `gs_create_folder` for DIR. The kernel checks the same rule on making and on set-type: a folder is DIR or APP, a file never is. Putting a package together (folder, `package.info`, program) is libgs's job, `gs_make_package` (`package.h`), not the kernel's: the kernel gives the pieces and does no orchestration
- Running the folder runs the app: a file inside holds the instructions, such as which binary to start
- The instructions file is `package.info`, and it is hidden. It follows the settings standard (type INI): `binary`, `name`, `aliases`, `id` (16 random hex digits, made once) and `maker`; see `docs/names-spec.md`. Built 5 Dec 2026 (names step 2): the kernel reads the whole file for a `binary = name` line (any capitals, spaces optional, `#` comments); the program must be a BIN inside the package, so a `/` in the name is refused. The old `binary:` form is no longer read; `mkvol app` turns it into the new one
- Each package carries its own icon: a hidden SVG file called `Icon` at its top, 64 by 64 units, in the shapes Ink can read. Apps without one show `System/Icons/App`. Full rules in `docs/names-spec.md` (Icon)
- App settings live in each person's home, in `Home/Settings`, one file per app named after it (`GS Edit.ini`), so they stay private with no extra rules. Deleting a package leaves its settings behind (Paul's decision, 5 Dec 2026: the kernel shouldn't police settings folders inside packages)
- Databases (built 5 Dec 2026, names step 3): libgs `db.h` / `db.c` keep files of records found by a key, like Btrieve. Paul's choice: plain text for now, one record per line, fields between tabs (tabs, newlines and backslashes written as `\t`, `\n`, `\\`), up to 12 fields, sorted by the first field ignoring capitals, then exactly. Keys are unique. The core (`common/gsdb.c`) is shared with `mkvol`, and kept out of the kernel. A file that can't be read properly is never saved over. It can become a B-tree later without changing the calls
- Settings files are `name = value` lines with the INI type; the standard is in `docs/editor-spec.md`. Built 5 Dec 2026: libgs `settings.h` / `settings.c` (open, read on/off, numbers and text, set, save). Saving keeps comments and unknown lines, leaves a line alone if it already means the same (`ON` for on), and never saves over a file it couldn't read properly (too big, unreadable, or not text). Since 6 Dec 2026 (stage 6, step 5, bit 3) saving reads the file again and puts in only this copy's changes, under a brief claim, so two copies don't undo each other's (the later save wins for the same setting)

Example package:

```
Note Pad          (APP)
  package.info    hidden: which binary to run, name, aliases
  Icon            hidden: the app's icon, an SVG (see docs/names-spec.md, Icon)
  note pad        the program
  Help
  Sounds
```

**File types** (built after 0.7)

| Type | Means |
| --- | --- |
| SYS | Part of the system: kernel, init, login, shell, task menu, tidy and other background tasks. The system and other programs start these; the prompt won't run them by name |
| BIN | A program you run |
| APP | An application package: a folder with everything the app needs, settings included |
| EXEC | A script of commands; type its name to run it (`exec FILE` runs any text file) |
| TXT, MD, CSV, HTML, JSON, C, PY… | Text and program source |
| PNG, GIF, JPG, HEIC, WAV, MP3, FLAC, MOV, MP4… | Pictures, sound and video |
| PDF, DOCX, XLSX, EPUB, ZIP, GZ, DMG… | Documents, archives and disk images |
| DSK, PO, 2MG, WOZ | Apple II disk images |
| TTF, OTF, WOFF… | Fonts |
| DAT | Data the system couldn't identify; never run or shown as text |
| DIR | A folder |

- The known types live in `System/File Types`, a text file admins can add to, like the GS/OS file type descriptors. Each line gives the type, its extensions, its MIME type (the standard Internet name, such as `image/png`), its header (where it starts and its bytes) and a description; a type can have more than one line, one per header
- It starts with about 100 common types. Extensions and MIME types follow the Apache HTTP Server's `mime.types` (Apache License 2.0) and the IANA registry; headers come from each format's published specification. The freedesktop.org list wasn't used: it's GPL, which doesn't fit GS/OS 64's licence
- Headers are only listed when a text file can't start with them by chance (so BMP's "BM" and Windows' "MZ" go by extension), because a matching header locks a file's type
- Several types can share a header (DOCX, XLSX and EPUB are ZIP inside; MKV and WebM): the extension picks between them, otherwise the first listed wins
- A file coming in from outside gets its type in this order: its header (which always wins: a file called `x.txt` that starts with `%PDF` is a PDF), then its extension (`.md` is MD), then TXT if it looks like text, otherwise DAT
- GS/OS 64's own files keep the type they were saved with; nothing is re-guessed
- `filetype FILE` shows a type; `filetype FILE TYPE` changes it, after a red warning and a Y to confirm
- A file with a known header can only be given a type whose header matches: a PNG stays PNG, and a program (ELF) can only be BIN or SYS. Folders are always DIR or APP; locked files must be unlocked first
- The kernel's part is only the mechanism: changing a type needs U (update) on the file. The header rule is policy, applied by `filetype`, so another program could still change a type directly
- `mkvol add` on the Mac works out the type the same way when none is given

**On-disk format (version 1, built in Phase 2)**

- 4 KB blocks. Block 0 is reserved for a boot block, block 1 holds the volume header, then a free-space map with one bit per block
- The root folder's entry sits inside the volume header, and its name is the volume name
- Like ProDOS, folders hold each item's details directly, in fixed 512-byte entries
- Each entry holds: name (up to 251 bytes, 255 before version 4), type (up to 5 characters), ProDOS-style aux type, flags (folder, hidden, locked), owner and group (16-byte ids since version 4), access, created and modified times, and the data and resource forks
- Access is 16 bits: five letters each for owner (bits 10 to 14), group (5 to 9) and everyone (0 to 4), plus "run as owner" (bit 15). Format version 4 (6 Dec 2026: owner and group ids, the disk's built-in ids in the volume header; version 3 brought file ids, version 2 C R U D X; version 1 used Unix read/write/run). A new item belongs to the system until the kernel gives it to whoever made it
- Each entry has its own id, a 16-byte UUID (version 7: the time it was made in milliseconds, then random bits), given when the file or folder is made and never changed: renaming, moving, saving and the Bin keep it; a copy gets a new one. In the entry's spare bytes, so entries stay 512 bytes. Shown to programs in `struct gs_file_info.id`. The kernel makes them with `random_fill` (also behind `GS_CALL_RANDOM`), `mkvol` with the Mac's random source (Paul's choices, 6 Dec 2026, questions 53, 55 and 57)
- Opening by id (UUID index, bit 4, 7 Dec 2026): `GS_OPEN_BY_ID` on the open call finds a file wherever it is now, through the index, with the same checks as its path (R on every folder above, the rights on the file, claims). A program can ask an open file where it is now (`GS_INFO_OPEN_FILE` on the info call). Every save follows the file's id: moved while open, it's saved in its new home; deleted, locked, claimed or no longer reachable, the save is refused and the old file kept. A JumpLink opened by its id opens what it points to, as its path does. `cat -i` shows ids. No app is a special case: all use the same calls (desktop-spec, "Bit 4, opening by id")
- Each fork keeps its first four runs of blocks in the entry; more runs go in a chain of overflow blocks (255 runs each), so a file is never refused while space remains
- Folders double in size when they fill up
- One filesystem implementation is shared by the kernel, the boot loader and the Mac tool `mkvol`

**Fragmentation** (handled the Linux and macOS way, built in version 0.3)

- **Prevented:** a file's data is placed near its folder, in one run where possible, and space is only chosen once the whole file is known (as with ext4)
- **Fixed quietly:** the Tidy program makes files of 20 MB or less that have spilled past their four built-in runs whole again, when the computer is idle (the size rule macOS uses)
- **Fixed on demand:** the **Defrag** app (`System/Utilities/Control Panel/Defrag`, an APP package) makes every file whole and gives back folder space straight away, like Linux's e4defrag. `mkvol defrag` does the same from the Mac
- Defrag copies first, then switches the entry, then frees the old blocks, so a file is never left half-moved
- If there is no single gap big enough, the file is left as it is
- **Tidy (a start-up program):** starts 3 minutes after boot and checks once a minute. If the computer was at least half idle, it walks the disk one item at a time, making fragmented files whole and compacting folders where at least half the space is wasted. It holds the files lock only briefly for each item
- Folders grow by doubling; compacting slides items to the front and gives the empty blocks back, so an emptied folder returns to one 4 KB block

## System API and start-up

Programs never touch hardware or the disk directly: they ask the kernel through numbered system calls, as ProDOS, GS/OS, Linux and macOS programs do.

- Programs run in user mode, each in its own protected memory; one that crashes is stopped without affecting anything else
- Each program's memory map has its own ASID. On CPUs with PAN (ARMv8.1 and later; QEMU runs a Cortex-A76), the kernel can't touch program memory except through `copy_from_user` and `copy_to_user`. The code is still built for the Cortex-A72 and checks for PAN at start-up
- Calls are made the 64-bit ARM way: call number in x8, parameters in x0 to x5, `svc #0`, result in x0; negative results are error codes
- The full list lives in `gs_api.h`; **libgs** (`gs.h`) wraps every call as a C function, plus printing, strings and paths
- Programs carry only what they use (8 Dec 2026, Paul's choice B): libgs is a library (`libgs.a`) like libtb and libink, every function and piece of data has its own section, and each program is linked with `--gc-sections`, keeping only what it reaches from `_start`. The 73 programs then went from 19.0 MB to 7.6 MB in all; `catalog` from 193 KB to 50 KB
- The kernel keeps only mechanisms (disk, memory, tasks); policies like housekeeping live in programs
- **Shares** (Phase 4 stage 6, 6 Dec 2026; Paul's choices): memory two programs can both see (`GS_CALL_SHARE`). The program makes it and gives it, so the maker pays; it can be given read-only; it lasts until everyone has dropped it or ended. A window's two pictures (double buffering) are shares given to the window server. See `desktop-spec.md`, stage 6

**Keeping memory small** (8 Dec 2026, Paul's aim: as small and quick as we can make it). The window server went from 85 MB to 36 MB, and Scout from about 25 MB to 15 MB.

- **Spare pictures:** a window that's shown nothing new for 5 seconds lets go of its back picture; it's made again, fresh, before the window next draws (`WINDOWSERVER_DROP_PICTURE`, `WINDOWSERVER_NEW_PICTURE`, `gs_window_drop_picture`, `gs_window_new_picture`; windowserver.h, "Spare pictures"). `TB_WINDOW_STILL` (Scout's folders) makes it 1 second. GPU painters and windows that want frames keep both
- **Desktop picture:** once the GPU has its copy, the window server frees its own; it's drawn again from the file only if the CPU needs it (`wsgpu_backdrop_kept`)
- **Overlay:** only as tall as the menu bar at rest; full screen while a menu or the title peek is up, and back 5 seconds after (`wsgpu_overlay_rest`)
- **Frames and glows in pieces:** each window's chrome is kept as its top and bottom, whole, and one row of each side, stretched by the GPU (`wsgpu_chrome`, `wsgpu_chrome_piece`; `CHROME_PAD`). The atlas is half a screen. Kept whole, a few big windows overfilled even one screen's atlas, so it started again every frame and dragging was jerky (tried and undone the same day)

**The screen** (Phase 4, stage 1, piece 1; 5 Dec 2026)

- The kernel draws nothing. It keeps the framebuffer (the screen's memory, 4 bytes a dot, 8 MB at 1080p) and lends it to one system program at a time (`GS_CALL_SCREEN`): `System/bootscreen` now, the window server later. The program draws straight in, then says which area changed
- Lent memory is never the program's to free: taking it back only unmaps it, including when the program ends
- The driver is in the hardware layer (`kernel/hal/qemu-virt/screen.c`, virtio-gpu in 2D), behind calls built around layers, a hardware pointer and changed areas, so the Pi gets its own
- **Ink** (piece 2), our drawing library, runs inside programs: smooth rectangles, rounded rectangles, circles, and any outline of lines, curves and arcs, with cut-outs, all in points. The badge is drawn from its shapes each time
- **Letterboxes** (piece 3; Paul's choices): short messages between running programs. A program opens a letterbox by name; plain names are the system's, others start with the person's id (32 lowercase hex digits) and a slash; programs name theirs after their app, `PERSON/APP`, so each person has one copy of each app on the desktop (step 5, bit 5, 7 Dec 2026; was the user's name, `paul/notes`). Who may post is set at opening (anyone, same user and the system, system only); the kernel stamps each message with the sender's task and user. Up to 256 bytes, 16 waiting; collecting sleeps until a post wakes it. First user: init telling `bootscreen` how far start-up has got
- **Text** (piece 4): fonts are standard TrueType. Every font is checked by our own checker before stb_truetype (v1.28) reads it; Ink fills the letters. No kerning yet
- **Keyboard and pointer** (stage 3, 5 Dec 2026; Paul's choices): the hardware layer turns QEMU's virtio keyboards, mice and tablets into USB key numbers, "moved by" and "is at" events, dropping a device's own repeats (`kernel/hal/qemu-virt/input.c`, on interrupts). The kernel queues them for one system program, the window server (`GS_CALL_INPUT`), merging moves only when the queue is nearly full. Letters come from keyboard layouts, JSON files in `System/Keyboards` (`British (Mac)`, the default for now, `British`, `US`), read by libgs (`keyboard.h`, and our own JSON reader, `json.h`), as on macOS and Linux desktops. Programs get both the key number and the letter. The window server makes key repeats and shows the pointer, black with a white edge, as the display's hardware pointer. It lends the screen to GS/Term, the CLI on the screen, keeping the keyboard and typing its keys into the front console (`GS_CONSOLE_TYPE`) (*since 7 Dec 2026 GS/Term runs as the person and borrows a picture instead: "GS/Term runs as the person"*)
- **Bells** (5 Dec 2026, Paul's choice, like the Amiga's signals): each program has 32 bells. It gives each thing it waits on a bell (a letterbox, the keyboard and pointer, the screen coming free), then sleeps until any of them rings (`gs_bell_wait`, `GS_CALL_BELL`). A bell stays rung until it's waited for, so nothing is missed. Programs of the same user can ring each other's. Small (about 50 lines in the kernel) and every new source just rings a bell. The window server is the first user: it sleeps until there's something to do. Login waits on serial keys (`gs_console_key_bell`) and its letterbox the same way
- **SVG gradients** (7 Dec 2026, Paul's call, for Rex Rocket's close-ups): Ink fills with a gradient through the same code as a flat colour, so every shape, clip and line can have one. Details and tests in `desktop-spec.md`, "What was built".
- **People's pictures** (5 Dec 2026): each person has a picture, one of Paul's 20 SVGs in `System/Pictures/People`, named in their own `System Settings.ini` (`picture = Vacuum tube`). Ink draws them with its own SVG reader (`userland/ink/svg.c`), which refuses anything it can't draw, with a reason. A new account gets one at random, preferring one nobody has; older accounts get one at their next login. System Settings' Appearance panel has a Picture drop-down. Details in `desktop-spec.md`
- **Borrowing the screen** (stage 4, 5 Dec 2026; *changed 7 Dec 2026: GS/Term runs as the person and borrows a picture instead, see "GS/Term runs as the person"*): the window server lends the screen to one system program at a time and decides who has it. A borrower asks through `gs_borrow_screen` and opens the screen only once told it's theirs. GS/Term gets keys typed into the consoles; the login screen gets keys and clicks in its letterbox. The pointer always belongs to whoever holds input (the window server), even while another program draws
- **Sound** (stage 2, 5 Dec 2026): the kernel plays one sound at a time for a system program (`GS_CALL_SOUND`), feeding the card from the timer tick; the driver is in the hardware layer (`kernel/hal/qemu-virt/sound.c`, virtio-sound). libgs plays WAV files (`gs_play_sound`), checking every length in the file first. The boot chime is the first user; a sound server that mixes everyone's sounds comes later
- **Decimals for programs** (piece 2, Paul's choice): programs may use floating point. The kernel saves each program's decimal registers when a different program takes over (`kernel/arch/aarch64/fp.S`); the kernel itself still uses whole numbers only. libgs has `math.h`. Since 8 Dec 2026 (Tinker slice 2) libgs also has an exact `strtod`, and printf's `%e` `%f` `%g`, from David Gay's `dtoa.c`, borrowed unchanged (`userland/third_party/dtoa`; its licence only asks that its notice go with it). The formatter is shared with the kernel, so its decimal part is built only with `FORMAT_DECIMALS`, which libgs sets and the kernel never does (Paul's choice). Tinker's decimals use it too: `string(x)` is the shortest text that reads back exactly, laid out by Python's rule (`1.0`, `1e16`), and a decimal that goes to infinity or NaN stops the program (docs/tinker-spec.md, slice 2). The maths functions themselves (`sin`, `cos`, `tan`, `atan`, `atan2`, `acos`, `log`, `exp`, `pow`, `scalbn`) are musl's since then, borrowed unchanged (`userland/third_party/musl-math`, MIT licence), within a unit in the last place; libgs's own short series, good to about 1 part in 10^10, were replaced (Paul's choice), and its exact `fmod` stays

**Program memory** (built after 0.7, the first step towards a text editor)

- Each program's 1 GB map: the program itself (up to 256 MB), then the heap area, then a 64 KB stack at the top
- A program asks for more memory in **blocks** of whole 4 KB pages (`GS_CALL_NEW_MEMORY`) and can hand any block back (`GS_CALL_FREE_MEMORY`); the pages go back to the system straight away
- Each block is followed by an unmapped guard page, so a program that runs off the end of a block is stopped instead of spoiling the next one
- The system always keeps 2 MB free for itself; a program can have up to 512 blocks
- `malloc`, `calloc`, `realloc` and `free` in libgs share blocks out in smaller pieces. Pieces up to 32 KB come in 12 sizes, cut from pools that double from 64 KB to 1 MB, and are kept for reuse when freed. Bigger pieces get their own block and go straight back to the system
- Chosen over a grow-only heap (Unix `sbrk`) so memory can be given back while a program runs, and over GS/OS-style movable handles, which are awkward in C

**Full-screen programs** (built after 0.7)

- A program such as an editor can turn on full-screen mode for its console (`gs_full_screen`)
- What it draws isn't kept in the console's record. When its console comes back to the front, the screen is cleared and the program is sent a Redraw key (Ctrl-L), and it draws itself again
- Other programs' output on that console is recorded but kept off the screen until it leaves full-screen
- When it leaves full-screen, or ends or crashes, the console is redrawn from its record, as if the program had never covered it
- System messages about a program, like why it was stopped, are now recorded on its console too, so they survive redraws and don't appear on another shell's screen
- libgs has screen helpers (`gs_move_to`, `gs_clear_screen`, `gs_clear_line`, `gs_show_cursor`, `gs_screen_size`) and `gs_get_key`, which turns arrow keys, Home, End, Page Up and Down, Insert and Delete into single key values
- The shell reads its keys through `gs_get_key` too, so key decoding lives in one place (5 Dec 2026)
- Keys held with Shift, Ctrl or Alt arrive as extra bits on the key (`GS_KEY_SHIFT` and so on), read from the xterm form most terminals send. Ctrl-Space arrives as a 0 byte, so "no key yet" is now its own value, `GS_ERR_NO_KEY`
- Screen size: the kernel asks the terminal and remembers the answer (24 by 80 if it never answers). On the Pi, the screen driver will simply know it
- Chosen over the kernel keeping a grid of characters for every console, which would mean writing a terminal emulator now. Phase 4's screen driver may bring that anyway

**Quitting politely** (built after 0.8)

- Logout, shutdown and restart ask programs to quit before stopping them, so an editor can ask "Save changes?". Ctrl-T's Stop doesn't ask: it's the force quit
- Only programs that say they listen are asked; the Toolbox listens for its programs. The rest are stopped at once, as before, since they couldn't answer anyway
- Programs are asked one at a time, and the shell of the one being asked comes to the front, so its question can be seen
- While a program is asking the user, it has as long as it needs. Otherwise it gets 5 seconds, then it's stopped
- If one says Cancel, the logout or shutdown is called off and the shell says which program cancelled it, e.g. "Logout cancelled by GS Edit (shell 2)." You're left in that program
- Programs on the asker's own shell are left alone, since they're waiting for it
- The kernel keeps only the state (`GS_CALL_QUIT`: listen, ask, reply, status); the asking and waiting is in libgs (`gs_quit_programs`), so logout, shutdown and restart share it
- How it compares: like macOS, where windowed apps are asked and can take as long as they need or cancel. Linux's kernel has no "please quit", only signals; its desktops add a short hold (5 seconds by default) on top
- Before this, shutdown and restart turned the power off at once, without stopping anything

**Claims** (built 5 Dec 2026, for names step 5)

- A program can claim a file: "I'm using this, wait your turn". Only one program at a time holds a claim on a file; another asking is told it's busy, or waits. Since 6 Dec 2026 claims are binding (Paul's choice): while one is held, every other program, admins and the system too, gets `GS_ERR_BUSY` for anything needing U or D on the file (saving over it, renaming, moving, deleting, setting its type); reading and copying still work. A save already under way when the claim is made fails at its end, keeping the old file
- Paul's decisions: a kernel call (not a lock file, and not checking the task list, which can miss two copies started together); a claim belongs to a file, not a free-form name, so only someone who could change the file can make others wait; called "claim", since "lock" already means read-only
- Claiming needs U (update) on the file. A claim belongs to the file itself, by its id, so every spelling of the path is the same claim, and it stays with the file if the holder renames or moves it (until 6 Dec 2026 it was the path as typed). It's freed by `gs_release`, or when the program ends, even if it crashes or is stopped
- The kernel only keeps the claims (`GS_CALL_CLAIM`: try or release, `kernel/core/claim.c`, about 100 lines); waiting is libgs's job (`gs_claim(path, wait)` tries again every 20 ms), so the kernel never blocks here. Up to 64 claims per program (4 until 6 Dec 2026; Paul's choice, question 54); one more gives `GS_ERR_TOO_MANY`. The kernel has room for every program's 64 (32 programs, 2,048 places of 20 bytes, about 40 KB), so one program or user can never use up the places others need. Busy is `GS_ERR_BUSY` (-33). `GS_CLAIM_HOLDER` says which task holds a claim, so `gs_error_about(path, err)` can say "In use by GS Edit" (6 Dec 2026, question 58). Each program also knows which app it is: `gs_task_info.app`, its APP folder's UUID or a plain program's own (question 59)
- `System/nameupdate` is its first user: it claims `System/Names` before updating it

**Hidden files** (built 5 Dec 2026, for names step 6)

- Hidden (the GS/OS "invisible" flag) is its own attribute, apart from the lock (Paul's decision). The flag was already on disk; only `mkvol` could set it
- `gs_set_hidden(path, yes/no)` (`GS_CALL_SET_HIDDEN`, 39) sets it. It needs U on the item, like changing its type, and works on folders and locked files: hiding doesn't change what's in it
- `catalog` and the file dialogs leave hidden items out; `cat -h` shows them (it was `-a` until 7 Dec 2026), and so does Scout's View > Show Hidden Files
- The name lists are its first user: libgs hides a list whenever it saves one that isn't hidden

**The Toolbox** (finished for text in 0.8; full design in `docs/toolbox-spec.md`)

- Quit is the Toolbox's, the same in every program (Paul's choice, 9 Dec 2026): Ctrl-Q in text, the system key and Q on the desktop, at the bottom of each window's first menu (or a File menu of its own). It gives the program the same `TB_EVENT_QUIT` as a logout, marked as the person's. Programs don't add their own; Scout, as the desktop, turns it off with `tb_allow_quit(false)`. GS/Term has it too: the system key and Q quits GS/Term (closing its shells), while Ctrl-Q goes to what runs in it

- One library of managers (Event, Window, Menu, Control, Dialog, TextEdit, Standard File), named after the IIgs Toolbox
- Programs are written once: in text now, real windows in Phase 4. Text quietly leaves out what it can't do
- The Toolbox draws, not the program, through a grid that sends only the cells that changed
- In text: Ctrl-Space opens the menu bar; Shift-arrows select text; the front window fills the screen, with a Window menu; one Toolbox program per shell
- Built so far: the screen grid and the Event Manager (step 1), full-screen windows and switching between them (step 2), and menus (step 3): a menu bar opened with Ctrl-Space, Ctrl-letter shortcuts, ticked and disabled items, and a Window menu added in text when a program has several windows. Try them with `tbdemo`. Step 5 was brought forward: the task menu (Ctrl-T) runs on the Toolbox, with floating windows, tabs, lists, bars and alerts. Its "Stop?" question is a Caution alert
- Step 6, TextEdit, done (5 Dec 2026): an editing area (`tb_new_text`) kept in a gap buffer. Arrows, Home, End, Page Up and Down, Ctrl-arrows by word, Shift to select; undo and redo grouped by word; find, replace all, go to line; cut, copy and paste through the Scrap (per program for now); word wrap, line numbers, read-only, tabs as spaces, auto-indent; UTF-8, with wide characters taking two cells. It can keep the window's info bar showing the line and column. Try it in `tbdemo`'s third window
- On the desktop (built 6 Dec 2026, Phase 4 stage 6): a program launched in the GUI (`open`, the Finder later) gets real windows, drawn with Ink in the look of the designs; one typed at a prompt gets text. Programs never choose. The kernel marks how a program was launched (it has no console), so it can't be faked
- Ctrl-C is no longer reserved in Toolbox programs: only the shell uses it, so programs can have it for Copy
- Step 4, controls and dialogs, done (5 Dec 2026): buttons, check boxes, radio sets (one control holding all the choices) and text fields (a one-line TextEdit area, so selection, undo, cut, copy and paste come free). They first looked like `[ Cancel ]`, `[x] Match case` and `(•) Down`; see "New look" below for how they look now. Tab and Shift-Tab move between them; Space presses, ticks or moves; Return presses the focused button or the default. Dialogs: `tb_new_dialog` makes one, the program adds controls, and `tb_run_dialog` runs it until a button is pressed, returning its number (or -1 for Esc). The dialog keeps its values, so it can be run again. Paul's decisions: text fields reuse TextEdit; a radio set is one control; only buttons end a dialog (the IIgs's ModalDialog, cut down); in a multi-line text area Tab types, so Shift-Tab moves on out of it. A dialog gives its text fields ^Z ^Y ^X ^C ^V ^A itself, since the menus are off while it's up
- Step 7, Standard File, done (5 Dec 2026), and with it version 0.8: `tb_open_file` and `tb_save_file`. Laid out like macOS (Paul's decision): places down the left (Home, Documents, Desktop, Apps, the disk), the folder's contents on the right, folders first, A to Z ignoring case. Moving through the places shows each at once; Return or Right goes into a folder, Left or Backspace goes up; typing a name's first letters jumps to it. Open shows only the types asked for. Save has a "Save as:" field (the name is selected up to its last dot, so typing keeps ".txt"), a New Folder button (Paul's decision), and asks before replacing a file. Each starts in the folder the program last used, or the shell's current folder the first time (Paul's decision). The paths given back are full ones, not `Home/…`
- Standard File reacts to lists as well as buttons through a private hook in the dialog loop, so the public `tb_run_dialog` still returns only for buttons (Paul's decision)
- A list's highlight is now blue only on the list that has the keys, and grey on any other, so you can tell the places from the files
- New look (Paul's decision, 5 Dec 2026): controls are square blocks of colour instead of brackets. Buttons are dark grey blocks; the default button is blue; the control with the keys turns white; text fields are darker blocks. Alerts match. Check boxes and radio buttons are symbols (☑ ☐ ◉ ○), so stacked ones don't join into a bar; the one with the keys has its name in a white block
- Greyed-out controls (built after 0.8): `tb_enable(c, false)`. Darker and dim, skipped by Tab, ignored by keys; a greyed-out default button means Return does nothing
- Disposing (built after 0.8): `tb_dispose_window` frees a window or dialog with all its controls and text; `tb_dispose_control`, `tb_dispose_text` and `tb_dispose_menu` free one thing. "Dispose" is the IIgs Toolbox's word (Paul's decision). A window's menus aren't freed with it, since windows can share a menu bar (Paul's decision). Closing a window still only hides it

**Start-up** (like launchd on macOS or systemd on Linux)

1. The kernel starts one program: `System/init`
2. init starts `System/bootscreen`, the startup screen, first of all (Phase 4; not waited for). The screen comes up empty, the logo fades in, and the chime plays. When the name list is done, init posts the progress to bootscreen's letterbox and the rainbow bar glides on; once it's full and the chime has finished, bootscreen asks the kernel whether this is safe mode (below) and fades to black, or in safe mode leaves a note up
3. init starts `System/nameupdate -full` once, to bring the name list up to date. It ends when done, so it isn't kept running, and init doesn't wait for it
4. Once the startup screen has gone, init starts every program in `System/Startup` (the system's background services, a nod to GS/OS's System.Setup folder), then login, then `System/windowserver` (Phase 4, stage 3): it takes the screen, the keyboard and the pointer. With no screen it ends at once and isn't started again
5. login starts each user's shell. With a screen, login also starts `System/loginwindow`, the login screen, whenever nobody is logged in
6. **Safe mode** (desktop-spec, "Safe mode"): Command-Esc or Ctrl-Option-Esc pressed during start-up. The kernel watches the keys until the window server opens the input or someone asks (`GS_INPUT_SAFE_MODE`; the first asking decides). Then init starts only login: no `System/Startup`, no window server; login shows no login screen, starts no one's own `Startup` items, and the session is text only, on the serial line
7. init restarts anything that stops (except `nameupdate`); a service that fails 5 times in quick succession is given up on

- Built: a `Startup` folder in each user's home, started when they log in (like macOS LaunchAgents)

**On the disk**

- `System/kernel` (SYS), `System/init`, `System/shell`
- `System/Startup/`: start-up items, currently `tidy`
- `System/Commands/`: one program per command, all locked by default, so not even an admin can change or delete one by accident without unlocking it first

**Where a program is** (8 Dec 2026)

- `gs_my_package(path, size)` (libgs, `userland/lib/self.c`) gives a program its own package's full path, wherever it is now. That's the point of APP packages: an app's files live in its package, and it finds them without a hard-coded path (Paul's choice, 8 Dec 2026: option A, "that was the whole point of having the App Package system").
- No kernel change was needed. The kernel already gives a program its task id (`gs_get_user`) and each task's package id (`gs_tasks`, `app`), and an id always opens what it names (`gs_open_id`, `gs_info_open`). A plain program gets its own path.
- Tested in QEMU: `tinker` found `System/Commands/tinker/Libraries`; a copy in `/Apps`, renamed with `addo rename`, still found its own `Libraries`.
- Little Foxcroft still builds its path by hand (`/<drive>/Apps/Games/Little Foxcroft`): it can move to `gs_my_package`.

**Object code file types** (8 Dec 2026)

- **OBJ** (`.o`): object code for linking, an ELF file that isn't a program. **LIB** (`.a`): a library of object code (an ar archive). Both in `disk/file-types.txt`, for the libraries Tinker links programs with. Neither can be run.

**Functions as values in Tinker** (9 Dec 2026)

- A Tinker function value is counted like strings, lists and records (`struct tk_function`: count, shape, code, then the boxes it holds; `tk_rt_shape_function`). Named functions, and arrows that see nothing around them, are kept in the program's read-only data, never freed; an arrow that sees variables is made each time it's met. Made code calls one with its inputs in x0 up and the function value itself in x9 (`TK_FUNCTION_SELF`), which is how an arrow reaches its boxes.
- A variable an arrow sees lives in a counted box (`struct tk_box`), shared by its function and the arrows, so all see it live. A variable that could hold a function can't be seen, so a box can never end up holding an arrow holding the box (Paul's choice A): counting alone frees everything, with no garbage collector.
- C calls a Tinker function one way, `tk_rt_hand(f, values, shapes, count)` in libtinker (9 Dec 2026): `filter`, `map`, `reduce`, `find`, `toSorted` and the rest use it, and handlers (`onClick`) will (docs/tinker-spec.md, slice 3, piece 3). Each value goes with its own reference; a function value knows how many inputs it takes (`inputs` in `struct tk_function`), so the ones it won't take are given up there and never leak. Underneath, `tk_rt_call(f, a, b, c, d)` puts them in x0 to x3 and the function in x9.
- **none is 0** (Tinker slice 4, 9 Dec 2026): a value that may be none is kept as its other type is, so a string, list, record, function or error that's none is a 0 pointer, and `x == none` is one compare. An int, float or bool that may be none is kept in a counted box (`struct tk_box`, the same as an arrow's shared variable), so 0 means none for them too. An error is its words underneath (a counted string).
- **C borrows what it's handed** (9 Dec 2026, milestone 2): a function made in C may be handed any value, a function included; counted ones are given up by the caller after the call, and C keeps its own reference to anything it holds on to (`onClick` keeps its handler).
- **Types made in C** (9 Dec 2026): `export type Window;` in a Tinkle file is a thing C made, which Tinker passes around and never looks inside (`T_HANDLE`). Since milestone 3 step 4 it's counted as strings are (`struct tk_handle`): when nothing holds it, its library's `give_up` frees it (a picture), or does nothing (a window, which the Toolbox keeps while it's shown); the Toolbox's windows and controls (every control) and menus are the first; Ink's canvas is another, lent to a window's `onPaint` handler and live only while it paints, so drawing at any other time stops rather than touching dots that are gone (9 Dec 2026, milestone 3); a menu item is Tinker's own small record, as the Toolbox knows an item by its menu and number. Their handlers are handed the new value (`onCheck`, `onChoose`, `onEdit`, as `onResize` is handed its size), and every handler is kept and called one way (9 Dec 2026, milestone 2 step 3).
- **Windows placed in points** (9 Dec 2026, toolbox-spec): `tb_new_window_at` and the `_at` calls, desktop only, with no flag: a separate call says what it does. A window is all points or all cells, never mixed. Underneath, every window's surface is measured in the Toolbox's own points, so cell windows and points windows share one path to the window server. Every control has an `_at` call (all eleven, 9 Dec 2026); inside its box a control's lines and letters sit on the Toolbox's cells, counted from its own origin, so both kinds of window paint and find controls with the same code.
- **A choice of types made in C** (9 Dec 2026): `Button | Label` is a pointer C made underneath, as each is, so one `moveAt` takes either; the same rule that makes a choice of texts a string.
- **Programs that stop** (9 Dec 2026, system-log-spec): a crash, or `gs_give_up(reason)`, is one path in the kernel: a `!!` line and a kept report. logkeeper saves it as a Crash Log; login starts `System/stopnote` to name it in a Stop alert when it was opened on the desktop, with Show Report for admins.
- **No memory left always stops** (9 Dec 2026, milestone 3): a library running out of memory (Ink, GS/OS calls) stops the Tinker program as its own running out does, never coming back as an error it could pass over: Ink gives one reason for it (`ink_out_of_memory`), and GS/OS errors become values through `tk_rt_gs_error`, which stops on `GS_ERR_NO_MEMORY`.
- **Colours are `0xAARRGGBB` everywhere** (9 Dec 2026, Paul's choice): Tinker's Ink calls take a colour as C's `ink_colour` is, AA saying how solid, so a see-through colour needs nothing more. One way to move a control: `tb_move_text_at` is gone, a text area moves with `tb_move_at(tb_text_control(t), ...)`. Foundry (GPU drawing) will come to Tinker as its own library matching C's GPU painter, with `onPaint` as the painter when there's no GPU (Paul's choice).
- **Paths in Tinker are Ink's** (10 Dec 2026, Paul's choice): the same calls, and a line is a path drawn with `stroke`, with its ends and corners given each time; Tinker's own `line` call went. Ink's paths now remember running out of memory (`ink_path_out_of_memory`), so Tinker can stop rather than draw part of a shape. Ink's canvas does the same for drawing (`ink_canvas`'s `out_of_memory`), so running out of memory anywhere in Ink stops a Tinker program. A gradient is a Tinker record with C's `ink_gradient` fields (10 Dec 2026, Paul's choice), the first record handed to C, which reads its fields in the order of their names. A Toolbox flag is a `bool` in Tinker, one call each (a text area's `setWordWrap` and the rest, 10 Dec 2026), as Tinker has no `|` for numbers. One meaning of a point everywhere (10 Dec 2026, Paul's choice): the GPU's Ink canvas has Text Size as the window's does, and programs count dots per point with `ink_dots` and size windows from `tb_screen_size`. Tinker's calls into C take any number of values, past the registers on the stack as C does (10 Dec 2026).
- **Sprites in Tinker** (10 Dec 2026, Foundry step 2, docs/tinker-spec.md step 11): `/Libraries/Foundry`. A sprite is drawn once, when made, at its window's dots per point (`tb_window_dots`, new in the Toolbox), and holds no function, so it can't hold the arrow that holds it. `drawSprite` draws it from a Foundry sheet on the GPU's canvas and with Ink's new `ink_draw_dots_turned` anywhere else, so `onPaint` and `onGpuPaint` give the same picture. Foundry can now let one kept picture go (`foundry_drop_kept`): a sheet counts its pictures and is used again once all have gone; room is cleared as it's handed out. Claude's choices, for Paul to check. A stray draw from Ink's word sheet on the GPU under a 300,000-sprite frame turned out to be virgl's own bug (an upload loses a texture binding it thinks it still has; virglrenderer issue 526), not Foundry's.
- **Layers in Tinker** (10 Dec 2026, Foundry step 3, docs/tinker-spec.md step 12): in `/Libraries/Toolbox`, as C has them. Two kinds, C's: redrawn and kept, and every kept layer is the Toolbox's scrolling layer, so it can scroll. One call draws one, saying everything (the view, the layer's point at its top left, opacity), and hands a function each part to draw; Ink's changed area says what was drawn, so there's no call for it. On a canvas the GPU doesn't draw, the layer is drawn whole on a block of its own and laid down, so both painters show the same picture. A layer the GPU can't have dots for stops with out of memory (drawing it with Ink instead hid a leak). C now hands a Tinker function up to 7 values. The Toolbox: a layer made during a frame can be drawn in it, a scrolling layer's parts come clear, and `tb_scroll_layer` says whether the layer has dots. Claude's choices, for Paul to check.
- **3D in Tinker** (10 Dec 2026, Foundry step 4, docs/tinker-spec.md step 13): in `/Libraries/Foundry`. A mesh is made from a list of `Corner` records and kept, and sent to the GPU the first time it's drawn; Foundry can now let one mesh go (`foundry_drop_mesh`: a pool counts its meshes). One call, `draw3d`, draws a scene with everything said (view, camera, light, lamps) and hands a function the scene; the depth picture is Tinker's own, one per window. Angles in degrees, colours `0xAARRGGBB`. Only on the GPU. Claude's choices, for Paul to check.
- **Pictures keep time with the song, not the frames** (11 Dec 2026, for Little Code Person's promo film): Music Shop writes each program's song position, as heard, into a share the program gave it (`SOUND_SONG_CLOCK`, `gs_song_beat`, Tinker's `songBeat`), so a film follows the music however fast or slow it draws. Its shots start at the song's own sections and sung lines, found by name, never at hard-coded times. music-shop-spec, "The song's clock". Claude's, for Paul to check.
- **Little Code Person is drawn one way** (11 Dec 2026): one Tinker project, its parts in `source/` (him, cast, room, music, film, title, game), so the title, the game and the film all draw him, his friends and his room with the same files. Tinkle files hold no variables, so what changes lives in records `main` keeps and hands on, as the game template's ball does. `him/him` has every view and move; `cast/cast` the cast and Scout as their designs' own SVG, read with Ink's new `pictureOf`. code-person-spec, "The promo film". Claude's, for Paul to check.
- **One way to stop** (9 Dec 2026): `tk_rt_stopped` gives the screen back first if something has it (`tk_rt_before_stop`: the Toolbox, while a Tinker program's windows are open), so a stop is always seen, then logs and exits.
- **Every Tinker program is linked with the same libraries** (`tinker/libraries.h`: crt0, libtinker, libtb, libink, libfoundry, libgs, all in `tinker`'s package); the linker keeps only what a program reaches, so text programs carry none of the Toolbox.
- **Two results from C** come back in x0 and x1, the ARM64 C rule for a 16-byte struct (`struct tk_two`), exactly as a Tinker function gives back two, so `readFile(...)` and `int("42")` are ordinary calls.

**SynSu** (9 Dec 2026, Paul's idea, not built yet): a Tinkle file a program chooses to import to bring back old JavaScript ways Tinker leaves out, so the language itself stays one way. Functions only, plus a way for a Tinkle file to add methods (`names.forEach(...)`); no syntax changes or macros (docs/tinker-spec.md, "SynSu").

**Tinker file types** (8 Dec 2026)

- **TNKR** (`.tnkr`): a Tinker program. **TNKL** (`.tnkl`): a Tinker library, a "Tinkle file" (Paul's name), added to `disk/file-types.txt` with step 3. Both plain text. The ending is only for files made on other computers; `mkvol add` and the kernel type them from it (docs/tinker-spec.md, "File types").
- `tinker FILE` goes by the type, never the name: TNKL is read as a library (only imports, functions, types and consts), TNKR as a program, and anything else is refused.
- `tinker FILE` builds a program into `Home/Apps/NAME`, an APP package made with `gs_make_package`, so typing its name runs it (step 5, Paul's choice).
- Imports are found the same way (step 4): `import { hurt } from "Player";` looks for a file called `Player` in the importing file's folder, then `Home/Libraries`, then `/Libraries` on the startup drive, and it must be TNKL. Tinker's built-in functions are declared in `System/Commands/tinker/Libraries/Tinker`, inside the command's own package. `/Libraries/Maths` (slice 2) is the first Tinkle file shipped for everyone: maths is imported, not built in, so programs stay tight (Paul's choice). A Tinkle file's functions made in C may take `printable` inputs (a string, int, float or bool, handed over as text), as `print` does.
- **A name is found in the importing file's folder first** (11 Dec 2026), so a program called `Clock` beside its source can't import the `Clock` library: it finds itself and says it's a program, not a Tinkle file. And `tinker Home` is refused in your own folder, which is `Home`. Little Code Person's game is called `Game` for that reason, and the Clock test program `Dates`. *Not changed:* the order is right; a clearer message could name the clash.

**Time zones** (11 Dec 2026, Paul's choice: UK time first, more zones later)

- **The clock stays in UTC** (`gs_time`, seconds since 1970); where the computer is decides the time people see. libgs works it out (`userland/include/timezone.h`, `userland/lib/timezone.c`): `gs_local_time(secs, &l)` gives the date and time, the day of the week, the offset in minutes, summer time or not, and the zone's names (`London`, `Europe/London`, `GMT` or `BST`).
- **Zones are data, not code** (*Claude's, for Paul to check*): JSON files in `System/Time Zones` (from `disk/timezones/*.json`, by their "name"), as keyboard layouts are, so admins can add more. Each has its standard offset and, if it has one, its summer time: when it starts and ends as "the last Sunday of March at 01:00 UTC", the way the rules are written in law. A rule by the wall clock ("local", as the US has it) and a summer that crosses New Year are handled too, though only London is on the disk.
- **The setting:** `time zone = London` in `System/Settings/System Settings.ini`; with none, London (`GS_TIME_ZONE_DEFAULT`, as `GS_KEYBOARD_DEFAULT` is for keyboards). A zone that can't be read counts as UTC and says so. Read once, then again at most once a minute, so a long-running program (the window server) sees a change. *Not built yet:* a way to choose it (System Settings, setup, a command).
- **What uses it:** the menu bar's clock (window server), the login screen's clock, "Last login", `catalog`'s dates, C's `localtime`, and Tinker's `Clock`. *Still in UTC:* the Toolbox's app info, Scout's dates, GS BASIC's `TIME$`, the Log Viewer and the system log (logs may well want to stay UTC), smb and names.
- **Tested:** on Linux under the address checker, against the Mac's own time zone database: every half hour from 2000 to 2050, London, no differences. In QEMU: the Clock test (`tinker/tests/run/clock.tnkr`) has 10 known dates right, among them the clocks going forward and back in 2026.

## Build plan

GS/OS 64 is built in small steps, each ending in something you can see working in QEMU. Phases 1, 2 and 3 are done (version 0.7), and the Toolbox (version 0.8). Early on, QEMU loads the kernel directly; our own boot loader takes over once the filesystem exists.

**Phase 1: Foundations**

1. Set up the Mac: install QEMU and an ARM C compiler, one command to build and run
2. Hello: the kernel prints "GS/OS 64" in the terminal
3. Heartbeat: a hardware timer ticks and interrupts the kernel
4. Memory: the kernel hands out and tracks memory safely
5. Multitasking: two tasks take turns, switched by the timer

**Phase 2: Disks and files**

6. Disk driver: read and write QEMU's virtual disk
7. A Mac tool to make GS/OS 64 disk images
8. Filesystem: read and write our own volume format, with types and resource forks
9. Boot loader: our own loader finds the kernel on the disk and starts it

**Phase 3: The CLI system**

10. Programs: separate BIN files loaded from disk, run safely apart from the kernel
11. Shell: the coloured prompt, `prefix` and `home`, running programs
12. First commands: `cat`, `type`, `create`, `delete`, `rename`, `copy`, `move`
13. Users: first-time setup for the admin, CLI login, access groups, permissions
14. Task menu and Activity view in text mode
15. Several shells, each on its own console, with a Shells tab in the task menu

**Phase 4: The desktop**

Planning started 5 Dec 2026: see `docs/desktop-spec.md`. Paul's decisions so far: virtio-gpu in 2D, with the screen interface built around layers, a hardware pointer and changed areas (3D parked); every start shows the same graphical startup screen and chime, then the login, then CLI or Desktop by the user's mode; text login stays on the serial line (and later SSH). The steps below all still happen, in a new order (startup screen, font, chime, input, graphical login, CLI on screen, then windows onwards). Stage 1, piece 1 done (5 Dec 2026): the virtio-gpu driver, the screen call, and `System/bootscreen` filling the screen with our dark grey; `make run` opens a QEMU window, `make run-text` has no screen. Piece 2 done (5 Dec 2026): Ink, decimals for programs, and the badge and empty bar on the startup screen. Our font made (5 Dec 2026), ready for piece 4: Ada.64 and Ada.64 Mono, standard TrueType built with `make fonts` from `fonts/ada64`; "GS/OS 64" is now 26 points (twice 13, so one dot grid is sharp at both). Pieces 3 and 4 done (5 Dec 2026): letterboxes (messages between programs), the bar filling with real progress in six fixed bands, the fade, the font checker with stb_truetype, and "GS/OS 64" in Ada.64. Stage 1 is complete. Stage 2 done (5 Dec 2026): the boot chime ("Swell", a WAV built on the Mac), the virtio-sound driver and a sound call, and the startup screen animated (fade in, gliding bar). Stage 3 done (5 Dec 2026): the keyboard and the pointer (virtio-input, a tablet in QEMU), USB key numbers, JSON keyboard layouts, and the start of the window server, which shows the pointer and lends the screen to GS/Term. Stage 4 done (5 Dec 2026): the graphical login, `System/loginwindow`, borrowing the screen from the window server; Shut Down and Restart in the badge menu. Stage 6 (windows) started 6 Dec 2026: Paul's choices are shares (the program makes a window's memory and gives it to the window server), two pictures per window, new pictures at the exact size on resizing, live resizing; piece 1, shares, done; piece 2, the window server stacking windows on an empty desktop (Desktop mode), done. Piece 3 (the Toolbox in real windows): steps 1 and 2 done, the frame as designed, the speed work (hvf, GICv3), and step 3 (6 Dec 2026): menus in the desktop's bar, drawn by the window server from a description each program's Toolbox sends (badge, then the front window's menus, no program name; greyed while a dialog is up; the Window menu kept; shortcuts shown as the tiny badge and the letter). Step 4 (resizing) designed (questions 37 to 51) and built in three bits (6 Dec 2026): the window server's resize grip, live resizing snapped to each program's steps and limits, the old picture pinned while the program catches up; Toolbox windows resizing; and the IIgs zoom (zoom box, the Window menu's Zoom with the system key and M, `tb_set_zoom_size`, sizes kept in `Windows.ini`).

16. Graphics: draw to the screen, our font, the startup screen
17. Mouse and keyboard input
18. Windows: title bars, auto-hide, scroll bars
19. Scout, menus, Bin and disk icons (done 7 Dec 2026, desktop stage 7: see `docs/desktop-spec.md`, "Stage 7: what's left")
20. Desktop login, Control Panel, Task Manager, alerts
21. Sound: the boot chime and alert beep
22. Packages: APP folders with `package.info`

**Phase 5: Real hardware**

23. Pi 400 hardware layer: serial, timer, SD card, screen
24. Boot from an SD card on the Pi 400
25. USB, for the Pi 400's built-in keyboard

**Networking** (8 Dec 2026, `docs/network-spec.md`)

Paul's choices: TCP/IP in a system program (netserver), not the kernel, the Minix and QNX way; borrow proven code (lwIP, libsmb2) and give programs the standard sockets calls; shares are SMB.

26. The network card (virtio-net) and the kernel's raw-frame gate, `GS_CALL_NET` (done)
27. netserver with lwIP: IPv4 (DHCP), IPv6 (SLAAC, DHCPv6), DNS (done)
28. Sockets in libgs, through netserver; `netinfo`, `ping`, `fetch` (done)
29. Network shares (SMB, libsmb2) in Scout and an `smb` command (built 8 Dec 2026; the `smb` command tested against a Mac server the same day, Scout not yet). A Network icon on the desktop finds servers by Bonjour (mdns.h, borrowed), with File > Connect to Server for the rest (8 Dec 2026)
30. Later: Network settings panel, the Pi 400's Ethernet, SSH, TLS

## Still to design

- [ ] Startup screen and boot chime
- [x] Login screen and user accounts
- [ ] CLI task menu layout
- [ ] System menu under the badge
- [ ] Control panel
- [ ] Dialog boxes and alerts
- [ ] Filesystem: file types and disk layout
