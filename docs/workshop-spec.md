# Tinker Workshop: specification

10 Dec 2026 · Draft 1, for Paul's review

Tinker Workshop is where people make GS/OS apps in Tinker. You draw your windows, write the code beside them, watch the app run live, and step through it when it goes wrong. It's GS/OS's answer to Visual Basic 6, with the feel of a modern editor like VS Code.

The look is in the mockups: `docs/workshop-mockups/c-split.html` and `c-flow.html` (open them in a browser).

## Paul's choices

| Question | Choice |
| --- | --- |
| What it's written in | Tinker itself, not C. It proves the language can build real tools (10 Dec 2026) |
| The look | Mockup C, "Split": controls on the left, code in the middle, the app running live on the right with the Inspector under it (10 Dec 2026) |
| Looks like GS/OS | Real GS/OS windows: the rainbow pinstripe title bar, close box, zoom box, dark greys and the six rainbow colours, from `docs/designs/03-window.svg` (10 Dec 2026) |
| Run and debug | In a toolbar under the title bar, never in the title bar. Run, Debug, Pause, Stop, Step over, Step in, Step out, and stop points (10 Dec 2026) |
| Wires | Not the main editor. A **Flow** tab that maps how the app works, as a picture to help (10 Dec 2026) |
| Inspector | Yes, always there for the picked control (10 Dec 2026) |
| Code for one control | A tab that shows only the picked control's code. Double-clicking a control with the full code open jumps to its code (10 Dec 2026) |
| Libraries | Tinkle files (TNKL) are part of a project, beside the program (TNKR) (10 Dec 2026) |

## The window

One big Workshop window, laid out from left to right:

1. **Controls.** One tile for each Toolbox control, each a small drawing of the real thing: Label, Button, Default button, Tick box, Radio set, Text field, Text area, Drop-down, List, Icon grid, Tabs, Bar, Picture, Ink canvas, Timer and Menu. Drag one onto the live app, or double-click it to add it to the picked window.
2. **Code.** The project's files in tabs, with Tinker colouring and line numbers. Two views, switched by a tab above the code:
   - **All code:** the whole file.
   - **This control:** only the picked control's code: the line that makes it, its settings, and its handlers, wherever they are in the project. Edits here change the real file.

   Double-clicking a control in the app jumps to its code: in All code it scrolls to the line that makes it, in This control it's already there.

   A console under it shows build messages, `print` output and problems; clicking a problem jumps to its line.
3. **The app, live.** Three tabs:
   - **Live:** the program running as you type. Clicking a control picks it and jumps to the line that made it.
   - **Flow:** the map (below).
   - **Design:** the window frozen, for dragging and resizing controls without the program reacting.
4. **Inspector,** under the app: the picked control's name and kind, its settings (text, place, size, colour, font, alignment), and its events. "Line 9 →" jumps to where it's made.

**The toolbar** under the title bar: Run, Debug, Pause, Stop, the three steps, the stop point count, and on the right where you are (Live, the file, Saved).

## Code and design stay one thing

There is no hidden form file, as VB had. **The code is the design.** A control dragged on adds a line such as:

```
let total = newLabelAt(win, 120, 36, 60, 56, "4");
```

Moving or resizing it in Design changes the numbers in that line. Changing the line moves the control. The Inspector edits the same line, or the `set…` calls just under it.

So a Workshop project is a normal Tinker program. It builds with the `tinker` command and opens in GS/Edit too. Nothing is locked into the Workshop.

*Claude's, for Paul to check:* the Workshop only understands the lines it can read back (`newXAt` with plain numbers and text). A control made in a loop, or with worked-out numbers, still runs and shows in Live, but Design won't let you drag it. The Inspector says why.

## Projects and Tinkle files

A project is a folder holding one program (TNKR) and any number of Tinkle files (TNKL), the libraries. The Tinker rules still hold: a Tinkle file may hold only `function`, `type`, `const` and `export`, so windows and controls are made in the program, and handlers and helpers may live in a Tinkle file.

- **The file tabs** show both kinds, each with its own mark. **File > New Tinkle File** adds one and its `import` line.
- **This control** and **Flow** follow a handler into whichever file it's in. `onClick(more, addOne);` with `addOne` in `Counting.tnkl` shows `addOne` in This control and in Flow, labelled with its file.
- **Stop points** work in Tinkle files as in the program.
- **The Controls palette** can't drop a control into a Tinkle file: the code view says so and offers the program.
- A Tinkle file shared by several projects is opened where it is, not copied.
- **The Workshop's own source comes with GS/OS** (Paul's choice, 12 Dec 2026), in `/Common/Tinker/Workshop`, for everyone to read, copy and play with. Everyone can read it; every file is locked, so nobody writes over it, admins included. A copy isn't locked, so it can be changed and built. The Makefile's disk step puts it there from `userland/apps/workshop`.
- **The Mac's Tinker projects go on at every start** (12 Dec 2026): `make run` runs `tools/sync-projects.sh`, which copies each project in `tinker/games/` to `Users/paul/Documents/Tinker/Projects/NAME` (only what changed on the Mac). project.info keeps the version GS/OS has; a file changed in GS/OS is kept and named, never written over.

### The project folder (Paul's choices, 11 Dec 2026; not built yet)

Every project has the same layout, tidy like a TypeScript project. File names are lowercase. The layout, and how a project's code is written, are in `docs/tinker-best-practice.md` ("The project folder"), the one place they're kept (12 Dec 2026).

```
# project.info
name = Space Rocks
id = 7f3a9c21e4b05d88
version = 1.2.7
description = Shoot the rocks before they hit you
copyright = Copyright © 2026 Paul Wilson
licence 1 name = GS/OS 64 (PolyForm Noncommercial 1.0.0)
licence 1 file = assets/licences/gsos64.txt
```

- **`name`** is a setting, any case, as in VB or VC++. It names the built app; the folder stays lowercase.
- **`id`** is made once, when the project is created, and never changes.
- **`version`** is Major.Minor.Build. A plain build adds 1 to Build; `-minor` adds 1 to Minor and sets Build to 0; `-major` adds 1 to Major and sets Minor and Build to 0. Run and Debug in the Workshop never change it. Shown in About and Get Info. History of the code is Git's job, not ours.
- **One compiler** for the command line and the Workshop. It finds imports in subfolders of `source/` (`import { Ship } from "ship/ship"`), reads project.info, and builds the app into `build/`, writing package.info and copying in the icon and licences (names-spec "package.info").
- **New projects:** one shared library makes them, used by `tinker init` (`tinker init game "space rocks"`) and the Workshop's New Project, so both make the same thing. Templates: window app, game, command-line program.
- **Older programs** (a folder with no project.info) all move to this layout; the old way goes. The Workshop's own code in the repo follows it too.
- **Deploying:** a build stays in `build/`. Copy it by hand, or `tinker deploy` copies it to `/Home/Apps`; an admin's `tinker deploy system` copies it to `/Apps` for everyone. If an app with the same id is already there, it asks first ("Replace Space Rocks 1.2.6 with 1.2.7?").
- **Step 1 built (11 Dec 2026), not tried in QEMU yet:** `tinker/project.c` (text only, shared by GS/OS's `tinker` and the Mac's `tkbuild`) reads project.info, moves the version on and makes package.info. The checker takes `ship/ship` imports (no `.`, `..` or leading `/`); a file's own folder is searched first, then `source/`, then the libraries. `tinker [-same | -minor | -major] [PLACE]` looks up from PLACE (or the current folder) for project.info and builds `source/main` into `build/NAME/`, with Icon and Licences; `-debug` never changes the version. `tkbuild -project FOLDER [-info FILE]` does the same on the Mac.
- **Step 2 built (11 Dec 2026), not tried in QEMU yet:** `tinker init [-in FOLDER] [TEMPLATE] NAME` (it asks for the template if it's left out) and `tinker init -list`. The folder is NAME in lowercase; project.info keeps NAME as typed, with a new id and version 1.0.0; `.project-settings/` is made hidden. Templates `window`, `game` and `command` are in `tinker/templates/` (each a small working program importing a Tinkle file from a subfolder, with an icon); `%NAME%` in Tinker files and the icon becomes the name. The Workshop's New Project will run `tinker init`, so both make exactly the same project.
- **Step 3 built (11 Dec 2026), not tried in QEMU yet:** `tinker deploy [system] [-yes] [PLACE]`. It needs a build first. An app with the same id is written over in place, so it keeps its identity (its folder's UUID); a different app of that name is left alone. `-yes` is for the Workshop, which asks in its own dialog. Init and deploy share one copying routine.
- **Step 4 built (11 Dec 2026), not tried in QEMU yet:** the Workshop is a project, `userland/apps/workshop/`: `project.info` (Tinker Workshop), `source/main.tnkr` (its state, and joining the parts up) and Tinkle files by job: `layout/look` (colours, sizes, tabs), `code/reading` (reading and changing lines: `callAt` finds a line's call, `argsAt` and `plainInts` read a box, `addBeforeRun`, `handlerHead`, `withBox`), `files/files`, `palette/palette`, `flow/flow`, `inspector/inspector`, `debugging/values`, `debugging/stops`, `running/console`; `assets/icon.svg` and its licence. A Tinkle file can hold no variables, so the state stays in main and the Tinkle files take what they need. The Makefile builds it with `tkbuild -same -project`, and `-info` makes its package.info, whose version, description and copyright go on the disk (its id stays the disk's own). The Workshop opens a project (its folder, or any file in it), with every Tinkle file it imports from the project, and each of theirs. Run and Debug run `tinker -list -same` (or `-debug`) on the project, then start `build/NAME`. Stop points are kept in `.project-settings/stops`.
- **Step 5 built (11 Dec 2026), not tried in QEMU yet:** File > New Project… (⌘N) shows a panel where the code goes: the templates from `tinker init -list`, a field for the app's name, and Make. Make runs `tinker init TEMPLATE NAME`; its words go to the console, and once it says "Made …" the new project opens in the same window (the one open is saved first, and anything running is stopped). The code is in `making/making`. Toolbox gained `setTitle(window, title)`, so the title follows the project.
- **New Tinkle File and Deploy built (11 Dec 2026), not tried in QEMU yet.**
  - `tinker add [-in PLACE] NAME` makes `source/NAME` (a TNKL; NAME is lowercase letters and digits, `/` for folders, its last part new in the project). It starts with one function, `aboutShip` for `ship/ship`, as Tinker can't import nothing.
  - File > New Tinkle File… asks the name in the panel, runs `tinker add`, adds `import { aboutShip } from "ship/ship";` after the program's last import, saves, and opens the project again with the new file's tab showing.
  - Program > Deploy… asks in the panel, with "For everyone, in /Apps (admins only)". It saves, builds with `tinker -list` (so the version moves on; problems go to the console), then runs `tinker deploy [system] -yes`. One already there with the same id is replaced.
- **Templates are folders.** Built-in ones in the tinker package, `System/Commands/tinker/Libraries/Templates/`; your own in `/Home/Documents/Tinker/Templates/`. Both show in the list.

## Flow

The Flow tab draws the program as boxes and wires:

- **Windows,** each with the controls listed inside.
- **Events,** one box for each handler (`onClick · more`), wired from its control. The box shows the handler's first lines.
- **Values** the handlers change (`count`), wired to the controls that show them.

Clicking a box jumps to its code. A handler from a Tinkle file is marked with the file's name. Dragging a control's dot onto empty space makes a new handler: it adds `onClick(more, () => { });` and puts the cursor inside it.

Flow is worked out from the code each time it changes. It's never saved separately.

## Debugging

- **Stop points:** click in the margin by a line to set one (a red dot). Click again to remove it. The Stop points list switches them on and off without losing them.
- **Debug** runs the program with its stop points. At one, the program freezes: the line turns yellow and its values show beside it (`who = "Ada"`).
- **While paused,** the right side shows the values: those in the current function, the program's own, and a watch list you add to. The left shows the call stack. A small console lets you check a value by typing its name.
- **Step over** runs the line. **Step in** goes into a function it calls. **Step out** finishes the current function. **Carry on** runs to the next stop point. **Stop** ends the program.
- **When the program crashes,** the Workshop shows the file and line, as a stop point would, with the values at that moment.

## What has to be built first

The Workshop needs these before it can be written in Tinker:

1. **Code colouring in TextEdit.** Already planned in the Tinker spec ("GS/Edit's core, for the Workshop"), so GS/Edit gets it too.
2. **The document layer moved out of GS/Edit:** opening, safe saving, file types, Find and Replace. Also in the Tinker spec.
3. **Tinker running a program from Tinker:** starting the built app and stopping it, with its `print` output coming back to the console.
4. **The compiler telling the Workshop where things are:** which line made each control and each handler, and its problems as a list. The `tinker` command gives these as plain text when asked.
5. **The debugger.** The compiler marks each line in the code it makes, and the Workshop sets and clears stop points in the running program, reads its values and steps it. *Claude's, for Paul to check:* the kernel needs a way for one task to pause another and read its memory. Following "keep the kernel small", this should be an access rule (only the task that started a program may do it), not a new family of calls.
6. **Live picking:** the running app tells the Workshop which control was clicked, so it can jump to the line.

## Built in steps

1. **Code and Run.** The window, the code pane, the toolbar's Run and Stop, and the console. Replaces the early demo (`userland/apps/workshop.c`).
   - **Built (10 Dec 2026), not yet tried in QEMU.** `userland/apps/workshop/Workshop.tnkr`, in Tinker, built by `tkbuild` in the Makefile; `workshop.c` is gone. What it needed:
     - Code colouring: `TB_TEXT_CODE` in TextEdit, `setCodeColours` in Tinker.
     - Running a program: `GS_SPAWN_KEEP_OUTPUT`, an access rule, not a new call (Paul's choice): the program that starts another reads its print output with `GS_CONSOLE_MIRROR`, and nobody else can. In Tinker: the `Programs` Tinkle file (`startProgram`, `readOutput`, `hasEnded`, `endCode`, `stopProgram`).
     - Problems as a list: `tinker -list FILE` gives one line per problem.
     - Also `goToLine`, `getLine` and `onTimer` in the Toolbox; `writeFile` keeps the type of a file it writes over.
     - The document layer is left for later: step 1 only needs `readFile` and `writeFile`.
     - To try it: `tools/tests/workshop-test.sh`.
2. **Live and Inspector.** The live app, picking a control, the Inspector, and jumping to the line.
   - **Built (11 Dec 2026), not yet tried in QEMU.**
     - Live pane: the window server can show a program's window inside another's (`WINDOWSERVER_HOST`, `ws_host`), with no frame, clicks and keys going to it. Only the program that started it with `GS_SPAWN_KEEP_OUTPUT` may: the kernel's task list now says who started each task (`gs_task_info.starter`). This is an access rule, not a new call. Toolbox: `tb_show_program_in`; Tinker: `showProgramIn`.
     - Picking: a hosted window is told so (`WS_HOSTED`). Its Toolbox then reports each click as a hidden output line (Tab `workshop-pick` Tab, then the control's number in the order made, and its box). The Workshop counts the program's `new…(` calls to find the line that made it.
     - Inspector: the name, kind, place, size, and what's in the brackets. "Go to line" jumps there.
     - Not yet: the Flow and Design tabs, editing in the Inspector, and the events list.
3. **Controls and Design.** Dragging controls on, moving and resizing them, the code changing to match.
   - **Built (11 Dec 2026), not yet tried in QEMU.**
     - Design tab: `ws_host.design` (WS_HOSTED code 2). The app's own Toolbox freezes it: presses no longer reach the program. Dragging a control moves it; its corner square resizes it, on a 2-point grid. Let go, it reports `workshop-moved` with the new box, and the Workshop rewrites the four numbers in that line (only if they're plain numbers).
     - Controls palette: a list on the left. Double-clicking a kind adds `let button1 = newButtonAt(win, 20, 20, ...)` before `run();`, adds the call to the Toolbox import, and runs the app again.
     - Not yet: dragging from the palette onto the app (double-click only), and keys still reach the app in Design.
   - **The mockup's look (11 Dec 2026), not yet tried in QEMU.** The Workshop now follows `c-split.html`:
     - Title "Tinker Workshop — Counter". A toolbar under the title bar: ▶ Run (green), ⬢ Debug, ❚❚ Pause, ■ Stop, ↷ Step over, ↓ Step in, ↑ Step out, ● Stop points, and on the right "● Live · Counter.tnkr · Saved". Debug, Pause, the steps and Stop points are greyed out until step 5.
     - Controls palette as tiles, two to a row, each a small drawing of the control. Click picks one (yellow ring); double-click adds it. Icon grid, Picture, Ink canvas, Timer and Menu are shown but say "can't be added from the palette yet".
     - File tabs (a Tinkle file has a purple ◆), and "All code" / "This control" on the right. This control shows every line that makes, sets or handles the picked control, in every file, each piece headed "// Counter.tnkr, line 9". It's read-only for now.
     - The console's title row: CONSOLE and "Problems N" (red when there are any).
     - Live / Flow / Design tabs. Live and Design show the app inside a drawn GS/OS frame (pinstripes, close and zoom boxes), on the dotted desk, at the size its `newWindowAt` asks for.
     - The Inspector: INSPECTOR and "line 9 →" (click to jump), name and kind, Text, Font, Left/Top, Colour, Size, Align, and EVENTS (each `onX(name, …)` with its line, or "onClick + add", and "changed by" the controls whose handlers change it). Display only: editing in the Inspector comes later. Font, Colour and Align show the Toolbox's defaults, as programs can't change them yet.
     - New in the Toolbox, for any app: `onPaintBehind` (a window's own drawing under its controls; C: `tb_set_back_painter`) and `setButtonStyle` with `buttonGo` and `buttonTool` (C: `tb_set_button_style`).
     - The Live pane's title bar uses the person's own title bar theme (Settings; Soft as shipped), via the Toolbox's new `drawTitleBar` (C: `tb_draw_title_bar`). With None, the built-in pinstripes.
     - New in Ada.64: ● × − ❚ ⬢ ↷ ✎ ⏱ ☰.
4. **Flow.**
   - **Built (11 Dec 2026), tried in QEMU with Paul (11 Dec).** All in `Workshop.tnkr`; nothing new was needed in the Toolbox, Ink or Ada.64.
     - Fixed in QEMU: the app's window, let go in Flow, floated over it. Now it's hidden while Flow shows (the window server keeps it in its pane, unseen: `ws_host` design 2, `gs_window_host_hide`; Toolbox `tb_hide_program_in`, Tinker `hideProgramIn`). Closing the Workshop now stops the app (or build) it started.
     - Drawn with onPaintBehind on the dotted desk, as the mockup `c-flow.html`. Worked out from the code each time it's drawn (the code pane's text as typed, redrawn at most ten times a second), never saved.
     - Windows on the left (`▣ Counter`), each control a row with a coloured dot. Controls go in the window named first in their brackets.
     - A box for each handler (`onClick · more`), edged in its control's colour, wired from its dot, showing its first two lines. Inline handlers (`onClick(more, () => {`) and named ones (`onClick(more, addOne);`, found in any file) both work; one in a Tinkle file says `◆ Counting.tnkl`. Handlers on a window (`onResize(win, …)`) are wired from its title.
     - Values: the program's own `let`s that a handler sets (`count = …`, `+=`, `++`), with what they start as and the controls that show them (`4 → total`). Green dashed wires from the handlers that change them, purple dashed wires to those controls.
     - Clicking a box jumps to its code: a control's row or window to the line that makes it, a handler to its code in its own file, a value to its `let`.
     - What doesn't fit in the pane is named in the line along the bottom ("not shown: …"). No scrolling yet.
     - Dragging a control's dot draws a wire after the pointer. Let go on empty space in Flow: `onClick(more, () => {` … `});` is added before `run();` (and `onClick` to the Toolbox import), with the cursor on the empty line inside. Only controls kept in a `let` have a dot. It always adds onClick: other events are typed by hand for now.
5. **Debugging.** Stop points, pausing, stepping, values and the call stack.
   - **Built (11 Dec 2026); stop points, stepping, Check a value, Watch and a crash's values tried in QEMU with Paul (11 Dec).** No new kernel call, and no reading another program's memory: the program debugs itself, on orders from the Workshop.
     - `tinker -debug` (and `tkbuild -debug`): the compiler adds a call before each statement, and as each function starts and ends, with a table of each function's variables and the program's globals (where each is kept, its kind and line). The runtime's `debug.c` keeps a call stack of its own from these.
     - Orders go by letterbox. The debugged program opens `PERSON/tinker-TASK` and obeys only the program that started it (the kernel stamps each message with its sender; `gs_task_info.starter`). Tinker: `tellProgram` in Programs. Orders: `stops` (file, line …), `go`, `in`, `over`, `out`, `pause`. Reports come back as hidden output lines, as Live's picks do: `workshop-stopped`, `workshop-frame`, `workshop-value`, `workshop-shown`.
     - Stop points: click a line number (red dot; again to remove). New in the Toolbox, for any editor: `tb_text_set_marks`, `tb_text_set_lit_line` and `TB_EVENT_MARGIN`; in Tinker `setLineMarks`, `setLitLine` and `onLineNumberClick`. The toolbar's "● Stop points N" switches them all off and on. `setText` can now retitle a button.
     - Debug builds for debugging and runs. At a stop point, a step or Pause, the app freezes: its line is lit yellow and shown, the call stack takes the palette's place (click a function to see its line), and the Inspector's place shows its values: the current function's, the program's own, and the watch list. Debug says "Carry on" while paused. Step over, Step in, Step out.
     - Under the console, "Check a value": type a name to see its value while paused; "+ Watch" adds it to the watch list.
     - When it stops with a mistake: the line is lit, and its values stay shown ("Values when it stopped").
     - Fixed in QEMU: libc's `getpid()` is always 1, so the program couldn't find its starter or name its letterbox; it uses `gs_get_user`'s task now. The Workshop matches a reported file with or without its folder. The lit line is a brighter yellow, with a yellow edge. The program reports `workshop-debug` `going` (how many stop points) or `failed` (why), shown in the console.
     - Added after (11 Dec), built, not yet tried in QEMU:
       - Stop points follow their lines as code is typed above them; one on a deleted line joins the line before. The Toolbox moves its marks itself (and the lit line), for any editor; `tb_text_get_marks`, Tinker `lineMarks`, reads them back after each edit.
       - Values beside the paused line, dimmed yellow after its end: each name on the line that has a value (`who = "Ada"   count = 5`), not words in strings or comments. Toolbox `tb_text_set_note`, Tinker `setLineNote`, for any editor.
       - A list of the stop points where the palette is: "● Stop points N" opens and closes it, and it shows under the call stack while paused. Click one to see its line, × to take it away, "all off" / "all on" at the top.
       - Inside lists and records: the compiler writes each variable's type in its table (`{name:s,lives:i,tags:[s}`), and values show as `{ name: "Ada", lives: 3, tags: ["a", "b"] }` and `[1, 2, 3, … 60 more]`, three deep at most. Long ones are cut to fit the Values pane; no opening them up yet.
       - A handler's variables from around it (an arrow's, `total` in `make`) are shown with its own: the compiler adds them to the arrow's table, found through its boxes.
       - `int | none` (and float, bool) values show their number or `none`.
       - Click a value in VALUES or WATCHING: it's printed in full in the console (up to about 1000 characters).
       - A Debug menu: Debug (D), Pause (P), Step over (J), Step in (I), Step out (U), Stop point on this line (B, the cursor's line), Run to this line, Show stop points, Stop points on (ticked). Its items grey out as the buttons do.
       - Run to this line: the app stops there once, leaving no stop point (order `once FILE LINE`); it starts debugging if it isn't.
       - Values changed since the last stop are yellow in VALUES.
6. **The open jobs (11 Dec 2026, while Paul was out). Built, not yet tried in QEMU.**
   - Flow scrolls: the mouse wheel over it, or dragging its empty space. Only boxes wholly in view are drawn; the line along the bottom says "scroll for more". New in the Toolbox, for any app: `onMouseWheel(window, (x, y, across, down) => …)`, the wheel over a window's own drawing (C: `TB_MOUSE_WHEEL`, with `wheel_x`, `wheel_y` in `tb_event`). Lists and text under the pointer still scroll themselves.
   - Dragging from the palette: hold a tile and drag it onto the app (Live or Design); let go and its line is added with the drop point as its left and top (on the 2-point grid). Double-click still adds it at 20, 20.
   - Editing in the Inspector: Text, Left/Top and Size are fields. Half a second after typing stops, the control's line changes (its last "…", and its four numbers if they're plain), and a running app (not debugging) runs again. `"` and `\` can't be typed there yet. New in the Toolbox: `setShown(control, on)` (C: `tb_show_control`).
   - Stop points are remembered: kept in the project's `.project-settings/stops` (file, Tab, line; beside the program in `NAME.stops` until step 4), written when saving, running and closing, read when opening.
   - Lists and records open in VALUES and WATCHING: ▸ before one; click its name to open it (▾), a row for each part, inside ones open too. Clicking the value still prints it in full in the console.
   - Keys don't reach the app in Design (the Toolbox drops them in a window in Design).

## Still to ask Paul

- Does a Workshop project keep one window per file, or can a file hold several windows?
- The palette's "Default button" adds a plain button named Save: Tinker has no way yet to make a button the default (Return). Add one (`setDefault(button)`)?
- Should "This control" be editable (changes going back into the real file, as the spec says), or is read-only fine until later?
- The mockup's code uses `button(win, …)` and `bigLabel(win, …)`, which Tinker doesn't have. Keep the Workshop to `newXAt` calls only?
- Flow's dragged dot always adds onClick. Should it ask which event (onChange for a field, onChoose for a list)?
