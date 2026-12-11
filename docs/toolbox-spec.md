# GS/OS 64 Toolbox: specification

5 Dec 2026 · Draft 2: Paul's decisions added; steps 1 to 7 built (version 0.8), then the last gaps: polite quit, disposing, greyed-out controls, the new look, and timers during dialogs

The Toolbox is GS/OS 64's library for programs with windows, menus and dialogs. A program is written once against the Toolbox. Run in the CLI, it appears in text. Run on the desktop (Phase 4), it appears as real windows. The name and the way it's split into managers come from the Apple IIgs Toolbox.

## The rules

1. **Write once.** Every Toolbox call works in both the text and the graphics version. A program never checks which one it's in unless it wants to.
2. **Text is a cut-down version.** Anything only the desktop can do (pictures, the mouse, resizing, several windows side by side) is accepted in text and quietly ignored or simplified. Nothing fails because it's in text.
3. **The Toolbox draws, not the program.** The program says what's there (a window with this title, a menu with these items, this text). The Toolbox keeps it and redraws it whenever needed: after Ctrl-L, after switching shells, after an alert closes. Programs never redraw by hand.
4. **Everything works from the keyboard.** The mouse is an extra, never the only way to do something.
5. **Measure in text cells.** Positions and sizes are in rows and columns of text, counted from 0 at the top left. The graphics version turns them into pixels using the font size. This suits text-heavy programs like the editor.
6. **One Toolbox program per shell.** In text, a Toolbox program has the whole screen. To run a second one, open another shell (Ctrl-E). `tb_start` says so if you try. A program can still have several windows of its own.
7. **Grow it as needed.** Build what the editor and the task menu need first. Add more when Phase 4 shows what the desktop needs.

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
- `tb_start()` takes over the screen and picks the back end; `tb_end()` gives the screen back. Until Phase 4 it's always text. In Phase 4, a program started from the desktop gets graphics, and one started from a shell gets text.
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
    case TB_EVENT_QUIT:    /* logout or shutdown: ask "Save changes?", then
                              do nothing to quit, or tb_cancel_quit() */ break;
    case TB_EVENT_FRONT:   /* e.window came to the front (the Window menu) */ break;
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
| `TB_EVENT_RESIZE` | A window changed size: on the desktop, `window` was resized with its grip (`rows`, `columns`: its content's new size); in text, the terminal did |
| `TB_EVENT_QUIT` | The system asks the program to end (logout, shut down, restart). See Polite quit below |
| `TB_EVENT_FRONT` | The user brought a window to the front with the Window menu, or (on the desktop) with a click |
| `TB_EVENT_SELECT` | A list's highlight moved (`control`, `item` = the row), so a sidebar can show its panel at once. Return on the row is still `TB_EVENT_CONTROL` (added 5 Dec 2026 for System Settings) |
| `TB_EVENT_COLUMN` | A click on a list heading enabled with `tb_list_clickable_headers`. The event gives the list in `control` and the zero-based column in `item`. The program sorts its data and calls `tb_list_set_sort` to show the direction. |

`tb_list_double_click(list, true)` makes a click select an item and requires two consecutive clicks on the same item within 500 ms for mouse activation. It works in the detail list and icon grid. The window server reports the click that raises a window as `WS_FOCUS_CLICK`. An opted-in list can remember it as the first click of the pair. Return still gives `TB_EVENT_CONTROL`.
| `TB_EVENT_TIMER` | A timer the program set has gone off (the task menu refreshes once a second) |
| `TB_EVENT_MOUSE` | Graphics only: a click the Toolbox didn't handle itself |

- Redraws are handled inside the Toolbox and never reach the program. This includes `GS_KEY_REDRAW` (Ctrl-L) and coming back to the front after a shell switch.
- `tb_next_event` returns false when the program should end (after `tb_quit()`).
- Keys come as `GS_KEY_` values from libgs, with `GS_KEY_SHIFT`, `GS_KEY_CTRL` and `GS_KEY_ALT` added when the terminal says they were held (Shift-Left, Ctrl-Page Up and so on). Ctrl-Space is `GS_KEY_CTRL_SPACE`.
- Quitting: `tb_quit()` ends the loop; `tb_cancel_quit()` says no to a request to quit (the system's, or the person's Quit, below).
- Timers: `tb_set_timer(ms, repeat)` returns a number; `TB_EVENT_TIMER` says which one went off. `tb_stop_timer` stops one.
- A time limit can be given instead of `TB_FOREVER`; if it runs out, the event is `TB_EVENT_NONE`.
- **Held keys (7 Dec 2026, for games).** `tb_key_held(usb)` says whether a key is down now, by its USB number (`GS_USB_...` in `keyboard.h`; letters are 0x04 for A to 0x1d for Z), so it's the same key on any layout. The window server sends the front window `WS_KEY_UP` when a key is let go; the Toolbox keeps the rest. All keys count as let go when the window goes to the back. Always false in text. Keys still come as `TB_EVENT_KEY` too. Modifier keys (Shift, Ctrl, Alt, the system key) aren't tracked, as they never come as keys.
- **Polite quit (`TB_EVENT_QUIT`, built after 0.8).** At logout, shutdown and restart the system asks Toolbox programs to quit before stopping them, so the editor can ask "Save changes?" (Paul's decisions, 5 Dec 2026):
  - The program gets `TB_EVENT_QUIT`. To quit, it does nothing more (or calls `tb_quit()`): the next `tb_next_event` returns false. To say no, it calls `tb_cancel_quit()`, and the logout or shutdown is called off with a line saying which program cancelled it.
  - While an alert or dialog is up, the program has as long as it needs (the Toolbox tells the system it's asking the user). Otherwise it gets 5 seconds, then it's stopped.
  - A request that comes while an alert or dialog is up is held and handed out when it closes.
  - Ctrl-T's Stop never asks: it's the force quit for stuck programs.
  - Only programs that listen are asked: `tb_start` listens for its program (`tb_start_popup` doesn't). Programs that don't listen are stopped at once, as before.
- **Quit is the Toolbox's, in every program (Paul's choice, 9 Dec 2026).** Ctrl-Q in text and the system key and Q on the desktop, the same everywhere, with nothing for a program to add.
  - The Toolbox puts a line and **Quit** at the bottom of the first menu on each window's bar (File in most programs, Game in the games). A window with no menus gets a **File** menu holding only Quit. The program's own menu is never changed: `bar_menus` in `menu.c` shows a copy with Quit added (`first_menu`), as it makes the Window menu on the fly, so item numbers stay the program's.
  - Choosing it gives `TB_EVENT_QUIT` with `how` `TB_QUIT_PERSON` (the system's requests are `TB_QUIT_SYSTEM`), so a program handles both one way: ask "Save changes?", then do nothing to quit or `tb_cancel_quit()` to stay. Only the system's request is answered, and only it keeps the program's windows to reopen at the next login (`asked_by_system` in `event.c`).
  - Q is the Toolbox's: an item given it gets no shortcut, and `tb_end` warns. Every program's own Quit item came out at the same time (GS Edit, System Settings, Log Viewer, Scout, the Tinker Workshop, Oceanus, Ratbags, Little Foxcroft, Rex Rocket and `tbdemo`), each already handling `TB_EVENT_QUIT` the same way.
  - `tb_allow_quit(false)`: no Quit, for a program the person mustn't quit. Scout, when login starts it as the desktop.
  - **GS/Term has Quit too** (Paul, 9 Dec 2026: no exceptions). The system key and Q quits GS/Term; Ctrl-Q goes to the shell and what runs in it, as every Ctrl key does in a terminal window, so the two never cross. Quit closes every shell, asking first if there are several ("Close 2 shells?", as its close box does; Cancel is the default), so login doesn't start it again. In CLI mode, closing the last shell logs out, as `exit` there does. Tested in QEMU with a screen, CLI mode: `gsedit` in GS/Term, Ctrl-Q quit GS Edit and left GS/Term; with two shells, the system key and Q asked "Close 2 shells?"; Esc kept both; Close closed both and logged out to the login screen.
  - Solitaire isn't a Toolbox program (it draws its own window and bar), so it keeps its own Quit.
  - Tested in QEMU, in text: a Tinker program with no menus showed File with Quit ^Q, and Ctrl-Q ended it; GS Edit's File menu ended in a line and Quit ^Q; Ctrl-Q with a change asked "Save the changes?", Esc stayed; logout from another shell asked the same, Cancel kept the session going; then Ctrl-Q and Don't Save quit. Not yet tested on the desktop.

### Window Manager

```c
tb_window *tb_new_window(const char *title, int rows, int columns, int flags);
void tb_set_title(tb_window *w, const char *title);
void tb_set_info(tb_window *w, const char *text);      /* the info bar under the title */
void tb_set_key_bar(tb_window *w, const char *keys);   /* "^S Save  ^O Open  ^Q Quit" */
void tb_show_window(tb_window *w);                     /* bring to the front */
void tb_close_window(tb_window *w);                    /* hide it; it can be shown again */
void tb_dispose_window(tb_window *w);                  /* free it, its controls and their text */
void tb_content_size(tb_window *w, int *rows, int *columns);
tb_window *tb_front_window(void);                      /* the one keys go to */
```

Flags: `TB_WINDOW_CLOSE`, `TB_WINDOW_FIXED_SIZE`, `TB_WINDOW_FLOATING` (a small box over others, like the task menu) and `TB_WINDOW_AUTO_HIDE`.

`tb_new_desktop()` opens the session's fixed, frameless desktop layer beneath ordinary windows. It uses the usual controls and events. The window server draws the layer before the window stack and routes clicks on exposed parts to it. The call returns NULL in text mode.

**Resizing on the desktop** (Paul's choices, desktop-spec questions 38 to 42, built 6 Dec 2026). Every ordinary window can be resized with its grip, a whole cell (8 by 16 points) at a time; floating windows, dialogs and windows made with `TB_WINDOW_FIXED_SIZE` keep their size. Controls made with 0 rows or columns stretch to fill, so programs need do nothing; each resize gives `TB_EVENT_RESIZE`. A window can't be made so small that any control, shown or hidden, no longer fits in full (hidden ones count, so a program showing one panel at a time, like System Settings, fits every panel); stretching controls keep about 4 rows by 10 columns. `tb_set_size_limits(w, min_rows, min_columns, max_rows, max_columns)` replaces that with the program's own (content cells; 0 the usual; ignored in text). `TB_WINDOW_ZOOM` and `TB_WINDOW_RESIZE` are gone: no program used them, and every ordinary window now resizes (and can be tucked away, below).

**Tucking away on the desktop** (Paul, 10 Dec 2026; it replaced zooming, desktop-spec questions 13, 42 to 51). Every window that resizes has a green tuck box; dialogs, floating windows, alerts and `TB_WINDOW_FIXED_SIZE` windows have none. Tuck puts the window away into the switcher at the bottom of the screen, keeping its size and place; choosing it there brings it back. Never called minimise. Zoom, which switched between two sizes, is gone, and `tb_set_zoom_size` with it. On the desktop the Window menu shows whenever the front window resizes: Tuck Away (the system key and M) first, then Full Screen, then a line and the list of windows if there's more than one. In text the Window menu is unchanged: no Tuck Away, and only with more than one window. Programs get `TB_EVENT_RESIZE` as for the grip. A window's place and size are kept in `Home/Settings/Windows.ini` by the window server, so a program's first window reopens as it was left.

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

- **In text:** the front window fills the screen. Other windows of the same program wait behind it, and a Window menu, added automatically in text only, switches between them (Paul's decision). A floating window is a centred box with a border, drawn over whatever is behind it.
- **In graphics:** this is the window from the design notes, with rainbow pinstripes, the title in a gap, a red close box, a blue full-screen box, a green tuck box, the info bar, auto-hide and a resize grip. The key bar shows as a strip along the bottom of the window.

### Menu Manager

```c
tb_menu *tb_new_menu(const char *title);
int  tb_add_item(tb_menu *m, const char *text, int shortcut, int flags);  /* returns the item number */
void tb_add_separator(tb_menu *m);
void tb_set_item(tb_menu *m, int item, int flags);    /* enable, disable, tick */
int  tb_get_item(tb_menu *m, int item);               /* its flags */
void tb_set_menu_bar(tb_window *w, tb_menu **menus, int count);
void tb_dispose_menu(tb_menu *m);                     /* free it; it leaves every bar */
```

Item flags: `TB_ITEM_DISABLED` and `TB_ITEM_TICKED`.

- **Shortcuts** are a letter. On the desktop they use the system key (Command, or the Pi key) and show as the tiny disk badge. In text they use Ctrl and show as `^S`.
- **Reserved in text:** Ctrl-T, Ctrl-N, Ctrl-E (the system's), Ctrl-L (redraw), Ctrl-Space (the menu bar), Ctrl-H, Ctrl-I, Ctrl-J and Ctrl-M (a terminal sends these for Backspace, Tab and Return; Ctrl-J is the newline byte, which arrives as Return). A shortcut on one of those still works on the desktop but has no text shortcut, and shows no `^` in the menu. The Toolbox notes each one when the menu is made and prints the warnings when the program ends (`tb_end`), since the screen is in use until then.
- **Opening the menu bar in text:** Ctrl-Space opens it with the first menu dropped down (Paul's decision). Left and Right move between menus, Up and Down between items (skipping separators and disabled items, and wrapping round), Home and End go to the first and last, Return chooses, and Esc or Ctrl-Space closes. Typing a menu's first letter jumps to that menu. A shortcut works while a menu is open too.
- **Choosing** gives `TB_EVENT_MENU` with `menu`, `item` (the number `tb_add_item` returned; separators take a number too) and `window`.
- **While a menu is open** it takes every key, but timers still go off, so a clock behind it keeps ticking. A menu taller than the screen scrolls, with small arrows on its frame.
- **The Window menu (text and the desktop; on the desktop since piece 3 step 3, Paul's choice B):** added at the end of the bar when the program has more than one full-screen window showing. It lists them in the order they were made, ticks the front one, and choosing one brings it forward. The program gets `TB_EVENT_FRONT` with `window`, so it can update its menus and marks for that window (Paul's decision, 5 Dec 2026: like the Mac's activate event; not sent for the program's own `tb_show_window`, which it already knows about). `tb_front_window` also says which is in front.
- **The bar only appears** on a full-screen window that has menus or a Window menu. Floating windows have no bar.
  - On a Mac, macOS can use Ctrl-Space to switch keyboard input sources, and then Terminal never sees the key. Checked on Paul's Mac (5 Dec 2026): with those shortcuts off, Ctrl-Space works in QEMU. On other Macs, turn them off in System Settings > Keyboard > Keyboard Shortcuts > Input Sources.
- **The system menu (the disk badge):** in graphics, the desktop adds it. In text, Ctrl-T already does that job.
- **On the desktop (built, piece 3 step 3, 6 Dec 2026):** the window server draws the bar and the menus; the Toolbox describes each window's bar to it (libgs `gs_menus_...` and `gs_window_menus`, which send only what changed) and gets choices back as `TB_EVENT_MENU`, as in text. Ctrl-Space asks the window server to open the bar. Every shortcut works there, reserved letters too, with the system key (or Ctrl-Alt); Ctrl and a letter works as in text. A floating window shows the bar of the window behind it; while a dialog or alert is up, the bar is greyed. See `desktop-spec.md`, "Piece 3, step 3 done".

### Control Manager

Controls sit inside a window's content, placed by row and column.

| Control | Text version | Graphics version |
| --- | --- | --- |
| Button | A block of colour, ` Save `: grey; the default blue; the one with the keys white | GS/OS button; the default has the thick ring |
| Check box | `☑` or `☐`, then the name; the name is a white block while it has the keys | Tick box |
| Radio buttons | `◉` on the one chosen, `○` on the others; the chosen name is a white block while it has the keys | Radio buttons |
| Text field | A dark block, a shade lighter with the keys | Text box |
| Drop-down | A block like a button, ` sam ▾`; opens a small menu under it | Drop-down menu |
| List | Rows with a blue highlight bar, optional columns | Scrolling list with headings you can click to sort |
| Icon grid | The same list | Larger pictures with names underneath, in rows that reflow as the window resizes |
| Tabs | `Tasks  Shells  Activity`, the current one underlined | Tabs along the top |
| Bar | `██████░░░░  60%` | Smooth bar |
| Label | Text | Text, in any font the desktop offers |
| Picture | Left out, or its text alternative | The picture |

```c
tb_control *tb_new_button(tb_window *w, int row, int column, const char *name, int flags);  /* TB_BUTTON_DEFAULT */
tb_control *tb_new_check(tb_window *w, int row, int column, const char *name);
tb_control *tb_new_radio(tb_window *w, int row, int column, const char *names, int flags);  /* "Spaces|Tabs", TB_RADIO_DOWN */
tb_control *tb_new_field(tb_window *w, int row, int column, int columns, const char *text);
tb_control *tb_new_dropdown(tb_window *w, int row, int column, int columns, const char *names);  /* "sam|bob"; 0 columns: fit */
void tb_dropdown_name(tb_control *c, char *out, usize max);   /* the chosen name */
usize tb_get_text(tb_control *c, char *out, usize max);
void tb_focus(tb_control *c);   tb_control *tb_get_focus(tb_window *w);
void tb_enable(tb_control *c, bool enabled);          /* false greys it out */
bool tb_is_enabled(tb_control *c);
void tb_dispose_control(tb_control *c);                /* free it */
```

- **Tab** moves between controls and **Shift-Tab** goes back. In a multi-line text area Tab types, so there Shift-Tab moves on out of it (Paul's decision).
- **Space** presses the focused button, ticks or unticks a check box, and moves a radio set to its next choice. The arrows move a radio set too.
- **Return** presses the focused button, or else the default button (a list or a multi-line text area uses Return itself).
- In a window, each gives `TB_EVENT_CONTROL`; for a radio set `item` is the new choice. In a dialog, see below.
- **The default button:** made with `TB_BUTTON_DEFAULT`. In a dialog with none marked, the last button is the default, as in alerts.
- **A row of buttons:** at row `TB_BUTTON_ROW`, buttons go in a row of their own under the content, right-aligned, in the order made. In graphics the desktop can lay that row out its own way.
- **A radio set is one control** holding all its choices (Paul's decision): its value is the choice that's on, from 0. Across the row, or one to a row with `TB_RADIO_DOWN`.
- **A text field is a one-line TextEdit area** (Paul's decision), made with the `TB_TEXT_SINGLE_LINE` flag. It gets selection, undo, cut, copy, paste and UTF-8 for free. Newlines put into it become spaces; Return, Tab, Up and Down pass on to the window. Tabbing into one selects its text, ready to type over.
- **How controls look in text** (Paul's decision, 5 Dec 2026: square blocks of colour, no brackets): buttons are blocks in dark grey (238) with white words; the default button is blue (38) with black words; the control with the keys turns white with black words; a text field is a darker block (236), one shade lighter (238) with the keys. Alerts' buttons look the same. Check boxes and radio buttons are symbols (☑ ☐ ◉ ○) in light grey, so ones stacked under each other never join into a bar (Paul's choice, 5 Dec 2026); the one with the keys has a white symbol and its name in a white block.
- **Greyed out** (built after 0.8): `tb_enable(c, false)` greys a control out, `tb_enable(c, true)` brings it back, `tb_is_enabled(c)` asks. A greyed-out control is a darker block (236) with dim words (242), Tab skips it, and keys never reach it; if it had the keys, the next control gets them. A greyed-out default button means Return does nothing. Lists, tabs, labels and text areas can be greyed out too. Two colours were added for this: `TB_DARKER_GREY` and `TB_DIM_GREY`.
- **Drop-downs** (built 5 Dec 2026, for System Settings > Apps; Paul's choice, like the IIgs drop-down menus): one control holding its choices, like a radio set. With the keys, Space, Return or Down opens a small menu under it (above it if there's no room), with a tick by the current choice and the highlight blue. Up, Down, Home and End move; a letter jumps to the next name starting with it; Return or Space picks, giving `TB_EVENT_CONTROL` if the choice changed; Esc closes it unchanged; Tab closes it and moves on. With no choices ("") it shows a grey "none" and doesn't open. `tb_set_text` changes the choices and keeps the value if it's still in range. Greyed out and disposing work as for other controls.
- **Picking several list rows from the keyboard** (Paul's choice, 7 Dec 2026, for the Log Viewer's Copy; Toolbox rule 4): in a list with `tb_list_pick_several` on, Shift with Up, Down, Page Up, Page Down, Home or End stretches the pick from where it started (the last row clicked or moved to without Shift), in text and on the desktop, as a Shift-click does. Each move gives `TB_EVENT_SELECT`. Plain arrows still pick just one row.
- **Selected text** is blue with black words while its field or area has the keys, grey when it hasn't (as lists do), and not shown when greyed out.
- A control's value is read and set with `tb_get_value` and `tb_set_value`. For a list, that's the chosen row; for a check box 0 or 1; for a text field, use `tb_get_text` and `tb_set_text`.

### Dialog Manager

```c
int tb_alert(int kind, const char *message, const char *buttons);   /* "Save|Don't Save|Cancel" */
tb_window *tb_new_dialog(const char *title, int rows, int columns); /* then add controls */
int tb_run_dialog(tb_window *d);                                    /* until a button closes it */
```

- **Dialogs** (built in step 4): a centred box like a floating window. The program adds controls, then calls `tb_run_dialog`. It takes every key (no menus or shortcuts) until a button is pressed, and returns that button's number, from 0 in the order made, or -1 for Esc. Check boxes, radio sets and text fields just change; the program reads them afterwards (Paul's decision: the IIgs's `ModalDialog`, cut down so only buttons come back. Returning for any control could be added later as an option).
- The dialog hides again but keeps its values, so it can be run again (Find Next, say). When it's no longer needed, `tb_dispose_window` frees it.
- **Disposing** (built after 0.8; Paul's decisions: the IIgs word "dispose", and menus freed separately):
  - `tb_dispose_window(w)` frees a window or dialog with all its controls and text areas (their text and undo too). Its menus stay, since other windows may share them.
  - `tb_dispose_control(c)` frees one control; if it had the keys, the next control that takes keys gets them. `tb_dispose_text(t)` frees a text area.
  - `tb_dispose_menu(m)` frees a menu and takes it off every window's bar. A menu open on a disposed window closes.
  - Events still waiting that name something disposed are dropped. Pointers to it must not be used again.
  - `tb_close_window` still only hides a window.
- Since the menus are off while a dialog is up, a dialog gives its text fields the Edit keys itself: ^Z ^Y ^X ^C ^V ^A.
- **Timers during a dialog or alert** (Paul's decision, 5 Dec 2026: don't lose ticks): they keep counting, but the program's code doesn't run until the box closes, so a clock behind it pauses. Each timer that went off is handed over once, straight after it closes (a repeating one doesn't come in a burst). Checked in QEMU: `tbdemo`'s clock read 0:00:10 when Find… opened, still 0:00:10 six seconds later behind it, and 0:00:18 within half a second of closing it; the same with an alert. This was already how the Toolbox worked: no code change was needed. A resize while one is up still reaches the program afterwards as `TB_EVENT_RESIZE`.

- **Alerts** come in three kinds, as in the design notes: `TB_NOTE` (blue), `TB_CAUTION` (yellow) and `TB_STOP` (red). Return presses the default button and Esc always cancels. Stop alerts also go to the system log (built 7 Dec 2026, Paul's choice): "Stop alert: <message>", as a warning from the program.
- **In text:** an alert is a centred box with a coloured top strip, an `i`, `!` or `x` sign, the message and the buttons. It beeps with `\a`.
- **In graphics:** the alerts from the design mock-ups, with their beep.

### TextEdit

The editing area. It does most of the editor's work, so other programs (notes fields, the Control Panel) get proper editing for free. Built in step 6; the full list of calls is in `toolbox.h`.

```c
tb_text *tb_new_text(tb_window *w, int row, int column, int rows, int columns, int flags);
bool  tb_text_set(tb_text *t, const char *text, usize len);   /* a file just opened */
usize tb_text_get(tb_text *t, char *out, usize max);          /* returns the whole length */
bool  tb_text_insert(tb_text *t, const char *text, usize len);
void  tb_text_cursor(tb_text *t, usize *line, usize *column);
bool  tb_text_find(tb_text *t, const char *what, int flags);
usize tb_text_replace_all(tb_text *t, const char *what, const char *with, int flags);
void  tb_text_cut(tb_text *t);  void tb_text_copy(tb_text *t);  void tb_text_paste(tb_text *t);
void  tb_text_undo(tb_text *t); void tb_text_redo(tb_text *t);
bool  tb_text_changed(tb_text *t);  void tb_text_saved(tb_text *t);
void  tb_dispose_text(tb_text *t);                       /* free it, its text and undo */
```

- **Size:** 0 rows or columns take the rest of the window and follow its size, which is what an editor wants.
- **Storage:** a gap buffer, which is fast for typing anywhere in a large file. It uses `malloc`, so files can be as big as memory allows. Saving has no limit but the free disk space (safe saving, 5 Dec 2026). A 3 MB, 40,000-line file in QEMU: moving, typing and paging take 10 to 50 ms; replacing 31,000 words takes about 100 ms.
- **Keys:**
  - arrows, Home, End, Page Up and Page Down to move; Up and Down go by screen row, so a wrapped line takes several presses
  - Ctrl-Left and Ctrl-Right by word; Ctrl-Home and Ctrl-End to the start and end
  - Backspace and Delete
  - Tab inserts a tab, or spaces to the next tab stop if set
  - Return, keeping the line's indent if set
  - Undo, cut, copy, paste and find are not keys of TextEdit's own: the program puts them in its menus, with their shortcuts, and calls `tb_text_undo` and so on.
- **Selection:** Shift with the arrow keys, Home and End, the standard way (Paul's decision). libgs reads them in the xterm form most terminals send (`ESC [1;2D` is Shift-Left). A terminal that doesn't send them can't select from the keyboard. In graphics, Shift-arrows or drag with the mouse. Typing replaces the selection.
- **Events:** each change typed gives `TB_EVENT_TEXT`, so the program can show "edited". `tb_text_changed` says if the text differs from when it was set or last saved; undoing back to the saved text counts as unchanged.
- **Undo and redo:** many levels, grouped by word. Past 20,000 changes the oldest are forgotten. Replace All undoes as one step.
- **Find:** selects the next match after the selection, going round to the start. Options: match case, backwards. Ignoring case covers A to Z only, for now.
- **Options:** word wrap, line numbers, read-only, Tab as spaces, auto-indent, tab width, and `TB_TEXT_INFO_BAR`, which keeps the window's info bar showing "Line 3 of 13 · Column 7", or how much is selected.
- **The Scrap:** cut, copy and paste go through one Toolbox clipboard (the IIgs called this the Scrap Manager). For now it's per program. A system-wide one that works between programs comes later, as a kernel or service job.
- **UTF-8 text:** £ and é count as one character each. Wide characters (emoji, Chinese) take two cells. Control characters show as their Unicode picture, such as ␍.
- **Line endings:** TextEdit uses newlines (LF) only. A program that opens a file with CR LF turns them into LF, and back when it saves.

### Standard File

Open and Save dialogs, like the IIgs Standard File tool, so every program picks files the same way.

```c
bool tb_open_file(const char *prompt, const char *types, char *path, usize max);  /* types: "TXT,MD" */
bool tb_save_file(const char *prompt, const char *suggested, char *path, usize max);
```

Built in step 7 (`stdfile.c`). Laid out like macOS (Paul's decision). In the picture, Cancel and Open are the colour blocks described under Control Manager (Open, the default, in blue):

```
┌───────────────────────────────────────────────────────────┐
│ rainbow strip                                             │
│  Open                                                     │
│  Home/Documents                       (the folder, grey)  │
│  Open which file?                                         │
│                                                           │
│  Places          Name                     Type    Size    │
│  Home            ▸ Letters                DIR             │
│  Documents         notes.txt              TXT     2 KB    │
│  Desktop           todo.md                MD      1 KB    │
│  Apps                                                     │
│  ▪ Main Drive                                              │
│                                                           │
│                                    Cancel    Open         │
│  ← Up a folder  → Into a folder  Tab Next  Esc Cancel     │
└───────────────────────────────────────────────────────────┘
```

- **Places** down the left: Home, Documents, Desktop, Apps and the disk (one today; `gs_volume` names it). Moving the highlight shows that place at once. Return or Right moves to the files. The place you're in is highlighted; none is if you're elsewhere.
- **Files** on the right: folders first (marked ▸), then files, A to Z ignoring case. Hidden items aren't shown. An APP package shows as a file, not a folder to go into. Open shows only the listed types (`"TXT,MD"`, any case; NULL or `""` for all); Save shows every file, so you can see what's there.
- **Keys:** Return or Right goes into a folder; Left or Backspace goes up, highlighting the folder you came from. Return on a file opens it (Open) or puts its name in the field (Save). Typing a name's first letters jumps to it. Tab and Shift-Tab move between the field, the places, the files and the buttons.
- **The highlight** is blue on the list with the keys and grey on the other (now true of every list).
- **Where it starts** (Paul's decision): the folder this program last used (an Open or Save that went ahead), or the shell's current folder the first time. Save As on a file with a folder in its name (`"/Main Drive/Users/paul/notes.txt"`) starts in that folder. If none can be read: home, then the disk.
- **The folder line** shows `Home/…` inside your home, as the shell does. The path given back is always the full one, `/Main Drive/Users/paul/notes.txt`, since only the shell knows `Home`.
- **Save:** a "Save as:" field above the lists, starting with the suggested name selected up to its last dot, so typing replaces "notes" and keeps ".txt" (as macOS does). Moving onto a file in the list puts its name in the field.
  - Replacing a file asks first: a Caution alert, "“notes.txt” is already here. Replace it?", with Replace and Cancel (the default).
  - It refuses, with a Stop alert: a blank name, a `/` in it, over 255 bytes, a folder's name, a locked file, a file you have no U access to, and a new file in a folder you have no C access to. (The kernel decides access for real; Standard File checks the same rule first so it can say why.)
  - **New Folder** (Paul's decision) asks for a name, makes the folder and goes into it.
- A folder that can't be read (no R access) gives a Stop alert and you stay where you were.
- Neither call opens or writes the file: the program does that with the path.
- A `|` in a name shows as `¦` in the list (the list uses `|` between its cells); the real name is given back.
- **How it's built** (Paul's decision): `tb_run_dialog` still returns only for buttons. Standard File uses a private hook in the same loop (`tbd_run` in `tb_private.h`) to react to keys and list picks as well.
- **Size:** as big as fits, up to 84 columns by 18 rows of content; the sidebar keeps 16 columns down to a 54-column screen.

## What text ignores or simplifies

| Feature | In text |
| --- | --- |
| Pictures and icons | Left out, or shown as their text alternative |
| Fonts, sizes, bold and italic | One font. Bold shows as bright; italic and sizes are ignored |
| Colours | The six rainbow colours, greys, black and white. Others go to the nearest |
| The mouse | Ignored. Everything has keys |
| Several windows on screen | Front window only; the Window menu switches |
| Moving, resizing, tucking away, auto-hide | Ignored. Windows fill the screen; floating ones are centred. `TB_WINDOW_FIXED_SIZE` and `tb_set_size_limits` change nothing |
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
- **Line wrapping** is turned off while the Toolbox has the screen, so the bottom-right cell can be drawn without scrolling. The kernel turns it back on when a full-screen program ends, even after a crash.

**How drawing works (built in step 1).** The managers keep what's on screen and, when anything changes, paint the whole screen into the grid. The back end compares the grid with what it last sent and sends only the cells that differ. A clock tick or a key press sends about 50 to 150 bytes; a full redraw of a 40 by 120 screen sends about 2,700.

## The graphics back end (Phase 4)

This isn't designed yet, on purpose. It will depend on how the desktop's window server works. The rule is just that every `tb_` call above must have an obvious graphics meaning. Anything that only makes sense in text, such as the key bar, gets a sensible graphics form, here a strip at the bottom of the window.

**Designed 6 Dec 2026 (Paul's decisions, in `desktop-spec.md`, stage 6).** In short:

- A program launched from a shell gets text; one launched in the GUI (`open`, the Finder later) gets graphics. The kernel marks how it was launched; programs never choose.
- Cells stay for placing things (8 by 16 points each); buttons, lists and the rest are drawn properly with Ink; text areas stay in Ada.64 Mono.
- **Built (piece 3 step 2, 6 Dec 2026):** `graphics.c` and `graphics_draw.c`. Launched with `open`, a Toolbox program gets real windows: each shown window is a window on the desktop, drawn through the same drawing calls with Ink; dialogs and alerts are windows of their own, centred over their window and modal for the program; clicks act on controls; only windows whose drawing changed are drawn again. Details, tests and what's not done yet are in `desktop-spec.md`, "Piece 3, step 2 done".
- **Drawing calls (built, piece 3 step 1):** the managers say what to draw through a table of calls (`struct tbp_drawing` in `tb_private.h`: frames, menus, alerts, buttons, choices, drop-downs, list rows and cells, tabs, bars, labels, text areas and their characters). Each back end has its own table: text in `text_draw.c`, graphics to come. Only the back ends know about colours of blocks, symbols, cells or dots.
- The window server draws each window's frame and the menu bar; the Toolbox draws only the inside, and describes its menus to the window server.
- In text, a GUI-only call made while handling a menu choice shows a Note ("This needs the desktop.") and greys that item out.
- **Games (built, GPU step 4, 7 to 8 Dec 2026):** a window can also be drawn by the GPU, through a GPU painter, layers and kept pictures, with frames as fast as the screen shows them (`tb_set_gpu_painter`, `tb_new_layer`, `tb_want_frames`, `TB_EVENT_FRAME`; `userland/toolbox/gpu.c`). The calls are in `toolbox.h`, "Games: drawing with the GPU" and "Games: frames"; how to write a game with them is in `docs/gpu-spec.md`, "Games on the GPU". Since GPU step 7 (8 Dec 2026), each GPU frame also has an Ink canvas the GPU draws (`tb_gpu_frame`'s `ink`), so text and Ink's shapes need no layer. Since 10 Dec 2026 that canvas has the window's Text Size (`zoom`), as the window's own canvas does, so a point is the same on both; and the frame says which window it's for (`tb_gpu_frame`'s `window`). A game counts dots per point with `ink_dots(canvas)`, never the scale alone, and sizes its window from `tb_screen_size` (the screen in the Toolbox's cells, Text Size and all), so it opens at every Text Size.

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

## Decided (5 Dec 2026)

1. **Name:** the Toolbox, after the IIgs. Prefix `tb_`.
2. **Opening menus in text:** Ctrl-Space.
3. **Selecting text:** Shift-arrows only, the standard way. No fallback key.
4. **Several windows in text:** front window only, with a Window menu. And only one Toolbox program per shell: for another, open another shell.
5. **Build order:** TextEdit (step 6) straight after menus, to unblock the editor sooner; then controls and dialogs (step 4), then Standard File (step 7).
6. **Controls and dialogs (step 4):** text fields reuse TextEdit; a radio set is one control; `tb_run_dialog` returns only for buttons; Shift-Tab moves out of a multi-line text area.
7. **Standard File (step 7):** laid out like macOS, with places down the left and a list on the right; starts in the folder last used; a private hook in the dialog loop (the public call is unchanged); Save has a New Folder button.
8. **Polite quit:** a flag per program, set by the kernel; 5 seconds, unless the program is asking the user (then no limit); logout, shutdown and restart ask first, Ctrl-T's Stop doesn't; Cancel calls the whole logout or shutdown off and names the program.
9. **Disposing:** new `tb_dispose_...` calls (the IIgs word); closing still only hides; menus are freed separately, since windows can share them.
10. **The look in text:** buttons and text fields are square blocks of colour, not brackets; check boxes and radio buttons are symbols (☑ ☐ ◉ ○), so stacked ones don't join.
11. **Greyed out:** `tb_enable(c, bool)`; a greyed-out default button means Return does nothing.
12. **Timers during dialogs and alerts:** don't lose ticks; the program's code doesn't run behind a box.

## Build progress

- **Drop-downs, done (5 Dec 2026, after 0.8):** `tb_new_dropdown`, as above. Tested in QEMU in System Settings > Apps: opening, moving, picking, greyed out for a person who can't change the list.
- **New look and greyed-out controls, done (5 Dec 2026, after 0.8):** controls as blocks of colour, `tb_enable`, as above. Tested in QEMU with `tbdemo`: window 1's "Others greyed out" check box greys out Beep, Loud, the radio buttons and a text field (Tab then skips them); View > Text Settings… has a greyed-out Help button that Tab skips; the Find, Save and "Save changes?" boxes in the new look. The AddressSanitizer test from disposing still passes, as does the Dispose Test.
- **Disposing, done (5 Dec 2026, after 0.8):** `tb_dispose_window`, `tb_dispose_control`, `tb_dispose_text`, `tb_dispose_menu`, as above. Tested on Linux under AddressSanitizer with 60,000 random rounds of making, disposing, showing, hiding, keys (menus opened too) and painting: no leaks, no use after free. In QEMU, `tbdemo`'s File > Dispose Test makes and disposes 2,000 dialogs (each with a text area, a 20-row list, a field and a button): free memory is the same before and after. With hiding instead of disposing, each run loses about 42 MB.
- **Polite quit, done (5 Dec 2026, after 0.8):** `TB_EVENT_QUIT` and `tb_cancel_quit`, as above, with the kernel's `GS_CALL_QUIT` and libgs's `gs_quit_programs`. Tested in QEMU with `tbdemo`: logout from another shell (Cancel, then Save through the Save dialog, then Don't Save), shutdown, restart with Esc, an unedited `tbdemo` quitting at once, a listening program that never answers (stopped after 5 seconds), and Ctrl-T's Stop (still instant).
- **Step 7, done (5 Dec 2026), version 0.8:** Standard File (`stdfile.c`), as above. Tested in QEMU with `tbdemo` at 100 by 32, 80 by 24 and 60 by 20: Open from Documents, into and out of folders, type-select, the places, opening a file, Save As (name selected up to the dot), Replace?, New Folder, and the refusals (a `/`, a folder's name, a locked file). Also a folder of 60 files with mixed-case names and one with a `|`, for sorting and scrolling. Ctrl-T and the Find dialog checked again afterwards.
- **Step 4, done (5 Dec 2026):** buttons, check boxes, radio sets, text fields, dialogs (`dialog.c`). Tested in QEMU with `tbdemo`: controls in window 1, Find… (^F), Go to Line… (^G) and View > Text Settings…, at 100 by 32 and 60 by 20. The one-line TextEdit mode was tested with 400,000 random keys and calls on Linux under AddressSanitizer (never a newline, always one line, the cursor always inside the field).

- **Step 6, done (5 Dec 2026):** TextEdit (`textedit.c`), as described above. Tested with 1.2 million random key presses and calls on Linux under AddressSanitizer (after each: the cursor on screen, line counts right; undoing everything gives back the starting text), and in QEMU with `tbdemo`'s third window and a 3 MB file. Ctrl-C was taken off the reserved list (only the shell uses it). QEMU's own key moved from Ctrl-A to Ctrl-] (Paul's decision), so Ctrl-A reaches programs.

- **Step 3, done (5 Dec 2026):** the Menu Manager (`menu.c`): menu bar, Ctrl-Space, arrows, Return, Esc, first letter jumps to a menu, Ctrl-letter shortcuts, ticked and disabled items, separators, scrolling, the reserved-key warning (Ctrl-J added to the list), and the text-only Window menu. `tbdemo` has File, Edit, View and Window menus.
- **Step 2, done (5 Dec 2026):** full-screen windows tested (rainbow strip, menu bar if any, title, info bar, content, key bar), switching between windows with `tb_show_window`, and `tb_front_window()`. `tbdemo` now uses real windows rather than drawing by hand.
- **Step 5 brought forward, done (5 Dec 2026):** Ctrl-T now runs on the Toolbox. Built for it: floating windows, tabs, lists with columns, bars, labels and alerts, plus `tb_start_popup()` for system pop-ups that sit over any shell. Menus, buttons, check boxes, radio buttons and text fields are still to come (steps 3 and 4).
  - Tabs in a window's title bar: place a control at row `TB_TITLE_BAR`.
  - Esc closes a floating window that has `TB_WINDOW_CLOSE`.
  - Alerts: `tb_alert` returns the button pressed, from 0, or -1 for Esc. The last button is the default, so the safe choice goes last ("Stop|Keep"). A button's first letter presses it.
  - The task menu box is now centred, as the spec says, rather than at the top left.
- **Step 1, done (5 Dec 2026):** screen grid with change-only drawing, the Event Manager (keys, timers, Ctrl-L, resize, shell switches), and a `tbdemo` command to try it. Also: Ctrl-Space now reaches programs (it sends a 0 byte, which used to mean "no key"), and libgs reads Shift, Ctrl and Alt with special keys.

## Picking and copying text (9 Dec 2026)

Paul's steer: text works as on any modern system, in every program. His choice: labels and alerts too; list rows stay rows.

- **Text areas and fields** (TextEdit): I-beam, drag, double-click a word, triple-click a line, Shift-click, right-click Cut/Copy/Paste/Select All. Already there. The I-beam's areas (`send_text_areas`, graphics.c) leave out a combo box's mark and a search box's clear button, and while a drop-down's or combo box's list is open over a window that window has none, so the arrow shows over the list (11 Dec 2026).
- **Labels and alert messages** (`userland/toolbox/pick.c`): I-beam over the words, drag, double-click a word, triple-click all of it, Shift-click. Copy with the system key and C (taken before the program's menus, as it was the last thing clicked) or the right-click menu (Copy, Select All). A click anywhere else lets it go. One piece picked at a time. Works in windows, dialogs and alerts.
- **Terminal windows** (`TB_WINDOW_TERMINAL`): the I-beam over the whole window, and presses come as `TB_EVENT_MOUSE`. `TB_EVENT_MOUSE` with `TB_MOUSE_DOWN` now gives the GS_MOD_ keys in `key`.
- **GS/Term:** drag, double-click a word, triple-click a line (a wrapped line counts as one), Shift-click. Edit menu: Copy (greyed with nothing picked), Paste, Select All; the same on a right click. Copying leaves off spaces at row ends and doesn't break wrapped lines. The pick moves up as the text scrolls and goes when the letters under it change.
- `WS_TEXT_AREAS_MAX` is now 30 (fills one letter).
- **Bug fixed:** a double-click in a text area with the mouse held still stretched the pick back to the start. The drag point was left over from an earlier press (`tbw_press_at` now resets it).
- Tested in QEMU (1920 by 1080): GS/Term drag, Copy, right-click menu, double and triple click, Paste; GS Edit double-click; an alert's word picked and copied; the Go to Line label dragged, copied with the system key and C, pasted in its field. Not seen: the I-beam itself (QEMU's screendump doesn't show the pointer).
- **Bug fixed (same day, Paul's report):** in dialogs (Get Info, About boxes, Find and so on) you couldn't drag to pick text in a text area or field; only keys like Select All worked. The dialog loop never passed drags on (`tbw_moved`, `tbw_let_go`), never recorded where a press was (`tbw_press_at`, so Shift-click and the half-letter side were stale), and didn't scroll a pick held past the edge. All three now done in `tbd_run`. Tested in QEMU: About GS Edit, a drag over six lines and a double-click on a word.
- **Text a program draws itself (9 Dec 2026, for Beagle's address bar, Paul's report):** `tb_set_text_spots(w, spots, count)` says where a painter's own text is (up to 8 boxes, in points of the surface), so the pointer is an I-beam over it. Beagle's address pill now works like any text box: the first click picks it all; then a click places the caret, a drag picks, a double click picks a word (stopping at / : . ? & = # @), a triple click all; Shift-click and Shift with the arrows, Home and End stretch the pick. A new Edit menu (Cut, Copy, Paste, Select All) and a right click act on it. Tested in QEMU. Not done: picking and copying text on the page itself (NetSurf needs a clipboard from Beagle for that).

## Windows placed in points (9 Dec 2026)

- **Paul's choices:** `tb_new_window_at(title, width, height, flags)` makes a desktop-only window placed in points, not cells. Its controls are made with `_at` calls, each with its own box (x, y from the inside's top left, width, height): so far `tb_new_label_at` and `tb_new_button_at` (Paul's choice B: buttons and labels first, the other nine later).
  - **No flag:** a separate `_at` call for each thing, because it does something different, and that's what says the window is desktop only (Paul's choice B, and his note that the flag can go).
  - **No mixing:** a points window takes only `_at` controls, a cell window only cell ones; the wrong kind gives NULL (Paul's choice A).
  - **In text:** `tb_new_window_at` gives NULL through `tbx_needs_desktop` (the Note, "This needs the desktop.", during a menu choice; quiet otherwise), and an `_at` call given NULL gives NULL. *Claude's, for Paul to check: this follows the rule every desktop-only call has.*
  - **Resizing:** it keeps the size it was made, with no grip, until `tb_set_size_limits_at(w, min_width, min_height, max_width, max_height)` gives it a smallest (Paul's choice A). Then it resizes a point at a time, and on `TB_EVENT_RESIZE` the program reads `tb_content_size_at` and moves its controls with `tb_move_at` (Paul's choice A). *Claude's, for Paul to check: the event's rows and columns are 0 for a points window, and `tb_content_size` gives 0 there, so there's one way to read its size.*
  - **Points are the Toolbox's own,** as cells are, so Text Size zooms a points window the same way.
  - **Inside:** `tbw_surface` gives every window's size in the Toolbox's own points (a cell window's is whole cells, `TBX_CELL_W` by `TBX_CELL_H`), and `tbw_size_rules` gives either kind's resizing rules, so `graphics.c` has one path for both. Two drawing calls, `label_at` and `button_at`, are graphics only (NULL in text), like `grid_item_at`; the cell `button` now draws through `button_at`. `tbw_click` takes the point too, and finds a points window's controls by it.
  - **Tested in QEMU** with a temporary `pointstest` (not merged): the window, Return and mouse clicks on its default button, resizing bigger with the controls following and down to its smallest, and text giving no window. GS Edit unchanged on the desktop; `make test-tinker` passes. Not done: picking and copying a points label's text. Checked in the code only, not on screen: a cell control is refused in a points window.
- **The other nine controls in points (9 Dec 2026).** Every control now has an `_at` call: `tb_new_tabs_at`, `tb_new_bar_at`, `tb_new_list_at`, `tb_new_check_at`, `tb_new_radio_at`, `tb_new_field_at`, `tb_new_password_field_at`, `tb_new_dropdown_at` and `tb_new_text_at`, each the cell call with a box in place of its row, column and size. A text area moves with `tb_move_at(tb_text_control(t), ...)`.
- **Combo and search boxes in points (Paul's choice, 11 Dec 2026).** `tb_new_combo_at(w, x, y, width, height, names)` and `tb_new_search_at(w, x, y, width, height, list)`, as the cell calls. A combo box's box takes the field's ends, its mark in the last cell; a search box's takes the glass too, so its words start three cells in (`cells_at` in controls.c). Built for Tinker's `newComboAt` and `newSearchAt`; not yet tried in QEMU.
  - **The full box for every one** (Paul's choice 1): x, y, width and height, so `tb_move_at` works the same for all of them.
  - **A list's column widths are in points** (Paul's choice), each down to whole cells inside.
  - **Built all nine together** (Paul's choice 2), tested at the end.
  - **Inside its box a control's lines and letters sit on the Toolbox's cells** (8 by 16 points), counted from the box's left: one line in the middle of the box; a list or text area as many lines as fit; a radio set's choices one to a line with `TB_RADIO_DOWN`. A field's box takes its ends. A click anywhere in the box is on it. *Claude's, for Paul to check: lines are centred up and down; across, the control starts at the box's left and any part of a cell left over is at the right.*
  - **Inside:** every control has an origin, `ox` and `oy`, where its cells count from in points (0, 0 for a cell window's control, whose cells are the window's). The Toolbox's drawing calls (`tb_private.h`) take a new `origin` call, so a points control is painted by the same code as a cell one, from its origin; the scroll pills, the I-beam areas, the drag picture, a drop-down's menu and renaming a list item all count from it too. Finding the control under the pointer is one function for both kinds of window (`on_control`), and the cell within it another (`cell_within`).
  - **A text area is a control** (9 Dec 2026, for Tinker): `tb_text_control(t)` gives the control a text area is (it was private, `tbt_control`), so `tb_set_text`, `tb_get_text`, `tb_enable`, `tb_move_at` and the rest take one as they take any control. `tb_move_text_at`, which did the same, is gone (Paul's choice, 9 Dec 2026): one way to move a control. `tb_control_text(c)` goes the other way (10 Dec 2026, for Tinker's text area options): the text area a control is, or NULL for any other control.
  - **Tested in QEMU** with a temporary `pointsall` (not merged): all nine drawn; clicks on the check box, both radio sets, the tabs and a button; the drop-down's menu opening under it and picking; typing in the field, the password field (dots) and the text area at the place clicked; a list row picked, and the wheel scrolling it with its pill in place; resizing bigger and to its smallest with the list and text area following. System Settings (a cell window) unchanged, its drop-down too; `make test-tinker` passes. Checked in the code only, not on screen: renaming a list item in a points window, and dragging a points list's rows.

## Dots per point (10 Dec 2026)

`tb_window_dots(w)`: dots for one point in a window, its screen's scale times Text Size, as its painters' canvases have (`ink_dots`); 1 in text. For drawing a picture ahead of time at the size it will be shown (Tinker's sprites, docs/tinker-spec.md step 11).

## Layers, three fixes (10 Dec 2026)

For Tinker's layers (docs/tinker-spec.md step 12), in `userland/toolbox/gpu.c`. *Claude's, for Paul to check.*

- **A layer made during a frame can be drawn in it:** it gets its dots when first asked for (`tb_layer_canvas`, `tb_layer_changed`, `tb_draw_layer`) while its window paints. Before, it had none until the next frame, so it drew nothing.
- **A scrolling layer's parts are handed out clear** (`tb_layer_part`): the ring held the dots from before, so a see-through scrolling layer showed old drawing under new. A solid one is drawn over anyway (Oceanus' ground), so it looks the same.
- **`tb_scroll_layer` gives back a `bool`:** false if the layer has no dots (no memory, or no GPU), so nothing will be handed out and the caller draws it another way.

## To do later

- **Combo box: built and tested** (Paul, 10 Dec 2026; tested 11 Dec 2026): `tb_new_combo(w, row, column, columns, "a|b|c")`. A field with the drop-down mark in its right end. Typing opens its names narrowed to those holding what's typed (case ignored, those letters lit in the person's colour); Down or a click on the mark opens it. Up, Down, Return, a click and Esc work as a drop-down's. A picked name becomes the field's words (`TB_EVENT_CONTROL`, `item` its place in the names); anything else can still be typed (`TB_EVENT_TEXT`). `tb_combo_names` changes the names. Drawn from the theme's `combo` piece; in text, a field with ▾ at its end. Tried in Controls Lab. In Tinker as `newCombo` and `newComboAt` (11 Dec 2026; tinker-spec, milestone 2, step 6).
- **Search box over a list: built and tested** (Paul, 10 Dec 2026; tested 11 Dec 2026): `tb_new_search(w, row, column, columns, list)`. A field with a magnifying glass at its left end; as words are typed the list shows only the rows holding them (any column, case ignored), the letters lit. A clear button at its right end, or Esc, empties it. Up, Down, Page Up, Page Down and Return in the box work the list. Row numbers don't change while narrowed: `tb_get_value`, events' `item`, `tb_list_picked` and the `tb_list_set_` calls count every row (the Toolbox keeps all the rows and a map of those shown). Inside the Toolbox it's the other way round: a narrowed list's own clicks, keys and drawing count the rows shown (`tbc_row_picked`, `tbc_row_pick`, `tbc_rows_picked`, `tbc_row_choose` in `tb_private.h`), never the `tb_` calls, which count every row. A one-pick list whose chosen row isn't shown has no row lit (`value` -1, the choice kept in `full_value`); it comes back when the search is cleared. A list that picks several keeps its picks through narrowing, hidden ones too. Not yet for drag and drop or free places. Drawn from `search` and `search-clear`; in text, a field with / at its start. Tried in Controls Lab, whose Find list picks several. In Tinker as `newSearch` and `newSearchAt` (11 Dec 2026; tinker-spec, milestone 2, step 6), where a program, like any other, counts every row.
- **The person's look** (Paul, 11 Dec 2026; `look.c`): `tb_theme_name(kind, out, size)` gives the chosen theme of a kind (`TB_THEME_CONTROLS`, `TB_THEME_TITLE_BAR`, `TB_THEME_POINTERS`), its name in `System/Themes`, or `None` for the built-in look; `tb_look_light()` is true when Light or Dark is Light. Read from System Settings each call (`GS_SET_CONTROLS_THEME` and the rest, settings.h), with the same defaults the window server and the Toolbox use. For a program that draws its own and wants to match. In Tinker: `getControlsTheme`, `getTitleBarTheme`, `getPointerTheme`, `isLight`.
- **Tab order set by hand** (Paul's choice, 10 Dec 2026): a Toolbox call so a program can set the order Tab moves through its controls. Today it is the order they were made (`next_control` in `window.c`), and that stays the default. The call's shape is still to decide.

## Clicking a button (Paul, 10 Dec 2026)

As on a Mac: a button lights up while the mouse is held on it, and fires when let go over it. Slide off before letting go and nothing happens. A quick click is shown pressed for 90 ms before it fires, so it's seen. Under the pointer a button lightens a touch (the window server's `WS_POINTER`). Return and Space still press at once. Windows, dialogs and alerts all work this way (`window.c`, `alert.c`).

## The text cursor (11 Dec 2026)

Paul: every program drew its own text cursor, each a bit differently. As on macOS (AppKit's text views draw it for free; one blink setting), the Toolbox owns it. Paul's scope: the checkerboard is the standard, but a program may draw its own; this step is the Toolbox, its controls and one call, and Tinker reaching it. Other programs move over later.

**Found before changing anything (11 Dec 2026):**

| Where | Look | Blink |
|---|---|---|
| GS/Term | U+F814, Ada.64 Mono; colour by ESC ] 12 (admin gold) | 250 ms, lit while text arrives |
| Toolbox text controls (graphics) | U+F814, Ada.64 Mono, always white | 500 ms, lit when moved |
| Toolbox in text, GS BASIC | the terminal's own cursor | the terminal's |
| Login window and setup | U+F814, Ada.64 | 250 ms, lit on each key |
| Startup screen | U+F814 after "GS/OS 64" | 250 ms |
| Foxcroft's parser line | gold U+F814 (a box without it) | 450 ms, not lit while typing |
| Oceanus title | an orange box | 400 ms, lit while the story types |
| Little Code Person's bubble | U+F814 in Woz.40, copied by hand | 250 ms, lit while he types |
| Beagle's address bar | a thin blue line | none |
| Web pages in Beagle | NetSurf's thin line | NetSurf's |

**The design.** Every choice here is *Claude's, for Paul to check*, unless marked Paul's.

- **The look:** the Apple IIe's checkerboard, U+F814 (Paul's), in the text's own font and size, so it matches the letters beside it. A font without U+F814 gets Ada.64's at the same size.
- **The blink:** lit while typing, then blinking (Paul's). Lit for one blink after the last key or move, then on for one blink and off for one. Every cursor keeps time with GS/OS's uptime, not its own start, so all cursors in all programs blink together.
- **The setting:** `cursor blink = 250` in the person's `System Settings.ini` (`GS_SET_CURSOR_BLINK`, settings.h): milliseconds lit, then the same dark (Paul's: 250 ms, today's). 0 means it never blinks. Read when a program first asks, and again when Appearance saves (`WS_LOOK_CHANGED`, as the controls theme is), so a change shows at once in every desktop program (11 Dec 2026, *Claude's, for Paul to check*). The login window and startup screen run before anyone logs in, so they always have 250.
- **The colour:** the program's, given with each call: the text's colour, so the cursor suits Light and Dark. The Toolbox's text controls now use their text's colour (they were always white). GS/Term's admin gold stays.
- **Who owns what:** the program says where (the point the next letter would start at, on the text's baseline), in which font, size and colour, and whether it shows at all (only where the keys go: macOS shows it in the front window). The Toolbox owns the look, the blink and redrawing it when it blinks.
- **Drawing your own** (Paul's): a program may draw any cursor it likes. `tb_cursor_lit` and `tb_cursor_typed` keep it blinking with everyone else's.
- **In text** there's no canvas: `tb_draw_cursor` draws nothing, the terminal shows its own cursor.

```c
/* The system's text cursor: U+F814 in `font` at `size` points, its
 * baseline at y, starting at x, in colour, if it's lit now. Gives back
 * its width, lit or not. Call it from a painter: the Toolbox then
 * redraws it as it blinks. */
float tb_draw_cursor(struct ink_canvas *c, float x, float y, struct ink_font *font, float size,
                     u32 colour);
float tb_cursor_width(struct ink_font *font, float size);
void  tb_cursor_typed(void);   /* text was typed or arrived: keep it lit */
bool  tb_cursor_lit(void);     /* in its lit half now (for a cursor of your own) */
u64   tb_cursor_wait(void);    /* ms until tb_cursor_lit changes; TB_FOREVER if never */
```

- **Redrawing as it blinks:** a painter that draws a cursor needs no timer. Each window remembers the box its last cursor took (in dots). When the blink turns, a window drawn only by its painter is asked for that box again (`tb_redraw_part`), so only the cursor is drawn and shown; a window with controls or a GPU painter is drawn whole. A window whose painter drew no cursor in its last whole paint is left alone.
- **The Toolbox's own text controls** now use the same clock and setting (`graphics_draw.c`): a key a text area or field takes (Delete too, which doesn't move the cursor) counts as typing, as does moving the cursor.
- **Every program moved over** (Paul, 11 Dec 2026: "fix everything up"). Every choice here is *Claude's, for Paul to check*.
  - **GS/Term** (so GS BASIC and Toolbox programs in text too): text arriving calls `tb_cursor_typed`, and it draws its own U+F814 (it mixes letters itself, the gold admin cursor included) while `tb_cursor_lit`. Its 250 ms count is gone. One `typed` per program, so text arriving in one shell keeps every shell's cursor lit for a blink.
  - **The login window and first-start setup:** `tb_draw_cursor` in the password and setup fields, `tb_cursor_typed` on each key, and they wake for `tb_cursor_wait`. The CLI picture in setup keeps a still cursor: it's a picture of a prompt, not a place to type.
  - **The startup screen:** comes up lit (`tb_cursor_typed`), then blinks on `tb_cursor_lit`.
  - **Beagle's address bar:** the checkerboard in the bar's font and text colour, over the letter after the caret, in place of the thin blue line. A move or a change counts as typing. The Toolbox redraws it as it blinks (Beagle's own blink timer isn't needed).
  - **Foxcroft's parser line:** `tb_draw_cursor` in gold, lit while she types; its 450 ms count and its box for a font without U+F814 are gone (the Toolbox's Ada.64 does that).
  - **Oceanus's title:** its log is in the game's own 5 by 7 letters, so the cursor is the checkerboard in those letters (every other dot of a letter's box, `ti_cursor`), lit while the log types, then blinking on `tb_cursor_lit`. Its 400 ms count is gone. "Click or press space to begin" still flashes at its own pace: it's a prompt, not a cursor.
  - **Little Code Person's bubble:** `drawCursor` (tinker-spec, step 17).
  - **The lock screen** (the screen saver's password box, `savers/saver.c`; Paul's report: it had the wrong cursor, a thin line blinking every 500 ms): `tb_draw_cursor` in Ada.64 at 13 points, as the login window's, lit on each key. Seen in QEMU, blinking, after the saver locked the screen.
  - **System Settings, Appearance:** a Cursor drop-down (Paul's choice A): Steady (0), Slow (500 ms), Normal (250) and Fast (125). A number put in the file by hand shows as the nearest.
  - **A redraw fix** (`graphics.c`): a painter's cursor box was cleared only by a whole paint, so a cursor that went away in a part (Beagle's, when the address is left) was still drawn again at every blink. Now a part that takes in the whole box clears it first; the painter adds it back if it's still there.
  - **Left as they are:** NetSurf's own caret in web pages (a third-party part), and the Workshop's pictures of controls.
  - **Tested** in QEMU (TCG, 1920 by 1080): the login window's cursor blinking; GS/Term beside `Cursors`' field, 24 screenshots 80 ms apart, the same rhythm (GS/Term about 100 ms behind under TCG, as it draws more); Foxcroft's gold cursor lit while typing "look", then blinking; Oceanus's checkerboard blinking after the log; Beagle's blinking in the bar; the drop-down in System Settings. *Not tested:* the Mac (hvf), choosing Steady or Fast and seeing it change at once, the startup screen (it's gone before a test can look), first-start setup.
- **Tested** (11 Dec 2026), in QEMU on the desktop, 1920 by 1080, with Tinker's `Cursors` (tinker-spec, step 17): five painter cursors and a field's blinking in step across two windows; lit while typing; the leak loop. A field's cursor drawn in its text's colour. Every Tinker test program still builds (`glowspeed` didn't before this change either: it can't find `Him`). *Not tested:* the Mac; Light; a font without U+F814; a GPU painter's cursor; changing the setting.
