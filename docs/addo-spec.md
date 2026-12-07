# addo: admin only when asked

Designed 7 Dec 2026. Status: designed, not built.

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

- `struct process` gets one flag: `admin_on`.
- `is_admin(p)` and `who_bits` give `GS_WHO_ADMIN` only when `admin_on` is
  set (or the process is the system).
- `GS_CALL_SPAWN_AS` (system only already) can set `admin_on` through a new
  flag in `struct gs_identity`. No other call can.
- A child gets its parent's `admin_on`. A "run as owner" program gets it only
  if the program's owner is the system or its parent had it.
- `gs_user_info` and `gs_task_info` say whether admin is on, and whether
  this person *could* turn it on (in the admin group). That way apps know
  when to offer the password box.

There are no new system calls.

### `addo`, the command

- `System/Commands/addo` is owned by the system and runs as owner, like
  `password`. Only the system can change it (a claim).
- `addo <command> [args]` asks for the password of the person who really
  started it (`real_uid`), checks it the same way `System/login` does, and
  then starts the command with admin on using `GS_CALL_SPAWN_AS`. It waits
  for the command to finish and passes back its result.
- If that person is not an admin, it asks for an admin's name and password
  instead, the way a Mac does.
- The password is never shown, kept or passed on. The hash code moves into
  libgs (`accounts.c`), so `login` and `addo` share one copy.
- After 3 wrong tries it says so and stops. The next `addo` waits 5 seconds
  before asking.
- A script (`exec`) can't type a password. `addo` inside a script asks on the
  console, or fails if there is none.

### The desktop password box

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
    prompt is still gold, but with no icon.
- `tasks` and the task list mark admin tasks with `admin`.
- `who` shows "admin on" next to admin tasks.

## What changes for existing commands

Anything that checks `is_admin` now needs `addo` for an admin: `user add`,
`owner`, `access` on other people's files, installing into `/Apps`, System
Settings changes. Each one's "not allowed" message should say "try `addo`"
when the person is an admin.

## Build steps

1. Kernel: `admin_on`, the identity flag, `is_admin` / `who_bits`, the info
   structs.
2. libgs: move the password check out of `login` into `accounts.c`.
3. `addo` the command, with the "try `addo`" hint in the shell.
4. The gold prompt and admin icon (`System/Icons/Admin`), GS/Term's
   cursor colour codes, and the `tasks` and `who` marks.
5. The desktop box and `gs_reopen_as_admin`, plus the padlock.
6. Update `design-notes.md` (the line about "no second password prompt").
