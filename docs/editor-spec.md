# GS/Edit: specification

5 Dec 2026 · Draft 1, for Paul's review

GS/Edit is GS/OS 64's text editor. It's built on the Toolbox (`docs/toolbox-spec.md`), so it runs in a text screen now and becomes the desktop's editor in Phase 4 with no rewrite. It's friendly rather than modal: there are no Vim-style modes, and the main keys are always on screen.

Samples of the screen: https://claude.ai/artifact/Hb1PoWTFHtA6L5kzpbPtrK (layout A was chosen).

## Paul's decisions

| Question | Decision |
| --- | --- |
| Layout | A: menu bar at the top, key bar at the bottom |
| Keys | The standard Ctrl keys (^C Copy, ^V Paste and so on) |
| Name | GS/Edit |
| Starting it | `gsedit` or `"GS Edit"` |
| Where it lives | An APP package, `/Apps/GS Edit` |
| Selecting text | Shift with the arrow keys (the Toolbox's rule) |
| Opening menus | Ctrl-Space (the Toolbox's rule) |
| Long lines | Wrap, by default; a View menu switch turns it off |
| Several files | Yes, each in its own window, with a Window menu |
| Tab key | Puts in spaces, 4 by default; both can be changed |
| Line numbers | On by default; a View menu switch turns them off |
| Settings | One file per person, in their home: `Home/Settings/GS Edit.ini`, as `name = value` lines |

## The screen

```
 ▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄   rainbow strip
  File  Edit  Search  View  Window                    menu bar
 ─── notes.txt ───────────────────────── edited ─    title
  Line 3 of 13 · Column 7                             info bar
    1  Shopping
    2  - bread
    3  - milk█
    4  - apples (the green ones)
 ─────────────────────────────────────────────────
  ^S Save  ^O Open  ^F Find  ^Z Undo  ^Q Quit  ^Space Menus
```

- **Title:** the file's name, or "Untitled". "edited" shows on the right once there are unsaved changes, and "read only" shows if the file can't be changed.
- **Info bar:** the line and column of the cursor. While text is selected, it shows how much is selected instead.
- **Line numbers:** grey, in a column just wide enough for the last line's number. A wrapped line shows its number only on its first row.
- **Key bar:** the five most-used keys, plus how to open the menus. While a menu is open, it shows the menu keys instead.

## Menus

**File**

| Item | Key |
| --- | --- |
| New | (none: Ctrl-N is the system's) |
| Open… | ^O |
| Close | ^W |
| Save | ^S |
| Save As… | |
| Revert to Saved | |
| Quit | ^Q |

**Edit:** Undo ^Z, Redo ^Y, Cut ^X, Copy ^C, Paste ^V, Select All ^A.

**Search:** Find… ^F (press ^F again for the next match), Replace… ^R, Go to Line… ^G.

**View:** Word Wrap (ticked when on), Line Numbers (ticked when on).

**Window:** added by the Toolbox in text: one item per open file, with a tick on the front one.

- Replace isn't ^H, as in most editors, because ^H arrives as Backspace over a terminal.
- Ctrl-C is free inside programs: only the shell uses it, to cancel a line. The Toolbox no longer reserves it.

## Keys while editing

These come from the Toolbox's TextEdit:

- the arrows, Home, End, Page Up and Page Down move the cursor
- Shift with any of those selects
- Backspace and Delete
- Tab puts in spaces up to the next tab stop
- Return starts a new line, with the same indent as the line above

## The mouse (on the desktop)

From the Toolbox's TextEdit too (7 Dec 2026), so every text area and field gets it:

- a click puts the cursor where you click (the nearer edge of the letter)
- Shift-click stretches the selection to there
- two clicks pick a word, three a whole line
- dragging selects (by words or lines after two or three clicks); past the top or bottom it scrolls as the pointer moves
- the pointer is an I-beam over a text area or field, and the arrow everywhere else. Programs tell the window server where their text areas are (`WINDOWSERVER_TEXT_AREAS`); the Toolbox does it for them.
- In text (GS/Term, the serial line) there's no mouse: Shift and the arrows select.

## Opening files

- `gsedit notes.txt` opens the file. If it doesn't exist, the window is named `notes.txt` and the file is made on the first save.
- `gsedit a.txt b.txt` opens each file in its own window.
- `gsedit` on its own opens an empty "Untitled" window.
- Open… (^O) uses the Toolbox's Standard File dialog.
- **Read-only:** if you don't have U access, the file opens read-only and the title says so. Save As still works.
- **Text only:** a file that isn't text (a picture, say) isn't opened. A Stop alert says why.

## Saving

- The whole file is written at once (`GS_OPEN_WRITE` replaces the contents on close). There's no size limit but the free disk space.
- **Saving is safe** (the system's safe saving, 5 Dec 2026): the new contents go to free space first, and the file switches over only when they're all written. If the disk fills up, or GS/Edit crashes or is stopped mid-save, the old file is kept whole. Saving needs room for both copies while it happens.
- **If a save fails,** a Stop alert says why ("the disk is full", "it's locked" and so on), and the file on disk is unchanged.
- Saving "Untitled" opens the Save dialog.
- **Choosing the type** (7 Dec 2026): the Save dialog has a **Type:** drop-down (Text, Markdown, BASIC source, JSON data, CSV, Settings, Script of commands, Web page, CSS, XML, YAML, C, Assembly, JavaScript, Python, shell script, SQL). Choosing one changes the name's ending to match (`notes.txt` becomes `notes.bas`). A name typed with one of those endings picks that type itself; a name with no ending gets the chosen one's. Saving an existing file as a new type changes its type. It's the Toolbox's `tb_save_file_typed`, so other programs can offer types too.
- **Plain Save** of a file already saved keeps its type. Files opened from elsewhere start with their own type in the drop-down.
- **Line endings:** GS/Edit keeps the file's own line endings. New files use LF.
- **Text is UTF-8:** £ and é count as one character each.
- **Unsaved changes:** Close, Quit, or logging out with an edited file shows a Caution alert: "Save | Don't Save | Cancel".

## Settings

Each person's settings are in their own home, which is already private:

```
Home/Settings/              made at login if missing, like Apps and Documents
    GS Edit.ini             (INI), named after the app
```

- No new system call and no kernel work: the home's own access (`CRUD- ----- -----`) keeps the file private.
- The package itself stays read-only for everyone but the admin who installed it.
- Deleting the app leaves your settings behind. They're small, and they come back if the app is installed again.

What the file holds:

```
# GS/Edit settings
word wrap = on
line numbers = on
tab width = 4
tab key = spaces
```

- A change from the View menu is saved straight away.
- A missing file or a missing line means the default. A line that can't be read is skipped.

## Settings files: the standard for every app

This is the format for all apps' settings from now on, not just GS/Edit's.

- Type INI ("Settings"), plain UTF-8 text.
- One setting per line: `name = value`. The spaces around `=` are optional.
- Names are lower case and may contain spaces.
- Values: `on` / `off`, whole numbers, or text (everything after the `=`, with the spaces at its ends trimmed).
- Lines starting with `#` are comments. Blank lines are ignored.
- When an app saves, it keeps any lines it doesn't know, so comments and older settings survive.
- libgs has one shared reader and writer (`userland/include/settings.h`, built 5 Dec 2026), so every app works the same way: open, get or set a value, and save.
- Names are matched without caring about capitals. A file over 64 KB, or one that couldn't be read, is never saved over.

## How it's built

- GS/Edit is mostly a TextEdit area in a Toolbox window. The editor's own code handles the menus, files and settings: `userland/apps/gsedit.c`, about 770 lines.
- Built 5 Dec 2026 on Toolbox steps 1 to 7. The Makefile puts it in `/Apps/GS Edit`.
- Whether a file is text is decided by its contents, as the system does: no known header (from `System/File Types`), and it looks like UTF-8 text.
- ^F again finds the next match at once while the last match is still selected. After the cursor moves, ^F opens the Find dialog, so the search can be changed.
- Closing the last window quits GS/Edit and frees its memory (Paul's decision, 6 Dec 2026; replaces the 5 Dec one that opened an empty Untitled window).
- Replace… has Replace (the selected match, then on to the next) and Replace All.
- The buttons in Find, Replace and Go to Line are never greyed out, even with an empty field: an empty search just does nothing (Paul's decision, 5 Dec 2026). Greying them would need a Toolbox change, since a program can't see typing while its dialog is up.

## Open items

1. **Typing `gsedit`:** designed in `docs/names-spec.md` (commands become packages with aliases, plus a name register). Until that's built, GS/Edit runs as `"GS Edit"` only.
2. **`Home/Settings`:** done. Login adds it to each home, private.
   - Tested in QEMU (5 Dec 2026) with an admin (alice) and a second, non-admin user (bob). Each could save and read back their own settings. Bob couldn't list alice's `Settings`, or read, change, copy, delete, rename, move or change access on her file, or make a new file there. libgs refused to save over a file it couldn't read. Alice's file was unchanged afterwards.
   - When a save is refused this way, GS/Edit says: "Your settings file, Home/Settings/GS Edit.ini, couldn't be read, so it wasn't changed. The change works until you quit." Tested in QEMU (5 Dec 2026) with an 84 KB settings file: View > Word Wrap showed it, and the file was unchanged afterwards.
3. **Ctrl-C:** done. The Toolbox no longer reserves it.
4. **Ctrl-Space on a Mac:** on Paul's Mac, both of macOS's "switch input source" shortcuts are turned off (checked in its settings on 5 Dec 2026), so Terminal gets the key. Paul pressed it in QEMU and it works (5 Dec 2026). On other Macs, turn them off in System Settings > Keyboard > Keyboard Shortcuts > Input Sources.
