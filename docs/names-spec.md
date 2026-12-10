# GS/OS 64 Names: specification

5 Dec 2026 · Draft 1: Paul's decisions made; build steps 1 to 9 done

This is how GS/OS 64 keeps the names of commands and apps, and their short names (aliases), from clashing. It started with GS/Edit: it should run as `gsedit` as well as `"GS Edit"`, but nothing stopped two apps claiming the same name.

## The rules

1. **Every command and app is a package.** Commands become APP packages too, so there's one kind of runnable thing.
2. **A package says its own names.** Its hidden `package.info` lists its name, its aliases and a unique id. Nothing is guessed.
3. **No installer.** Drop a package into `System/Commands`, `/Apps` or `Home/Apps` and it just works. Delete it and it's gone.
4. **Priority decides clashes.** `System/Commands` always wins, then `/Apps`, then `Home/Apps`. Within one folder, the package seen first keeps the name.
5. **The packages are the truth.** The name lists are built from them and can always be rebuilt.
6. **Light on the disk.** Nothing watches the disk. The lists are checked only when needed, by reading a few folder dates.
7. **Kept out of the kernel.** The kernel-side changes are a few lines in the filesystem so a folder's date changes when its contents do, one small call, a claim, so only one update runs at a time (Paul's choice in step 5), and one to hide a file (step 6). No disk format change.

## Packages

Every command and app is an APP package: a folder holding the program and a hidden `package.info`.

- `System/Commands`: the commands.
- `System/Utilities`: the system's own apps: Scout, System Settings and Defrag (Paul's choice, 6 Dec 2026). Like commands, they always keep their names. Since 7 Dec 2026 the tools (System Settings, Defrag) are in its `Control Panel` folder, which the name lists read as part of `System/Utilities` (that folder only; desktop-spec, question 99).
- `/Apps`: apps for everyone, installed by admins.
- `Home/Apps`: your own apps.

```
System/Commands/
    catalog           (APP)
        package.info  hidden
        catalog       the program (BIN), locked
System/Utilities/
    Scout             (APP)
        package.info  hidden
        Icon          hidden, the app's icon (SVG)
        scout         the program (BIN)
/Apps/
    GS Edit           (APP)
        package.info  hidden
        Icon          hidden, the app's icon (SVG)
        gsedit        the program (BIN)
```

### Icon

Every app should carry its own icon inside its package, so deleting the app takes its icon with it. Designed 6 Dec 2026; not built yet.

**Where the system looks**

- The icon is a file called `Icon`, with that exact spelling, at the top of the package (`/Apps/GS Edit/Icon`). It has the type SVG and is hidden, like `package.info`.
- Its name is fixed, so `package.info` has no `icon` line. Nothing has to be kept in step.
- If the package has no `Icon`, or the system can't use it, the standard app icon `System/Icons/App` is shown instead. A bad icon never stops an app from being listed or run.

**Format**

- SVG, using only the part that Ink's reader takes (`userland/ink/svg.c`): rect, circle, ellipse, line, polyline, polygon, path, g, clipPath. Flat colours, opacity, strokes and transforms are allowed.
- Gradients, patterns, filters, masks, dashes, text, images, the even-odd fill rule and `<style>` sheets are not allowed. Ink refuses a file that uses any of them.
- Use a square `viewBox="0 0 64 64"`. Keep the drawing inside 4 to 60, so icons line up with each other.
- At most 64 KB. Give it a `<title>` with the app's name.
- It must still be clear at 16 dots, the size used in the List view and the system menu. Use a few bold shapes, and no fine lines under 2 units.
- **House style:** a characterful retro object (a typewriter, a beige computer, a mixing desk), lit from the top left (light top, mid face, dark side) and led by one of the six rainbow colours. Documents follow the same idea: each type its own object. Round shapes are for people's pictures, so apps don't use them. Scout's icon is the system badge with a smiling face. The icons are in `disk/icons/`, made by `tools/icons.py`; the preview page is the GS/OS 64 icons artifact.

**Who reads it**

- The kernel doesn't read it, so it needs no new kernel call. Only programs read it: Scout, the system menu's Running list, the Task Manager and System Settings > Apps.
- One shared libgs call finds it, so every program shows the same icon: `gs_app_icon(package, path, size)` in `icons.h` (built 6 Dec 2026). It gives the package's `Icon` if it's an SVG file of 64 KB or less, otherwise `System/Icons/App`. The program then loads it with Ink; if Ink refuses it, the program shows `System/Icons/App` instead.
- `gs_standard_icon(name, path, size)` gives a standard icon's full path, such as `Folder System`.
- `gs_item_icon(folder, item, path, size, &fallback)` gives the icon for anything in a folder, by the lookup order in `scout-spec.md`, and the standard icon to show if Ink can't read it. Scout and `cat` both use it (6 Dec 2026).
- **Icons in GS/Term (Paul's idea, 6 Dec 2026):** `cat` and `cat -v` send `ESC ] 6464 ; icon ; <fallback> ; <path> ST` before each row's two leading spaces, and GS/Term draws the icon in those two cells. The serial line skips the code and shows the spaces, so nothing changes there. GS/Term runs as the system, so it draws only icon files (`gs_is_icon_path`: in `System/Icons`, or a package's `Icon`; full paths with no `.` or `..`), of type SVG and 64 KB at most. It keeps up to 64 icons, by path and modified date.
- The file is treated as untrusted. Ink's reader limits its size, how deeply it nests and its numbers, and anything outside those limits is refused.
- A program may keep icons it has already read, keyed by the package's path and the date its `Icon` was last changed.
- Only someone with U on the package can change its icon. For `/Apps`, that is the admin who installed it.

**Standard icons** (`System/Icons`, all SVG, same format)

| Name | Used for |
| --- | --- |
| `App` | An app with no icon of its own |
| `Folder`, `Folder System`, `Folder Apps`, `Folder Documents`, `Folder Games`, `Folder Music`, `Folder Pictures`, `Folder Home`, `Folder Desktop`, `Folder Startup`, `Folder Settings`, `Folder Commands`, `Folder Common` | Folders |
| `Drive SSD`, `Drive NVMe`, `Drive HDD`, `Drive SD`, `Drive USB`, `Disk Image` | Drives on the desktop, chosen by the kind of drive. One the system can't tell uses `Drive SSD` |
| `Network`, `Server` | The Network icon on the desktop, and a file server in the Network window (8 Dec 2026) |
| `Drive Linux`, `Drive Pi`, `Drive Windows`, `Drive Mac` | Local drives from another computer's system, for mounting them. Our own drawings (a penguin, a raspberry, a window, the ⌘ key), not the real logos |
| `Bin`, `Bin Full` | The Bin |
| `Document Text`, `Document Picture`, `Document Sound` | Files, by the kind of type: text/, image/ or audio/ in its MIME type (`System/File Types`) |
| `Document BAS`, `Document INI`, and `Document <TYPE>` for any other type that needs its own | One type |
| `Document` | Any other file |

A file's icon is looked for in this order: `Document <TYPE>`, then the kind from its MIME type, then `Document`. The list of standard icons and their files is `disk/icons/standard.txt`.

**Building packages**

- `mkvol icon <image> <package> <SVG file>` adds or replaces the package's `Icon`. It sets the SVG type, hides it, and refuses a file over 64 KB or one with no `<svg` in it. Built 6 Dec 2026.
- The Makefile gives each app its icon after making the packages, and puts the standard icons in `System/Icons`.

**Not yet**

- Icons for the documents an app makes, such as GS Edit's own file icon.
- Folder colours chosen by the person. The folder icons have their colour drawn in, so changing it needs either a recolour step in Ink or folders drawn in code. This is still to be decided.

### package.info

It uses the settings standard (`name = value` lines, see `docs/editor-spec.md`), read with libgs `settings.c`.

```
# GS/Edit
binary = gsedit
name = GS Edit
aliases = gsedit
id = 7f3a9c21e4b05d88
maker = Paul Wilson
```

| Line | Meaning |
| --- | --- |
| `binary` | The program inside the package to run. Required |
| `name` | The app's full name, normally the folder's name |
| `aliases` | Short names, separated by spaces or commas. Optional |
| `id` | A random 16-digit hex number, made once when the package is first built. It never changes, even in new versions |
| `maker` | Who made it, for people to read. Optional |
| `description` | One line saying what it does, shown by `help`. Optional (built in step 6) |
| `copyright`, `licence N name`, `licence N file` | About the app, see below. Optional |

### About the app: description, copyright and licences (Paul, 9 Dec 2026)

An app can say what it is, who owns it and what licences its code comes under. Get Info shows all of it, and so does **About <App Name>** in the badge menu while that app is in front.

```
# Beagle
binary = browser
name = Beagle
description = Read web pages and follow links
copyright = Copyright © 2026 Nibble.
licence 1 name = GS/OS 64 (PolyForm Noncommercial 1.0.0)
licence 1 file = Licences/Licence 1.txt
licence 2 name = NetSurf (GPL 2)
licence 2 file = Licences/Licence 2.txt
licence 3 name = curl (MIT/X)
licence 3 file = Licences/Licence 3.txt
```

| Line | Meaning |
| --- | --- |
| `description` | What the app does. The same line `help` and Scout already use. Optional |
| `copyright` | The copyright line, shown as written. Optional |
| `licence N name` | A licence's name, as people should see it. N counts from 1 |
| `licence N file` | Its full text: a text file inside the package, path from the package's top |

- An app can have as many licences as it needs: one for its own code, one for each library it uses. They're shown in number order. A gap ends the list (1, 2, 4 shows 1 and 2).
- The licence files are plain text (TXT), kept in the package, normally in a hidden `Licences` folder. So they can always be read, with no network.
- A `licence N name` with no file is shown as a name only. A file with no name is skipped.
- Up to 16 licences (`GS_APP_LICENCES_MAX`).
- `mkvol licence DISK "Apps/Beagle" N "name" path/on/mac.txt` copies a licence file in as `Licences/Licence N.txt` (many are called COPYING on the Mac, so they'd clash) and writes both lines.
- libgs reads them (`gs_app_about`). Get Info and About are one box: the Toolbox's `tb_get_info` (`userland/toolbox/appinfo.c`), the item's details then the app's description, copyright and licences. Scout shows it for Get Info, `System/about --app` for the badge menu (Paul, 9 Dec 2026: kept that way so About works without Scout; re-use is the rule).
- The badge menu finds the app in front from its task's app id (`gs_app_find_id`: Home/Apps, Apps, Utilities and the Control Panel, and one folder down, for Apps/Games).

**Built 9 Dec 2026, not tested yet:** mkvol `licence`; libgs `gs_app_about` and `gs_app_find_id`; Toolbox `tb_app_info` (`userland/toolbox/appinfo.c`); Scout's Get Info; `System/about --app`; the window server's About <App Name> (`LOGIN_ABOUT_APP` to login). Licences are on GS BASIC (GS/OS 64's own and jsbasic's Apache 2.0, built as `build/licences/jsbasic.txt`) and Beagle (13: GS/OS 64's, NetSurf, curl, the NetSurf libraries, utf8proc, Mbed TLS). Get Info shows licences in a drop-down with a Read Licence button.

**Get Info** on an app (Scout's right-click, or the system key and I): under the usual details, the description and the copyright line. Below, a "Licences" drop-down with each name, and a Read Licence button that shows the chosen one's text (read only). In text, each name is a numbered line.

**About <App Name>:** while an app is in front, the badge menu shows "About <App Name>" under "About GS/OS 64". It opens the same About window: the app's icon and name, its description and copyright, and its licences. The system draws it, not the app (Paul's choice, 9 Dec 2026): the window server starts `System/about --app <package path>` as the person, which reads the app's `package.info`. So every app gets an About window without writing any code. Chosen over the app drawing its own (more flexible, but every app would have to do the work).

- The kernel already reads `package.info` to find the binary. Its reader changes from `binary:` to `binary =` (a one-line change). `mkvol` rewrites old packages.
- The kernel ignores every other line, so names need no more kernel work.
- The id tells "a new version of the same app" apart from "a different app with the same name". Two packages with the same id are the same app.

### Rules for aliases

- Lower case `a` to `z`, digits and `-`, starting with a letter.
- 2 to 16 characters.
- So `gsedit`, `cat` and `mkdir2` are fine; `GSEdit`, `+x` and `my edit` are not. A bad alias is skipped and reported.

### Rules for every name

- **Typing is case sensitive,** as now: `cat` runs catalog, `Cat` doesn't.
- **Clashes ignore case:** `Cat` can't be added if `cat` exists. This stops look-alike names that fool people. It covers full names and aliases alike, so an alias can't match another package's full name.
- **Reserved:** the shell's built-ins can never be taken: `prefix`, `pre`, `home`, `hom`, `exit`, `logout`, `bye`. (`log` was logout's short name until 7 Dec 2026; it's now the Log Viewer's, and logout's is `bye`: Paul's choice.)
- **The 3-letter guess goes.** Each command's package lists its short name instead, so `cat`, `cop`, `ren` and the rest keep working.
- **SYS programs** stay out of the lists and are still never run by name.

## Priority

| Place | Who it's for | Its names |
| --- | --- | --- |
| `System/Commands` | Everyone | Always win. Nothing can take them |
| `/Apps` | Everyone (admins add apps) | Win over `Home/Apps`, unless a person says otherwise |
| `Home/Apps` | Just you | Lose to the others, unless you agree to the warning below |

- **Within one place,** the package already in the list keeps the name. The newcomer still runs by its full name, and the clash is reported.
- **A personal app can take a name from `/Apps`,** for that person only, after a warning. The shell asks once, the first time it notices:

```
Warning: your app "My Edit" wants the name gsedit,
which "GS Edit" in /Apps already uses for everyone.
Use yours for gsedit instead? (y/N)
```

- The answer is saved in your own list, so you're not asked again. No (the default) is saved too.
- A personal app can never take a name from `System/Commands`.
- If a system name later arrives that a personal app already uses, the system name wins and it's reported the same way.

### What's stored (built 5 Dec 2026)

`common/include/gsnames.h` sets out the record: name (the key), kind (`name` or `alias`), id, path, place (`System/Commands`, `Apps` or `Home/Apps`), first seen, clash ids, clash paths, "mine" (`yes`, `no` or empty, personal lists only), and clash found (step 8).

- **Clash found** (step 8, Paul's choice) holds when each clash was first found, one date per clash line, so the login note can tell new clashes from old. A clash that goes away and comes back counts as new.
- **Lists from before step 8** have 9 fields. They're still read, and their clashes count as old (found `0`, shown as "not known"), so nobody is asked "use mine?" again or told about old clashes. The next update writes all 10 fields.

- **Clash fields** hold every other package that wants the name, one per line. On the system list they're on the owner's record. On a personal list they're on your app's record, naming the system package that has the name.
- **A package with no id** (or a bad one) uses `path:` plus its path as its id, so it still works (Paul's choice). Renaming or moving it then counts as a new app.
- **An alias that's the full name in other capitals** (`defrag` for Defrag) is kept, since typing is case sensitive. Only another package clashes.
- **A reserved full name** (an app called `Exit`) loses just that name; its aliases still work.
- **`package.info` is read by a small reader in `common/gsnames.c`**, following the settings standard, so `mkvol` and libgs read packages the same way (libgs `settings.c` can't be used by `mkvol`).

## Search order

When you type a name, the shell looks in this order:

1. The built-ins.
2. The name lists: `System/Commands`, then `System/Utilities`, then `/Apps`, then `Home/Apps` (with your "use mine" answers applied). Commands and utilities always keep their names; only an `/Apps` name can be taken by your own app.
3. The current folder, **last**.

- Moving the current folder from first to last means a file called `catalog` in your folder can no longer stand in for the real one.
- A name with a `/` in it (`./myprog`, `/Main Drive/Tools/x`) is run from that path, as now.
- Programs in `System` itself are SYS, so they aren't searched by name.

### The shell (built 5 Dec 2026, step 7)

- **Before each command** (not the built-ins) and on Tab, the shell brings `System/Names` up to date (step 5), then your own list, which it writes itself.
- **Looking up:** a `System/Commands` name always wins. Then your own record for the name (exact, or the `/Apps` name in other capitals), if nothing in the system list has it, or an `/Apps` package has it and you said yes. Then the system list. Then the current folder.
- **If a list can't be read** (Paul's choice), its folders are looked in by full name, without aliases, and a grey note says so once until it's fixed. Without the system list, a personal name that clashed with anything isn't used, so a command never loses its name.
- **"Use mine?"** is asked before the command runs, once for each new clash with `/Apps`. Return means No; both answers are saved. Ctrl-C leaves it to ask later.
- **In a script** (`exec`, Paul's choice) it isn't asked: No for now, nothing saved, and it's asked at the next prompt.
- **One at a time:** your list is claimed while it's updated or an answer is saved, so two shells can't save it at once.
- **Tab** offers the built-ins, every name you can type from the lists, then programs in the current folder.
- **Plain programs** (not packages) in `/Apps` and `Home/Apps` are no longer found by name: every app is a package (rule 1, Paul's choice). `mkvol app` turns one into a package.
- The calls are in libgs `names.h`: `gs_names_find`, `gs_names_each`, `gs_names_questions`, `gs_names_answer`, so the Finder can use them later.

## The name lists

There are two, kept with the database library below.

| List | Holds | Access |
| --- | --- | --- |
| `System/Names` | Everything in `System/Commands` and `/Apps` | Hidden. Everyone reads it; only `System/nameupdate` writes it |
| `Home/Settings/Names` | Your `Home/Apps`, and your "use mine" answers | Hidden. Private to you, like your other settings |

Each record:

| Field | Meaning |
| --- | --- |
| Name | The name or alias, the key. Stored as typed, matched ignoring case for clashes |
| Kind | Full name or alias |
| Package id | Whose name it is |
| Path | Where the package is now |
| Place | `System/Commands`, `/Apps` or `Home/Apps` |
| First seen | When the name was first added, so "who was first" is always clear |
| Clash | Set if another package also wants this name, with that package's id and path |

- Records are found by id as well as by name, so a renamed or moved package keeps its names: the id matches, and only the path is updated.
- The clash facts are kept in the list, not just printed. So the shell can show them now, and the Finder can show the same facts later.

## Keeping the lists up to date

### The filesystem change

Today a folder's modified date doesn't change when something is added to it, deleted from it, or renamed in it. So the only way to spot a change is to read the whole folder.

- **The fix:** `common/gsfs.c` sets a folder's modified date whenever an item in it is created, deleted, renamed or moved in or out (as Unix does).
- `gsfs.c` is shared, so the kernel and `mkvol` both get it.
- No disk format change: the field is already there.
- The Finder can use it later too.

### When the lists are checked

Checking means comparing a few folder dates with the list's own date. Nothing runs in the background.

- **At startup:** `System/nameupdate` does a full check of every package. This catches anything changed on the Mac with `mkvol` while GS/OS was off, and any `package.info` edited in place.
- **When the shell looks up a name, or does Tab completion:** it reads the dates of `System/Commands`, `/Apps` and `Home/Apps`. If any is at least as new as the list (dates are in whole seconds), the list is brought up to date first.

### Who updates them

- **`System/Names`** is updated by `System/nameupdate`, a small SYS program owned by the system with the "run as owner" flag, like `password`. So any user's shell can start it, and it can write the list, but nobody can edit the list by hand except an admin.
- **`Home/Settings/Names`** is updated by your own shell, which can already write your home.
- Both use the same libgs code to read packages and apply the rules.

### `System/nameupdate` (built 5 Dec 2026, step 5)

Called `System/names` until step 8, when the `names` command took the name (Paul's choice). `mkvol` removes the old one from older disks.

- `nameupdate` updates the list only if it's out of date; `nameupdate -full` updates it anyway; `-v` prints every message.
- **The shell** checks the folder dates before every command except its built-ins. If the list is out of date, it starts `System/nameupdate` by its path and waits (brought forward from step 7, Paul's choice). Step 7 adds the home list and the lookups.
- **At startup** init starts `System/nameupdate -full` once, just before login, and doesn't wait for it or restart it (Paul's choice). A shell that needs the list early waits for its claim.
- **One at a time** with a new kernel call, a *claim* (Paul's choice; see "Claims" in `design-notes.md`). `nameupdate` claims `System/Names`, waiting if another copy has it, then checks whether the list is still out of date. So a second copy waits, then finds nothing to do. A claim needs U on the file, so nobody else can hold the list up. It's freed when `nameupdate` ends, even if it crashes.
- If `System/Names` is missing, `nameupdate` makes it empty first (a claim needs the file) and does a full update.
- **Messages:** quiet, except for errors, which are printed in grey like Tidy's (Paul's choice). The clashes are kept in the list for the login note and `names` command (step 8).
- Owned by the system, `-RUDX -R--X -R--X` with "run as owner" (set by the Makefile, like `password`). `System/Names` is made by it, so it's the system's, `-RUD- -R--- -R---`: everyone reads it, only the system and admins change it.

### `mkvol` (built 5 Dec 2026, step 6)

- **Commands are packages.** The Makefile builds each command as an APP package in `System/Commands`, with its program locked inside.
- **Where the names come from (Paul's choice):** two lines at the end of the comment at the top of each command's `.c` file. The Makefile reads them and passes them to `mkvol app`; it warns if `description` is missing.

```c
/* catalog (cat): list a folder, like ProDOS CATALOG.
 *   ...
 * Its package.info (read by the Makefile):
 *   aliases = cat
 *   description = List a folder; -v for full details, -h for hidden files
 */
```

- **`mkvol app <image> <path> <binary> <name> [aliases] [description]`.** Leave a word off to keep the old value; `""` removes it. A locked binary is unlocked, updated and locked again. The alias rules are now the shared `gsnames_alias_ok`.
- **Older disks (Paul's choice):** a plain program (BIN) where a package should go is replaced by the package, with a message. Anything else in the way (another kind of file, or a plain folder) is refused, so nothing a person made is deleted.
- **`mkvol names <image>`** brings `System/Names` up to date with the same shared code (`gsdb.c`, `gsnames.c`), using full paths as GS/OS does. New clashes and bad aliases are printed; known clashes stay quiet. The Makefile runs it last. A damaged list is made again.
- **Ids** are made once per disk and kept when the disk is rebuilt. So `catalog` has a different id on each disk; that's fine, as ids only matter within one disk.
- **Hiding (Paul's choice):** hidden is its own attribute, not part of the lock. A new kernel call, `gs_set_hidden(path, yes/no)` (`GS_CALL_SET_HIDDEN`, 39), sets it. It needs U, and works on folders and locked files. `mkvol` makes `System/Names` hidden; libgs hides either list whenever it saves one that isn't (the first time, or after it was damaged).
- **`help`** reads the descriptions from each command's `package.info` (step 8), so they're in one place.

### What an update does

1. Read every package in the place: its id, name and aliases.
2. Same id as before: update the path and names if they changed. A new version is never a clash.
3. A new id: add its names, unless one is taken; a taken name is marked as a clash.
4. An id that's gone: remove its names. If another package was waiting for one of them, it gets it now.
5. Write the list.

## Telling people about clashes

- **At login,** an admin sees a note if new clashes were found in `System/Commands` or `/Apps`: "1 new name clash in /Apps. Type `names` to see it." Everyone sees a note for clashes in their own `Home/Apps`.
- **`names`** is a new command: it lists name clashes, and with `-a` every name, its aliases and where it lives.
- **`help`** gets its list of commands and short names from `System/Names`. Its hand-written table goes, along with the descriptions it holds today: they move into each command's `package.info` as a `description =` line.
### Built 5 Dec 2026 (step 8)

- **The login note** (Paul's choices): login starts your first shell as `shell -since TIME`, with your last login time. Before its first prompt the shell runs `System/nameupdate` and waits: that waits for the startup check (`nameupdate -full`) by its claim, then finds nothing to do. Then it updates your own list and counts clashes found since your last login: in `System/Commands` and `/Apps` for admins, in your `Home/Apps` for everyone. The note looks like this, one line per place:

```
  1 new name clash in /Apps. Type names to see it.
  1 new name clash in your Home/Apps. Type names to see it.
```

- Other shells (`newshell`) don't show it. The first login of a new account counts every clash; there are usually none.
- **`names`** (Paul's choice: clashes first) shows each clash: the name, the package that has it, the one that wants it, your "use mine" answer where there is one, and when it was found. `names -a` first lists every name you can type: the full name, its short names and where it lives. Everyone can run it; the system list is public. Its short name is `nam`.
- **`help`** gets the commands (System/Commands and System/Utilities) and their short names from `System/Names` and each one's description from its `package.info`. The built-ins `prefix`, `home`, `exit` and `logout` have their own lines. If the list can't be read, it reads the packages in `System/Commands` and `System/Utilities` instead. Sorted by name.
- **libgs** (`names.h`): `gs_names_list` (every name you can type), `gs_names_clashes` (every clash in both lists), `gs_names_description` (a package's description). Shared code: `gsnames_info_value`, `gsnames_line`.

- **On the desktop (Phase 4):** the Finder shows the same facts: a Toolbox alert at login, a window listing names, and the "use mine instead?" question as an alert. Nothing about the lists depends on the shell.

## The database library

A small Btrieve-style library in libgs: files of records, each found by a key. The name lists are its first user; the file index will be the second.

```c
gs_db *db = gs_db_open("System/Names", GS_DB_READ);
gs_db_find(db, "cat", &record);      /* by key */
gs_db_first(db, &record);            /* then gs_db_next, in key order */
gs_db_add(db, &record);              /* refused if the key is taken */
gs_db_delete(db, "cat");
gs_db_close(db);                     /* saves, if opened for writing */
```

- **Stored as a sorted file at first.** With about 100 records, reading it whole is quick.
- **Can become a B-tree later,** when the file index needs it, without changing the programs that use it.
- **A second key** (finding records by package id) can be a second sorted section in the same file.
- **Built 5 Dec 2026** (Paul's choice: plain text for now). Calls in `userland/include/db.h`: `gs_db_open(path, GS_DB_READ or GS_DB_WRITE, &err)`, `gs_db_find`, `gs_db_find_nocase`, `gs_db_find_field` / `gs_db_find_next_field` (by any field, such as the package id: a simple scan), `gs_db_first` / `gs_db_next`, `gs_db_add`, `gs_db_update`, `gs_db_delete`, `gs_db_count`, `gs_db_save`, `gs_db_close`.
- **File layout** (`common/include/gsdb.h`): a `#` comment line, then one record per line, fields between tabs, the key first. Tabs, newlines and backslashes in a field are written `\t`, `\n`, `\\`. Sorted by key ignoring capitals, then exactly, so `Cat` sits next to `cat`. Up to 12 fields and 4,096 characters a record. Saved as type TXT.
- A second key is a scan for now; with about 100 records that's quick.

## Not yet

- **Safe saving.** Built 5 Dec 2026 (see design-notes, Filesystem): new contents go to free space and the file switches over only when they're complete, so a crash mid-save keeps the old file. The notes below are from before. GSFS could lose a file if power went mid-save: `GS_OPEN_WRITE` freed the old blocks before writing the new ones, and rename refuses an existing name, so there's no "write a copy, then swap it in". The name lists can be rebuilt, and losing your "use mine" answers only means being asked again, so this waits. It must be fixed in `gsfs.c` before the file index (Paul's decision).
- **The file index** (searching every file, as a Finder Find would). A later, separate job, using the same database library. It needs to know about every change on the disk, not just in three folders, so it will probably need a small "something changed" message from the kernel. That's more kernel work, and is designed then.

## Edge cases

| Case | What happens |
| --- | --- |
| A package is renamed or moved within its place | It keeps its names: the id matches |
| A package is moved to another place | Its names are dropped from one list and added to the other, with that place's priority |
| A package is deleted with `delete` | Its names go at the next check |
| A new version is dropped in (same id) | Not a clash; it replaces the old one |
| Two packages with the same id | Treated as one app; the first seen is used, and it's reported |
| Two packages want the same name in one place | The one already in the list keeps it; the other is reported and runs by its full name |
| An alias is a reserved built-in | Skipped and reported |
| An alias breaks the rules | Skipped and reported |
| Other disks | Only the startup disk's `System/Commands` and `/Apps` count |
| Guest accounts | Their personal list goes at logout with the rest of their home |
| Two shells check at once | `System/nameupdate` claims the list, so it runs one update at a time; a second start waits, then finds nothing to do |
| `mkvol` makes or updates a disk | It builds commands as packages and writes `System/Names` |
| Commands are locked | The binary inside each command package stays locked; `mkvol app` unlocks, updates and relocks it, as `mkvol add` does |
| An older disk with plain commands | `mkvol app` replaces each plain program with its package |

## Build plan

1. `gsfs.c`: folder dates change when their contents do. Test with `mkvol` and in QEMU.
2. Kernel: read `binary =` in `package.info`. `mkvol app` writes the new format and updates old packages.
3. libgs: the database library (sorted file).
4. libgs: the names code: read packages, check alias rules, apply priority, update a list.
5. `System/names` (SYS, run as owner), started at startup. Renamed `System/nameupdate` in step 8.
6. `mkvol`: commands become packages with ids, aliases and descriptions; it writes `System/Names`.
7. Shell: look names up in the lists, current folder last, drop the 3-letter guess, ask the "use mine" question, check folder dates. Tab completion uses the lists.
8. `names` command; `help` reads the list; the login note.
9. GS/Edit gets `aliases = gsedit`.

## Decided (5 Dec 2026)

| Question | Decision |
| --- | --- |
| How commands declare names | Every command becomes an APP package |
| `package.info` format | The settings standard, `name = value` |
| Package id | Random, made once, plus a `maker` line |
| Upper and lower case | Clashes ignore case; typing stays case sensitive |
| Alias rules | `a`-`z`, digits and `-`, starting with a letter, 2 to 16 characters |
| The 3-letter guess | Dropped; short names are written in each package |
| Installer | None: drop a package in and it works |
| Keeping the lists up to date | Check folder dates when needed and at startup; no watcher, no kernel trigger |
| Priority | `System/Commands`, then `/Apps`, then `Home/Apps` |
| A personal app taking an `/Apps` name | Allowed after a warning; the shell asks once and saves the answer |
| Current folder | Searched last |
| Database | A small Btrieve-style library in libgs, sorted file first |
| Where the lists live | `System/Names` and `Home/Settings/Names` |
| Reporting clashes | A note at login and a `names` command; the facts are stored so the Finder can show them too |
| Safe saving | Done 5 Dec 2026 (QEMU test still to do) |
| Where a command's aliases and description are written | Two lines at the end of the comment at the top of its `.c` file |
| Plain commands on older disks | `mkvol` replaces each with its package |
| Plain programs in `/Apps` or `Home/Apps` | Not run by name; make them packages |
| Where `help` gets descriptions | Each command's `package.info` (step 8) |
| Hiding the lists | A new call, `gs_set_hidden`: hidden is its own attribute, apart from the lock |
| How the login note knows a clash is new | Each clash keeps the date it was found; the note shows those found since your last login |
| Where the login note is printed | The first shell, after waiting for the startup check |
| The updater's name | `System/nameupdate`, so the command can be `names` |
| What `names` shows | Clashes; `names -a` adds every name |
