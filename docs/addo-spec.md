# addo: admin only when asked

Designed 7 Dec 2026. Status: steps 1 to 4 built 7 Dec 2026 (the CLI), and the desktop box with Scout's host drive. Reopening an app as admin is built (Log Viewer uses it); its icon in the box and the padlock are still to do.

## Why

Today an admin can do everything, all the time. So every program an admin
runs can do everything too, including a virus. Mac and Linux fix this by
making admins ordinary people until they type their password for one task.

## Paul's choices

1. **Mac style.** There is no separate root account. Admins log in as
   ordinary people. A task that needs admin asks for a password, then runs
   as admin.
2. **One task only.** Only the program that was approved gets admin power.
   The next one asks again. There is no "5 minutes free" like sudo.
3. **The command is `addo`** ("admin do"), e.g. `addo user add sam`.
   Plain `addo`, with no command, opens an admin shell until you type
   `exit` (the shell is a system program, so it can't be run by name).
4. **On the desktop, the app reopens as admin.** A password box drawn by the
   system appears. Then the app quits and opens again with admin power.

## How it works

### Being in the admin group is not enough

- A program counts as an admin only if it is in the admin group **and** it
  has "admin on".
- Login never turns admin on. An admin's shell, desktop and apps start as an
  ordinary person's.
- Programs started by an admin task get admin on too. This means `addo exec
  setup-script` works, and so does a shell started with `addo gsterm`.
- The system itself is unchanged: it can still do everything.

### Kernel change (the only one)

- `struct process` gets one flag: `admin_on`. `process_who(p)` gives a
  running program's `GS_WHO_` bits with it applied.
- `is_admin(p)` and `who_bits` give `GS_WHO_ADMIN` only when `admin_on` is
  set (or the process is the system).
- `GS_CALL_SPAWN_AS` (system only already) can set `admin_on` through a new
  flag in `struct gs_identity` (`GS_IDENTITY_ADMIN`). No other call can.
  With it, the new program keeps its parent's current folder and console,
  so the command carries on where it was asked for.
- A child gets its parent's `admin_on`, "run as owner" programs too. So a
  run-as-owner program an admin owns is not admin when someone else runs
  it.
- `gs_user_info.who` and `gs_task_info.who` have `GS_WHO_ADMIN` only with
  admin on, and the new `GS_WHO_CAN_ADMIN` for anyone in the admin group,
  so apps know when to offer the password box. `gs_user_info.real_who`
  says admin is on even in a run-as-owner program (which acts as the
  system), so `password` can tell.

There are no new system calls.

### `addo`, the command

- `System/Commands/addo` is owned by the system and runs as owner, like
  `password` (`userland/commands/addo.c`).
- `addo <command> [args]` asks for the password of the person who really
  started it (`real_uid`), checks it the same way `System/login` does, and
  then starts the command with admin on using `GS_CALL_SPAWN_AS`. It waits
  for the command to finish and passes back its result.
- If that person is not an admin, it asks for an admin's name and password
  instead, the way a Mac does.
- The password is never shown, kept or passed on. It's checked with
  `account_check_password` in libgs, the same as `login`.
- Each wrong try waits 2 seconds. After 3 it says so and stops.
- It finds the command the way the shell does (the name lists, then the
  current folder). If that isn't in `System/Commands`, it says the full
  path before asking, so a changed name list can't slip something in
  unseen.
- Run from something with admin on already, it doesn't ask again.
- A script (`exec`) can't type a password. `addo` inside a script asks on the
  console, or fails if there is none.

### The desktop password box (built 7 Dec 2026)

- On the desktop, `addo` asks in a Toolbox dialog of its own: the reason,
  "Type your password to allow it.", the person's name and a password
  field (`tb_new_password_field`, new: letters show as dots and can't be
  cut or copied), Cancel and OK. Someone who isn't an admin gets a name
  field too. A wrong password says "That's not right." in red; 3 and it
  stops.
- `addo --reason "<text>" <command> ...` gives the reason; it's shown in
  the CLI too.

### Scout and the host drive (Paul's choice: ask each time)

Scout is the desktop, so reopening it as admin would make the whole
desktop admin. Instead only the host part gets admin:

- The host drive needs admin. When Scout's Local
  Host says "not allowed", Scout runs `addo --reason "Scout wants to open
  the host computer." exchange allow <its task>` and waits.
- `exchange allow <task>` (needs admin on) tells GS/Bridge to let that one
  task use the host's files until it ends, without admin on. Task ids are
  never used again, so it can't pass to another program. (12 Dec 2026:
  GS/Bridge keeps this list now, not the kernel; the kernel's
  `GS_EXCHANGE_ALLOW` is gone. docs/bridge-spec.md.)
- Programs learn their own task id from `gs_user_info.task` (new).
- After OK, Scout tries again. After Cancel, nothing happens.

### Reopening an app as admin (partly built 7 Dec 2026)

Built: `gs_reopen_as_admin(reason)` in libgs runs `addo --reason <reason>
<app> <args>` (no `--reopen` was needed: addo already starts the command
on the desktop with admin on). The app quits straight away; on OK addo
opens it again. Log Viewer uses it on the desktop (in a shell it still
says `addo log`). Still to do: the app's icon in the box, and the padlock.

- An app calls one libgs function, `gs_reopen_as_admin(reason)`. This runs
  `addo --reopen <app> <args>` with the app's own path and arguments.
- `addo` sees that it was started from the desktop and shows the box: the
  app's icon, the reason ("Scout wants to install Ratbags in Apps"), the
  person's name and a password field, and Cancel and OK.
- The box is drawn by `addo`, a system program, so an app cannot fake it or
  read what is typed. While it is open, keys go only to the box.
- On OK the app quits and opens again with admin on. On Cancel nothing
  happens and the app keeps running as before.
- An app running as admin shows a small padlock in its title bar, so you can
  always tell.

### Where it shows

- **The admin prompt (Paul's choice).** In a shell with admin on, the prompt
  and the cursor turn gold, and a little admin icon sits just before the
  `]`, e.g. `Home [icon]]`, with `Home` and `]` in gold:
  - The icon is `System/Icons/Admin`, an SVG we draw ourselves. The shell
    sends it with GS/Term's icon code (`ESC ] 6464 ; icon ; App ; <path>
    ST`), which draws it in the next two letters' space.
  - Gold is used instead of the person's own colour, for the whole prompt.
    The grey shell number (`2 Home ]`) stays grey.
  - The cursor stays our own: the cursor drawn in our Ada.64 font
    (U+F814), flashing twice a second. Only its colour changes, to gold.
    GS/Term learns the usual code to set the cursor colour
    (`ESC ] 12 ; <colour> ST`) and the code to put it back (`ESC ] 112
    ST`). The shell turns it gold at the prompt and puts it back before it
    runs a command, so programs started from an admin shell don't get a gold
    cursor.
  - On the plain text screen and over serial, which can't draw SVGs, the
    prompt is still gold, with two spaces where the icon would be.
- `tasks` says `admin`, in gold, for programs running with admin on.
  (The task menu could do the same later.)

## What changes for existing commands

Anything that checks `is_admin` now needs `addo` for an admin: `user add`,
`owner`, `access` on other people's files, installing into `/Apps`, System
Settings changes. In the CLI, for an admin without admin on,
`gs_error_text(GS_ERR_DENIED)` says "Not allowed (try addo)", and `user`
and `password` say to put `addo` in front.

## Build steps

1. Done: kernel `admin_on`, the identity flag, `process_who`, the info
   structs.
2. Done: the password check was already shared in `accounts.c`.
3. Done: `addo`, and the "try `addo`" hints.
4. Done: the gold prompt and admin icon (`System/Icons/Admin`, from
   `disk/icons/admin.svg`), GS/Term's cursor colour codes, and `tasks`.
5. The desktop box and `gs_reopen_as_admin`, plus the padlock.
6. Update `design-notes.md` (the line about "no second password prompt").
