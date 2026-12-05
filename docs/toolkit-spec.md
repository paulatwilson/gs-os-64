# GS/OS 64 Toolbox: specification

5 Dec 2026 · Draft 1, for Paul's review

The Toolbox is GS/OS 64's toolkit for programs with windows, menus and dialogs. A program is written once against the Toolbox. Run in the CLI, it appears in text. Run on the desktop (Phase 4), it appears as real windows. The name and the way it's split into managers come from the Apple IIgs Toolbox.

## The rules

1. **Write once.** Every Toolbox call works in both the text and the graphics version. A program never checks which one it's in unless it wants to.
2. **Text is a cut-down version.** Anything only the desktop can do (pictures, the mouse, resizing, several windows side by side) is accepted in text and quietly ignored or simplified. Nothing fails because it's in text.
3. **The Toolbox draws, not the program.** The program says what's there (a window with this title, a menu with these items, this text). The Toolbox keeps it and redraws it whenever needed: after Ctrl-L, after switching shells, after an alert closes. Programs never redraw by hand.
4. **Everything works from the keyboard.** The mouse is an extra, never the only way to do something.
5. **Measure in text cells.** Positions and sizes are in rows and columns of text. The graphics version turns them into pixels using the font size. This suits text-heavy programs like the editor.
6. **Grow it as needed.** Build what the editor and the task menu need first. Add more when Phase 4 shows what the desktop needs.

## How it fits together

```
   Program (editor, task menu, Control Panel…)
        │  tb_ calls            ▲ events
        ▼                       │
   ┌───────────── Toolbox (a library in each program) ─────────────┐
   │ Event · Window · Menu · Control · Dialog · TextEdit · Std File │
   └───────────────┬──────────────────────────────┬─────────────────┘
                   ▼                              ▼
          Text back end (now)            Graphics back end (Phase 4)
          libgs screen calls,            the desktop's window
          box-drawing characters         server, our font, the mouse
```

- The Toolbox is a library, `libtb`, linked into each program that uses it. Its header is `userland/include/toolbox.h` and its code goes in `userland/toolbox/`.
- `tb_start()` picks the back end. Until Phase 4 it's always text. In Phase 4, a program started from the desktop gets graphics, and one started from a shell gets text.
- Only the back ends know how to draw. The managers above them never print escape codes or touch pixels.

## The managers

### Event Manager

The program's main loop asks for the next event and acts on it.

```c
tb_event e;
while (tb_next_event(&e, TB_FOREVER)) {
    switch (e.kind) {
    case TB_EVENT_MENU:    /* e.menu, e.item chosen */      break;
    case TB_EVENT_KEY:     /* e.key, a key nothing else used */ break;
    case TB_EVENT_CONTROL: /* e.control changed or was pressed */ break;
    case TB_EVENT_CLOSE:   /* e.window's close was asked for */ break;
    case TB_EVENT_QUIT:    /* the system wants the program to end */ break;
    }
}
```

| Event | When |
| --- | --- |
| `TB_EVENT_KEY` | A key that no menu shortcut, control or text area used |
| `TB_EVENT_MENU` | A menu item was chosen, by menu or shortcut |
| `TB_EVENT_CONTROL` | A button was pressed, a box ticked, a list item picked, a tab changed |
| `TB_EVENT_TEXT` | The text in a text area changed (so the program can mark the file as edited) |
| `TB_EVENT_CLOSE` | The user asked to close a window |
| `TB_EVENT_RESIZE` | A window changed size (in text: the terminal did) |
| `TB_EVENT_QUIT` | The system asks the program to end (logout, shut down) |
| `TB_EVENT_TIMER` | A timer the program set has gone off (the task menu refreshes once a second) |
| `TB_EVENT_MOUSE` | Graphics only: a click the Toolbox didn't handle itself |

- Redraws are handled inside the Toolbox and never reach the program. This includes `GS_KEY_REDRAW` (Ctrl-L) and coming back to the front after a shell switch.
- `tb_next_event` returns false when the program should end.

### Window Manager

```c
tb_window *tb_new_window(const char *title, int rows, int columns, int flags);
void tb_set_title(tb_window *w, const char *title);
void tb_set_info(tb_window *w, const char *text);      /* the info bar under the title */
void tb_set_key_bar(tb_window *w, const char *keys);   /* "^S Save  ^O Open  ^Q Quit" */
void tb_show_window(tb_window *w);                     /* bring to the front */
void tb_close_window(tb_window *w);
void tb_content_size(tb_window *w, int *rows, int *columns);
```

Flags: `TB_WINDOW_CLOSE`, `TB_WINDOW_ZOOM`, `TB_WINDOW_RESIZE`, `TB_WINDOW_FLOATING` (a small box over others, like the task menu) and `TB_WINDOW_AUTO_HIDE`.

How a window looks in text:

```
  ▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄   ← rainbow strip
   File  Edit  Search                               ← menu bar
  ─── Notes ───────────────────────────── edited ─  ← title
   Line 12 of 40                                    ← info bar (if set)
   …content…
  ──────────────────────────────────────────────────
   ^S Save  ^O Open  ^F Find  ^Q Quit               ← key bar (if set)
```

- **In text:** the front window fills the screen. Other windows wait behind it, and a Window menu, added automatically in text only, switches between them. A floating window is a centred box with a border, drawn over whatever is behind it.
- **In graphics:** this is the window from the design notes, with rainbow pinstripes, the title in a gap, a red close box, a green zoom box, the info bar, auto-hide and a resize grip. The key bar shows as a strip along the bottom of the window.

### Menu Manager

```c
tb_menu *tb_new_menu(const char *title);
int  tb_add_item(tb_menu *m, const char *text, int shortcut, int flags);  /* returns the item number */
void tb_add_separator(tb_menu *m);
void tb_set_item(tb_menu *m, int item, int flags);    /* enable, disable, tick */
void tb_set_menu_bar(tb_window *w, tb_menu **menus, int count);
```

Item flags: `TB_ITEM_DISABLED` and `TB_ITEM_TICKED`.

- **Shortcuts** are a letter. On the desktop they use the system key (Command, or the Pi key) and show as the tiny disk badge. In text they use Ctrl and show as `^S`.
- **Reserved in text:** Ctrl-T, Ctrl-N, Ctrl-E (the system's), Ctrl-L (redraw), Ctrl-C, Ctrl-H, Ctrl-I and Ctrl-M (these are Backspace, Tab and Return on a terminal). A shortcut on one of those still works on the desktop but has no text shortcut. The Toolbox warns about this when the menu is made.
- **Opening the menu bar in text:** Esc opens it, the arrow keys move, Return chooses, and Esc closes. The first letter of a menu jumps to it.
- **The system menu (the disk badge):** in graphics, the desktop adds it. In text, Ctrl-T already does that job.

### Control Manager

Controls sit inside a window's content, placed by row and column.

| Control | Text version | Graphics version |
| --- | --- | --- |
| Button | `[ Save ]`; the default one is `[< Save >]` | GS/OS button; the default has the thick ring |
| Check box | `[x] Word wrap` | Tick box |
| Radio buttons | `(•) Spaces  ( ) Tabs` | Radio buttons |
| Text field | `[notes.txt________]` | Text box |
| List | Rows with a blue highlight bar, optional columns | Scrolling list with headings you can click to sort |
| Tabs | `Tasks  Shells  Activity`, the current one underlined | Tabs along the top |
| Bar | `██████░░░░  60%` | Smooth bar |
| Label | Text | Text, in any font the desktop offers |
| Picture | Left out, or its text alternative | The picture |

- **Tab** moves between controls, Space toggles or presses, and Return presses the default button.
- A control's value is read and set with `tb_get_value` and `tb_set_value`. For a list, that's the chosen row; for a text field, use `tb_get_text`.

### Dialog Manager

```c
int tb_alert(int kind, const char *message, const char *buttons);   /* "Save|Don't Save|Cancel" */
tb_window *tb_new_dialog(const char *title, int rows, int columns); /* then add controls */
int tb_run_dialog(tb_window *d);                                    /* until a button closes it */
```

- **Alerts** come in three kinds, as in the design notes: `TB_NOTE` (blue), `TB_CAUTION` (yellow) and `TB_STOP` (red). Return presses the default button and Esc always cancels. Stop alerts also go to the system log, once there is one.
- **In text:** an alert is a centred box with a coloured top strip, an `i`, `!` or `x` sign, the message and the buttons. It beeps with `\a`.
- **In graphics:** the alerts from the design mock-ups, with their beep.

### TextEdit

The editing area. It does most of the editor's work, so other programs (notes fields, the Control Panel) get proper editing for free.

```c
tb_text *tb_new_text(tb_window *w, int row, int column, int rows, int columns, int flags);
void tb_text_set(tb_text *t, const char *text, usize len);
usize tb_text_get(tb_text *t, char *out, usize max);
void tb_text_cursor(tb_text *t, usize *line, usize *column);
bool tb_text_find(tb_text *t, const char *what, int flags);
void tb_text_cut(tb_text *t);  void tb_text_copy(tb_text *t);  void tb_text_paste(tb_text *t);
void tb_text_undo(tb_text *t); void tb_text_redo(tb_text *t);
```

- **Storage:** a gap buffer, which is fast for typing anywhere in a large file. It uses `malloc`, so files can be as big as memory allows. Saving is still limited by the system's largest write (`WRITE_MAX`).
- **Keys:**
  - arrows, Home, End, Page Up and Page Down to move
  - Backspace and Delete
  - Tab inserts a tab, or spaces if set
- **Selection:** in text, Ctrl-Space starts selecting and moving the cursor extends it. (Shift-arrows arrive in too many different ways over a terminal; the Pi keyboard can add them later.) In graphics, use Shift-arrows or drag with the mouse.
- **Undo and redo:** many levels, grouped by word.
- **Options:** word wrap, line numbers, read-only, tab width.
- **The Scrap:** cut, copy and paste go through one Toolbox clipboard (the IIgs called this the Scrap Manager). For now it's per program. A system-wide one that works between programs comes later, as a kernel or service job.
- **UTF-8 text:** £ and é count as one character each. Wide characters (emoji, Chinese) take two cells.

### Standard File

Open and Save dialogs, like the IIgs Standard File tool, so every program picks files the same way.

```c
bool tb_open_file(const char *prompt, const char *types, char *path, usize max);  /* types: "TXT,MD" */
bool tb_save_file(const char *prompt, const char *suggested, char *path, usize max);
```

- These show a folder's contents (only the listed types, plus folders) and let you go into folders and back out with `..`. `Home` and the disks appear at the top.
- Save asks before replacing an existing file, using a Caution alert.

## What text ignores or simplifies

| Feature | In text |
| --- | --- |
| Pictures and icons | Left out, or shown as their text alternative |
| Fonts, sizes, bold and italic | One font. Bold shows as bright; italic and sizes are ignored |
| Colours | The six rainbow colours, greys, black and white. Others go to the nearest |
| The mouse | Ignored. Everything has keys |
| Several windows on screen | Front window only; the Window menu switches |
| Moving, resizing, zooming, auto-hide | Ignored. Windows fill the screen; floating ones are centred |
| Drag and drop | Ignored |
| Tooltips | Shown in the info bar instead |
| Smooth scrolling and animation | Jumps straight to the end result |

A program can ask with `tb_has(TB_FEATURE_PICTURES)` and similar, but it never has to.

## The text back end

- Built on what libgs already has: `gs_full_screen`, `gs_screen_size`, `gs_move_to`, `gs_clear_screen`, `gs_show_cursor` and `gs_get_key` with its `GS_KEY_` values.
- **Draws through a screen grid:** it keeps a grid of cells (character plus colour) and sends only the cells that changed. This matters over a serial line, where redrawing the whole screen is slow.
- **Ctrl-L and shell switches** clear the screen and resend the whole grid.
- **Size changes:** it reads the size with `gs_screen_size` at start and after each redraw, and sends `TB_EVENT_RESIZE` if it changed.
- **Look:** it uses the same colours and box-drawing style as today's task menu, so the two look alike.

## The graphics back end (Phase 4)

This isn't designed yet, on purpose. It will depend on how the desktop's window server works. The rule is just that every `tb_` call above must have an obvious graphics meaning. Anything that only makes sense in text, such as the key bar, gets a sensible graphics form, here a strip at the bottom of the window.

## Moving Ctrl-T onto the Toolbox

Once the Toolbox has floating windows, tabs, lists, bars and alerts, the task menu is rewritten on top of it:

- It becomes a floating window with three tabs: Tasks, Shells and Activity.
- Each list uses the List control, with columns. The bars use the Bar control. "Stop?" uses a Caution alert.
- It must still grab the screen first (`GS_CONSOLE_GRAB`), so it sits over whatever is showing, and give it back afterwards.
- In Phase 4 the same program becomes the Task Manager window on the desktop, as in the design notes.

## Build plan

Each step ends with something to try in QEMU.

1. **Screen grid and Event Manager:** the grid, change-only drawing, the event loop, Ctrl-L and resize. Test with a small demo program.
2. **Window Manager:** a full-screen window with the rainbow strip, title, info bar and key bar, plus floating windows.
3. **Menu Manager:** the menu bar, menus, shortcuts and the reserved-key check.
4. **Control and Dialog Managers:** buttons, check boxes, radio buttons, text fields, lists, tabs, bars and alerts.
5. **Move Ctrl-T onto the Toolbox.** This is the first real program, and proves the design.
6. **TextEdit:** gap buffer, cursor, scrolling, selection, undo, find and the Scrap.
7. **Standard File:** the Open and Save dialogs.

After step 7, everything the editor needs is ready.

## For Paul to decide

1. **Name:** the "Toolbox", after the IIgs, or the "toolkit"? The prefix would be `tb_` either way.
2. **Opening menus in text:** Esc, as proposed above, or another key? Over a terminal, F10 and Alt aren't reliable.
3. **Selecting text in text mode:** is Ctrl-Space as the "start selecting" key all right?
4. **Several windows in text:** is front window only, with a Window menu, all right? The alternative is Turbo Vision-style overlapping boxes, which is more work.
