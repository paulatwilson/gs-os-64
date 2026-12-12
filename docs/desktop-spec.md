# GS/OS 64 Desktop: specification

5 Dec 2026 · Draft 1: Phase 4 planning started. Paul's decisions so far are in (the screen, sizes and colours, who draws, how GS/OS starts); the rest are asked one at a time before each stage is coded.

Phase 4 brings GS/OS 64 a screen, a mouse and the desktop. It's built bit by bit, and every stage ends with something to see working in QEMU, with a screenshot.

## The rules

1. **The CLI keeps working exactly as now.** Text Toolbox programs (the task menu, `tbdemo`, GS/Edit) still work in text.
2. **Hardware code stays in the hardware layer** (`kernel/hal/qemu-virt/`), so the Pi 400 can have its own later.
2. **Root causes, not workarounds.**
3. **Build bit by bit.** Each stage is small and ends in QEMU.

## Decided (5 Dec 2026)

### The screen: virtio-gpu, in 2D

- QEMU gets a virtual graphics card, **virtio-gpu**, using the same virtio system as our disk.
- Chosen over **ramfb** (QEMU's simplest screen: a plain block of memory, no hardware pointer). Paul's reason: the Pi 400 has a real GPU, so we should design for one.
- **A GPU has two parts:**
  - the **3D engine**, for triangles and shading (games, 3D)
  - the **display pipeline**, which puts finished pictures on the screen, can stack layers (called planes) and shows a hardware mouse pointer
- We use the display side. virtio-gpu runs in **2D**; its 3D mode (virgl) would need a Mesa-sized driver inside GS/OS.
- **3D is parked** for later. The flat, dark desktop doesn't need it.
- **The screen interface in the hardware layer is built around GPU ideas:**
  - **layers:** pictures stacked on top of each other
  - **a hardware pointer:** the mouse pointer drawn by the display, not by us
  - **show this changed area:** after drawing, say which rectangle changed
- virtio-gpu and the Pi's display pipeline can both do these, so the Pi gets its own version later without changing anything above the hardware layer.

### Screen size and colours

- **Sizes:** 1080p (1920 by 1080) and 720p (1280 by 720). 4K (3840 by 2160) comes later.
- **Points, not dots:** the desktop is measured in points. At 720p and 1080p a point is one dot; at 4K it's 2 by 2 dots, so the desktop looks the same size, just sharper (like a Mac's Retina screen). Our font will be drawn at two sizes for this.
- **32-bit colour:** 8 bits each for red, green and blue (about 16.7 million colours), so the rainbow colours come out exactly. The spare 8 bits store how see-through a dot is in our own layers, for shadows and rounded corners.
- **Memory:** one 1080p screen is about 8 MB; at 4K about 33 MB.

**New idea: the framebuffer.** A block of memory where each dot on the screen (a pixel) is a few bytes of colour. Write a colour into it and that dot changes. Windows, text and icons all end up as numbers written into it. With virtio-gpu, we draw into our framebuffer, then tell the card which area to copy to the screen.

### Who draws: each program, with a window server stacking

- **Each program draws its own windows.** Its Toolbox (a library inside the program, as now) draws them into memory it shares with the window server.
- **The window server** owns the screen. It stacks the windows, draws the pointer, and hands each click and key to the right program. It doesn't draw what's inside windows.
- A program that goes wrong can only spoil its own window.
- Like macOS and modern Linux desktops. Chosen over the window server drawing everything (classic Mac, the original X Window System), which would split the Toolbox in two, and over the kernel drawing, which breaks the rule that the kernel keeps only mechanisms.
- **New kernel mechanism needed: shared memory**, a block of memory two programs can both see. The window server and each program share one per window.
- The window server is a program, not part of the kernel: `System/windowserver` (SYS), Paul's choice of name.

### Messages between programs: a new kernel mechanism

- A program can send a short message to another running program, which picks it up when it's ready, like a letterbox (Paul's choice). GS/OS had no way for running programs to talk before this.
- First user: init tells `bootscreen` how far it's got ("step 3 of 5"), so the bar moves. Next: the window server tells programs about clicks, keys and windows.
- Built small first and grown later. Like the messages macOS (Mach) and many small systems are built on.
- Chosen over a progress file that `bootscreen` reads over and over (disk writes at every boot, a workaround), and over `bootscreen` starting the start-up items itself (that's init's job).
- **Named letterboxes** (Paul's choice): a program opens a letterbox with a name, such as `windowserver` or `bootscreen`, and others send to that name. No task numbers to look up, and the name survives a restart. A program can have more than one. Names in the system's own space can only be opened by system programs, so nobody can pretend to be the window server. Mach on macOS calls these "ports". Chosen over task numbers (they change on restart, so a message could reach the wrong program) and over both (more to build; a reply can go to a letterbox the sender names).
- **Who may post** (Paul's choice): each letterbox says, when it's opened: anyone, the same user and the system (the default), or the system only. The kernel refuses anything else. `windowserver` takes post from anyone; `bootscreen` from the system only, so only init moves its bar. (For now `windowserver` takes post from the system only: its one message so far, lending the screen, is GS/Term's. It opens to everyone when programs have windows.)
- **Every message is stamped by the kernel** with the sender's task and user, which the sender can't fake.
- **Size:** small and fixed, up to 256 bytes for now. Bigger things (a window's picture) go through shared memory, not messages.

### Drawing: Ink, our own library, shapes drawn live

- A small drawing library of our own draws rectangles, rounded corners, circles and cut-outs, all smoothed. It runs inside programs (like the Toolbox), not in the kernel.
- The badge is drawn from those shapes each time, so it's sharp at 720p, 1080p and 4K. The same library later draws window corners, buttons and icons (the design notes ask for smooth vector icons).
- **New idea: smoothing (anti-aliasing).** A curve drawn in square dots looks like steps. Smoothing shades the dots along the edge part-way between the two colours, so the eye sees a smooth curve.
- Chosen over ready-made pictures made on the Mac at build time (a picture tool, and a step for every icon) and hand-drawn pixel art (not smooth, redrawn for 4K).
- **Its name is Ink**, prefix `ink_` (Paul's choice): our own name, nodding to QuickDraw's "pen" without borrowing Apple's. Calls read like `ink_round_rect`, `ink_circle`, `ink_fill`.

### Our font: Ada.64, one family, two faces

- **Ada.64** (the desktop face) and **Ada.64 Mono** (the fixed-width face), after Ada Lovelace, who wrote the first published computer program (Paul's choice). Files: `System/Fonts/Ada.64` and `System/Fonts/Ada.64 Mono`, type TTF, no extension needed.
- Naming rule for GS/OS's own fonts (Paul's choice): legends of computing.

- **A proportional face** for the desktop: menus, window titles, labels, the startup screen. Each letter takes the space it needs, as in the IIgs's Shaston.
- **A fixed-width face** in the same style for the CLI on screen and text Toolbox programs (GS/Edit, the task menu), which are built on a grid of cells.
- Both inspired by Shaston, drawn as our own. Like macOS's San Francisco and SF Mono.
- Chosen over fixed width only (the desktop would look like a terminal) and proportional only (the CLI and editors can't use it).
- **Standard TrueType** (Paul's decision: "they should be standard fonts; we don't want to create our own standard"). Our font is a real `.ttf` file with both faces, so any TrueType font works on GS/OS and ours works elsewhere. `TTF` is already a known file type.
  - **The look: smooth** (Paul's choice): curved outlines with Shaston-inspired shapes, matching the smooth vector icons. Chosen over dot-shaped outlines (square dots, crisp but retro) and a mix of the two (the faces wouldn't look like one family).
  - Honest note: without hinting, small text at 1080p can look a little soft. To help, the letters' upright strokes and the heights of capitals and small letters are designed to sit on whole dots at the main sizes. At 4K it's at its best.
  - Sizes are in points, so any size works. Desktop text is 13 points; the startup screen's "GS/OS 64" is **26 points** (Paul's choice, 5 Dec 2026: was about 28). 26 is exactly twice 13, so one dot grid is sharp at both, and at 4K (26 and 52 dots). At 28 the name would have been a little soft at 1080p. The fixed-width face's size is set with the CLI on screen (stage 5).
  - The source lives in the repo and the `.ttf` is built on the Mac with **fontTools** (a standard Python library, MIT licence); font editors such as FontForge can open the result.
  - Fonts live in `System/Fonts`, so more can be added.
  - **Reading fonts: stb_truetype plus a font checker of our own** (Paul's choice). stb_truetype (v1.28, the current version, Sean Barrett) is a single-file C library, public domain (or MIT), widely used. We supply the C functions it needs (memory, maths) through its macros.
    - Its header warns: "NO SECURITY GUARANTEE -- DO NOT USE THIS ON UNTRUSTED FONT FILES"; it does no range checking of the offsets in a file. With TrueType, fonts can come from anywhere, so this matters.
    - So **every font is checked before stb_truetype sees it**: the checker walks the file's tables and outlines and confirms every offset and length stays inside the file. A font that fails is refused, with a message, and the program carries on with the system font.
    - The plan is for stb_truetype to read each letter's outline (`stbtt_GetGlyphShape`) and Ink to fill it, so there's one way of filling smooth shapes. If Ink's letters look worse than stb_truetype's own filler, we'll look again.
    - No hinting (the extra instructions some fonts carry for tiny sizes); our own font won't need it.
    - Chosen over our own reader (around 1,000 lines) and over stb_truetype unchecked with admin-only fonts (one bad font could crash the window server).

#### Ada.64 made (5 Dec 2026)

The font itself is done. stb_truetype, the font checker and the drawing code came in piece 4 (below).

**Decided on the way (Paul's choices):**

- **"GS/OS 64" at 26 points**, not 28 (above).
- **Strokes 1 dot thick** at 13 points (2 at 26). Light and crisp, like Shaston's one-dot lines, and small letters keep room inside. Chosen over 2 dots (bold, cramped small letters at 13 points) and over adding a separate bold face now.
- **Hidden characters as tiny capitals.** GS/Edit shows control characters as Unicode's pictures (␍ and 33 others, U+2400 to U+2421). Each is its short name (CR, ESC, NUL) in capitals 3 dots wide and 5 tall, drawn dot by dot because that's too small for curves. Chosen over pictures for a few (mixed) and one box for all (can't tell them apart).
- **All of MouseText**, the Apple II's 32 interface symbols: the IIgs set, plus the IIe's running man. Unicode gives both versions their own code points (the IIe's $46 and $47 are U+1FBB2 and U+1FBB3; the IIgs's are U+1FBB4 and U+1FB81), so both fit side by side.
- **The Apple logos drawn for now** (MouseText $40 and $41, which Unicode leaves out). Our own drawing, in the private use area: solid apple U+F8FF (Apple's own spot for it) and U+F813, open apple U+F812. **To revisit if GS/OS goes public**: the logo is Apple's trademark. Removing them is just deleting two entries.
- **The terminal cursor** (5 Dec 2026): the Apple IIe's delete character, a 5 by 5 checker, at U+F814 in the private use area, in Ada.64, Woz.40, Estridge.86 and Estridge.64. In Ada and Estridge its squares are 1.5 dots (sharp at 26 points, soft at 13), centred on ] to the nearest half dot.
- **Our own fonts only** (Paul, 5 Dec 2026): "I want us to make our own fonts, not use anyone else's." Other fonts are references for the style, never copied.
- **Woz.40 and Woz.40 Inverse** (5 Dec 2026): our own font in the style of the Apple II's text screen, with an inverse face. Source and notes in `fonts/woz40/`.
- **Estridge.86** (5 Dec 2026): our own font in the style of the IBM PC's VGA text screen, all of code page 437, after Don Estridge, who led the IBM PC team. Source and notes in `fonts/estridge86/`.
- **Estridge.64** (5 Dec 2026): our own modern take on the VGA font, the smooth sibling of Estridge.86, for the terminal. All of code page 437 plus the cursor, in Ada.64 Mono's 8 by 16 dot cell. Paul chose the "modern" look of three sketches: 2-dot upright strokes and 1-dot level ones (the PC look), smooth round corners, no slab feet, round box corners. Chosen over keeping the slab feet and over corners cut at an angle. Source and notes in `fonts/estridge64/`.
- **Kare.64** (5 Dec 2026): our own smooth, modern take on the classic Mac's bold system font, the smooth sibling of Kare.12, for menus and window titles. Paul's choices: round corners with feet on i, l and 1 (over square corners, and round with no feet); Ada.64's 13-dot em, sharp at 13 and 26 points (over Kare.12's 12-dot em); Kare.12's 108 characters (over a full desktop set like Ada.64's). Upright strokes 2 dots, level ones 1, proportional. Not on the disk yet. Source and notes in `fonts/kare64/`.
- **Peddle.8 and Peddle.8 Inverse** (5 Dec 2026): our own font in the style of the Commodore PET's text screen, after Chuck Peddle, who designed the PET. Paul's choices: a pair, the dot font Peddle.8 first and a smooth Peddle.64 later (over a dot font or a smooth font alone); the PET's 8 by 8 cell, lines touching so graphics join up (over 8 by 8 letters in our 8 by 16 line, and over letters drawn 8 by 16); ASCII, small letters, the PETSCII graphics at their Unicode code points and an Inverse face (over no Inverse face, and over no graphics). 190 characters. The build's `build_dots` now makes inverse shapes off the dot grid too (the cursor). Not on the disk yet. Source and notes in `fonts/peddle8/`.
- **Eight characters added to Ada.64** (5 Dec 2026, Paul's choice: Ada.64 is our standard font, so it should have what our programs show): ▾ and ▴ (the Toolbox's drop-down and menu scroll arrows, which showed as "?" in GS/Term), curly quotes ‘ ’ “ ” (alerts such as “notes.txt” couldn't be saved), and £ and € (typed by the British keyboards). Chosen over changing the Toolbox to characters the font already had. Both faces, 199 glyphs each. The triangles match ▸ (6 dots wide, centred on the same line). The curly quotes are 2 dots wide with a head 2 dots tall: the closing one a "9", the opening one a "6"; a first try made from the comma turned over looked the same both ways at 13 points. £ is built like f with a base bar; € like C with two bars. Tested in GS/Term: System Settings' Picture drop-down shows ▾ and the scroll arrow.
- **Peddle.64** (5 Dec 2026): the smooth sibling of Peddle.8, in our 8 by 16 dot cell like Estridge.64 (13 dots to the em, sharp at 13 and 26 points). The same 190 characters at the same code points, one face (no Inverse face unless Paul asks). Paul's choices:
  - **The "pill" look**, over light round (1-dot strokes, soft corners), bold round (2-dot upright strokes) and cut corners (45-degree cuts): 1-dot strokes with round ends; curves fully round, each bend as round as its sides allow (up to half of each side), so D and 0 are near stadiums and A has a round arch; sharp corners where strokes meet inside a letter (E, P, R, N); round full stops and dots. Letters in columns 1 to 6; letters with a middle stroke one dot wider on the left, as in Peddle.8.
  - **Smooth graphics**: round suits and balls; 1-dot box lines with round corners, flat where they meet the cell's edge so they join; square blocks, quadrants and triangles that fill the cell and tile; shades as a checker of small round dots (over a plain checker); diagonals corner to corner of the tall cell.
  - **Where the lines sit** (over the same rows mirrored, or a gap below the box line): level lines 1 dot on rows 0, 2, 4, 6, 8, 10, 12 and 15 from the top, so ─ is on row 8, a little below the middle of the capitals, as on the PET. Upright lines on columns 0 to 7, │ on column 4. As in Peddle.8, ─ shares its drawing with U+1FB79 and │ with U+1FB73. One honest oddity: ▔ and ▁ are 1 dot, a sixteenth of the cell, not an eighth.
  - The build now checks every glyph of the fonts in cells stays inside its box (left of 0, past its width, above or below the line). It stops the build for Peddle.8 and Peddle.64 and warns for the others. Today it warns about Estridge.64's j (0.7 dot left of the cell) and Kare.64's comma, semicolon and tilde.
  - Not on the disk yet. Source and notes in `fonts/peddle64/`.

**The dot grid** (the root fix for "no hinting"):

- 1,040 font units to the em, so 1 dot at 13 points is exactly 80 units.
- Heights at 13 points: capitals and figures 9 dots, small letters 7, tall small letters 10, descenders 3. A line is 16 dots: 12 above the baseline, 4 below.
- Every letter's width and spacing is whole dots, so each letter starts on a whole dot and its upright strokes stay sharp. The build refuses a letter that's off the grid.
- Shapes are rounded rectangles with straight sides and flat tops, which suits the grid and gives the Shaston feel. No overshoot.

**Ada.64 Mono** uses classic 8 by 16 cells at 13 points (16 by 32 at 26). Same drawings; a few get their own (i, j, l and r with feet, a slashed zero). Odd-width letters sit half a dot left of centre.

**What's in it (190 characters in each face):** printable ASCII; é · ¦ … • ✓ ▪ ▸ ← → ↑ ↓ ↵ ☑ ☐ ◉ ○ ◆ ⌛; box lines and blocks (whole-cell shapes that join up); the hidden-character pictures; MouseText and the apples.

**Where things are:**

- Source: `fonts/ada64/` (`shapes.py` drawing words, `glyphs.py` the letters, `README.md`).
- Build: `make fonts` makes `build/fonts/Ada.64.ttf` and `build/fonts/Ada.64 Mono.ttf`. The first run sets up fontTools and skia-pathops (BSD, joins and cuts shapes) in `build/fontenv`, from `tools/font-requirements.txt`.
- Pictures: `tools/font-preview.py` draws text in both faces at 13 and 26 points, unhinted, on #1C1C24.
- The files are plain TrueType: `glyf` outlines (no composites, no hinting tables), a `gasp` table asking for smoothing at all sizes, and a format 12 character map (needed for MouseText above U+FFFF; stb_truetype reads it). About 20 KB each. Overlaps are removed at build time, so the outlines fill the same under any fill rule.

**For piece 4** (all done; see "Piece 4 done" below):

- Put the two `.ttf` files on the disk as `System/Fonts/Ada.64` and `System/Fonts/Ada.64 Mono`, type TTF (the disk build will need `make fonts` first).
- The badge and bar sizes in piece 2 were scaled for a 28-point name; retune them for 26.
- Draw text at whole-dot positions (whole points at 1080p), or the grid's sharpness is lost.

### The screen's size: the display decides (5 Dec 2026)

- **Paul's choice (A):** GS/OS uses the size the display asks for, with **2 dots per point from 2560 by 1440 up**. Chosen over QEMU stretching a 1080p window (soft, and its Mac window has been unreliable at zooming) and over making the login screen alone bigger (GS/Term and everything after would still be tiny).
- **Why:** on Paul's Mac everything looked tiny. QEMU's Mac window shows one GS/OS dot per screen dot, and a Retina screen has 2 dots per point, so 1080p came out 960 by 540 points.
- **The kernel** (`kernel/core/screen.c`) takes the display's own size (QEMU's `xres` and `yres`; a monitor's best size on the Pi), from 640 by 480 to 3840 by 2160, else 1080p, made even. The start-up list says, for example, `Screen: 3840 by 2160, 32-bit colour (32 MB), 2 dots a point`. Programs already worked in points and read the scale, so none needed changing for it.
- **`make run`** on a Mac asks for 2K (2560 by 1440): a window 1280 by 720 points, sharp. Paul tried 4K first (a window 1920 by 1080 points) and it was too big for his screen. Elsewhere 1080p. `make run SCREEN=3840x2160` changes it for one run. At 2K GS/Term is 80 columns by 22 rows; the login screen fits 7 people across with room to spare.
- **Found on the way:** GS/Term drew a line along the top of every row at 2 dots a point. "No underline" was row -1, and the underline is a point thick, so at 2 dots it reached row 0. Fixed in `gsterm.c`.
- **Tested in QEMU at 4K:** the startup screen, the login screen with pictures, picking and the password field, the pointer, logging in, GS/Term with `cat`. Also 1080p (1 dot a point) and `make run-text`.
- Tested in QEMU at 2K too: the login screen and GS/Term.

### How GS/OS 64 starts

- **Always the same startup screen**, in every mode: dark, the disk badge in the centre, "GS/OS 64" beneath, a slim progress bar filling in the rainbow colours, and the boot chime (the bong).
- **Who shows it: `System/bootscreen`** (SYS, Paul's choice of name), the first thing init starts. It draws the badge, the name and the bar, and plays the chime. The bar moves as init works through its list: the start-up items, the name list, then login being ready. The kernel and the boot loader do no drawing.
  - Chosen over the kernel (drawing code in the kernel) and the boot loader (a second copy of the GPU driver, and its bar could only measure loading the kernel).
  - The screen is black for a moment before init starts; in QEMU, under a second.
- **The sequence** (Paul's design, like macOS):
  1. The screen comes up empty for a moment (0.3 s), then the logo fades in (0.7 s): the badge, "GS/OS 64" and the empty bar, with a cursor flashing after the 4 (Paul's design, 5 Dec 2026).
  2. About a second later, the bong.
  3. The rainbow bar fills with real progress as GS/OS loads what it needs (start-up items, the name list, login ready). It glides to each new point at a steady speed (empty to full in 1.5 s, Paul's design), so the filling can be seen, and never runs ahead of the real progress. With little to load it's quick; it slows naturally as startup grows. No made-up minimum time.
  4. When loading is done, the screen fades to black. If the bong is still ringing, the fade waits for it to end, so the sound is never cut short.
  5. Then the login.
- **A fade** dims the whole picture a step at a time, about 30 steps over half a second.
- With no sound card, or a chime that can't be played, a silent chime of the same length stands in (Paul's choice), so the screen is up just as long.
- **Then the login screen** (stage 4, built): the window server lends it the screen straight after the fade. The text login stays on serial at the same time.
- **After login, the user's mode decides:** CLI drops to text mode; Desktop goes on into the GUI.
- **CLI mode on a screen** draws its text on the GS/OS screen, in our font. This is a small terminal of our own. The Pi needs it anyway, since it has no Terminal window.

### Text login stays on the serial line

**Quiet while GS/OS is on the screen (Paul's choice B, 5 Dec 2026).** Once GS/Term existed, the session showed twice: in the window and in Terminal. Now:
- When the login screen is showing, it posts `LOGIN_ON_SCREEN`; login writes one grey line to the serial line ("GS/OS 64 is on the screen. Press Return here to use this terminal.") and makes it quiet (`gs_serial_quiet`, kernel `GS_CONSOLE_QUIET` 16). The consoles still reach GS/Term through the mirror; only the serial line stops.
- Return typed on the serial line makes it talk again (in the kernel, so it works at the login and in a session): the front console is redrawn there and both work. Other keys typed there while it's quiet are dropped.
- It talks again by itself if the login screen ends without anyone logging in (login checks once a second), if GS/Term won't start, or if GS/Term stops while shells are open (`gs_serial_loud`, `GS_CONSOLE_LOUD` 17).
- The kernel's own messages (start-up, `kprintf`) and "program stopped" notes always reach the serial line.
- No stray prompt: before printing the serial login, login waits for the login screen to say it's showing (then serial goes quiet with only its line) or to end (then the prompt comes as before), up to 15 seconds (`wait_for_window`). The prompt is still in console 0's record, so Return shows it.
- With no screen (`make run-text`, the Pi before its screen driver) nothing changes: the login screen ends at once and the serial login is as before.
- After a serial session logs out and the login screen comes back, the serial line goes quiet again, with its line.
- Chosen over keeping both as they were (the session twice) and over turning serial off in `make run` (no way in if the screen fails).
- Tested in QEMU: the line at the login screen; a screen login with nothing on serial; Return mid-session showing the session on serial and typing there; Return at the login screen giving the serial login, then logging in there and out; GS/Term stopped from the task menu bringing serial back; `make run-text` unchanged.
- Test scripts: press Return on serial first, or log in on the screen (monitor `sendkey`), or use `make run-text`.

- The text login (today's CLI login) stays on the serial line, as well as being what a future SSH server uses. It's the same code for both.
- Why:
  - test scripts drive GS/OS through serial; a graphical-only login would mean clicking through it from screenshots
  - early Pi work uses a serial cable on the GPIO pins, before there's a USB keyboard driver
  - if the screen fails to start, there's still a way in
- With no screen at all (QEMU run with `-nographic`), GS/OS starts as it does today: text login on serial.

### Running it on the Mac

- **`make run`** opens a QEMU window showing the GS/OS screen. Terminal keeps the serial line, with the text login exactly as now.
- Quitting is the same: Ctrl-] then X in Terminal, or close the window.
- **`make run-text`** runs with no screen at all, as today: for a quick CLI session, and for test scripts.
- Chosen over showing the serial line inside QEMU's window (loses Terminal's scrollback, copy and paste, and colours) and over keeping `make run` screenless (the startup screen is how GS/OS always starts).

## Stage 1 in small pieces

Each piece ends in QEMU with a screenshot:

1. **A screen:** the virtio-gpu driver in the hardware layer, a call that lets a system program use the screen, and the screen filled with our dark grey. `make run` opens the window.
2. **The badge and bar:** Ink draws the badge and an empty rainbow bar; `bootscreen` shows them.
3. **Real progress:** messages, init telling `bootscreen` each step, the bar filling, then the fade.
4. **The name:** Ada.64, stb_truetype with the font checker, and "GS/OS 64" under the badge.

### Piece 1 done (5 Dec 2026): a screen

What's built:

- **The driver:** `kernel/hal/qemu-virt/screen.c`, virtio-gpu in 2D. It makes a 1920 by 1080 picture (a "resource") in 32-bit colour, attaches our memory to it, and sets screen 0 (the "scanout") to show it. After drawing, it copies the changed area across and puts it on screen ("transfer" and "flush").
- **The hardware layer's screen calls** (`hal.h`): `hal_screen_find`, `hal_screen_start`, `hal_screen_show`. Built around layers (layer 0, the whole screen, so far), a hardware pointer (later) and "show this changed area". The Pi will have its own `screen.c`.
- The virtio register names moved into `kernel/hal/qemu-virt/virtio_mmio.h`, shared by the disk and the screen.
- **The kernel's side:** `kernel/core/screen.c`. At start-up it asks for a screen, sets aside the framebuffer (8 MB, one run of memory, black) and shows it. The start-up list says `Screen: 1920 by 1080, 32-bit colour (8 MB)`, or `Screen: none (text only)`.
- **The call:** `GS_CALL_SCREEN` (40), system programs only. `GS_SCREEN_OPEN` lends the framebuffer to the program (mapped into its memory) and fills in `struct gs_screen_info`: address, width, height, bytes per row, dots per point. `GS_SCREEN_SHOW` sends a `struct gs_rect` to the screen. `GS_SCREEN_CLOSE` gives it back. libgs: `gs_screen_open`, `gs_screen_show`, `gs_screen_close`.
  - One program at a time: another gets `GS_ERR_BUSY`. No screen gives `GS_ERR_NOT_FOUND`. A user's program gets `GS_ERR_DENIED`.
  - **Lent memory** (new in `memory.c`): the framebuffer is the system's, not the program's. It sits in the program's block list marked "lent", and taking it back only unmaps it. When a program ends, lent blocks are taken back before its map is freed, so the framebuffer is never handed out as free memory. This is also the start of the shared memory the window server will need.
  - The picture stays on screen after the program closes it or ends.
- **`System/bootscreen`** (SYS): fills the screen with our dark grey, #1C1C24 (the startup screen's colour in `designs.html`), shows it, and ends. init starts it first of all, without waiting. With no screen it ends quietly.
- **`make run`** opens a QEMU window (virtio-gpu at 1920 by 1080; on a Mac the window shrinks to fit). The serial line stays in Terminal with the text login, Ctrl-C reaches GS/OS, and Ctrl-] then X still quits. **`make run-text`** runs with no screen, exactly as before. `QEMU_EXTRA="..."` adds QEMU options for one run (test scripts).

Tested in QEMU (cloud workspace, on test disks):

- A screendump at 1920 by 1080, every dot #1C1C24.
- First-time setup, login, `catalog`, Ctrl-C at the prompt, the task menu (all three tabs), `tbdemo` and GS Edit, all in text over serial, then Ctrl-] X.
- A test program (kept out of the repo), 17 checks: show before open refused; open twice gives the same memory; bootscreen's grey is there; a red box drawn and shown; areas off the edge are clipped; close, then 50 more opens and closes; a blue box shown and the program ending without closing; a second program then opens the screen and finds the blue box; a user's program is refused.
- `make run-text`: `Screen: none (text only)`, login and `tbdemo` as before.

Not tested: `make run` on Paul's Mac (the cocoa window and its zoom-to-fit).

### Piece 2 done (5 Dec 2026): the badge and the bar

**Decided on the way (Paul's choice): decimals for programs.**

- Smooth drawing works out how much of a dot an edge covers (0.37 of it, say), and stb_truetype is written with decimals throughout, so programs need decimal numbers (floating point).
- The CPU keeps decimals in their own registers (v0 to v31, with FPCR and FPSR). The kernel didn't save them when switching programs, so programs were built with whole numbers only.
- Now the kernel turns them on at start-up (`fp_enable`) and keeps each program's decimal registers safe across switches (`kernel/arch/aarch64/fp.S`, `sched_switch`). The kernel itself still uses whole numbers only, so the registers always hold a program's values. They're saved only when a different program takes over, not when the CPU just idles. FPCR is written only when it differs.
- The saved registers sit in their own table in `sched.c`, not in `struct task`, so the kernel's copies of the task list stay small (32 KB kernel stacks).
- Programs are now built without `-mgeneral-regs-only`. libgs has `math.h`: `sqrtf`, `floorf`, `ceilf`, `fabsf` (single instructions) and `sinf`, `cosf` (`userland/lib/math.c`).
- Chosen over whole numbers only (stb_truetype would need rewriting) and over saving lazily, only for programs that have used decimals (faster, more to get right; could come later).

What's built:

- **Ink** (`userland/include/ink.h`, `userland/ink/ink.c`, built as `build/libink.a`, linked only where used).
  - A canvas: the dots, their size, and the scale (dots per point). Everything is drawn in points.
  - `ink_fill`, `ink_rect`, `ink_round_rect`, `ink_circle`.
  - Paths, for any outline: `ink_move_to`, `ink_line_to`, `ink_quad_to` (the curves TrueType letters use), `ink_arc`, plus `ink_add_rect`, `_round_rect`, `_circle`. The non-zero rule, as TrueType uses.
  - Cut-outs: `ink_fill_cut(canvas, shape, cut, colour)` takes one shape out of another.
  - Smooth edges: each line of an outline adds how much it covers each dot to a row of numbers; adding along the row gives each dot's coverage. The "signed area" method of font-rs and stb_truetype's own filler, written afresh. 64 rows at a time, so a full-screen shape needs little memory.
  - Colours are 0xAARRGGBB, mixed in by coverage and by their own AA.
  - Every call records the area it changed (`ink_take_changed`), ready for `gs_screen_show`.
- **The badge**, drawn from shapes in `bootscreen.c` exactly as the mock-up: the disk (#3A3A46, soft corners), the shutter (#9AA0A8) with its window, the six-stripe label, and the bite (a circle cut out of the disk and the shutter).
- **The empty bar**: a slim rounded track (#3A3A46).
- **Sizes:** the mock-up scaled so its "GS/OS 64" would be 28 points (1.75 points per mock-up unit). The badge is about 100 by 112 points, centred about 23 points above the middle of the screen; the bar is 210 by 7 points, 63 points below. Straight edges sit on whole points so they're crisp at 1080p; the six stripes are 10 points each. To tune once we see "GS/OS 64" (piece 4).

Tested:

- The same `bootscreen.c` and `ink.c` built on Linux with the address checker, drawing at 1080p and 4K: no memory errors, and the 4K picture is the same drawing, sharper.
- In QEMU: the screendump is dot-for-dot the same as the Linux drawing.
- Decimals across switches: two programs counting with decimals at once for 15 seconds, 200 million steps each, with the scheduler switching between them about 100 times a second: 0 wrong. The same test on a kernel that didn't save them: about 198 million wrong each, so the test does catch it.
- Setup, login, the task menu, `tbdemo`, GS Edit and `help` as before.
- Also built and booted from your folder as it stood (with the other sessions' changes): same picture.

### Piece 3 done (5 Dec 2026): real progress and the fade

**Decided on the way (Paul's choices):**

- **The bar fills in fixed bands.** The full bar is six equal bands, green to blue; filling uncovers them left to right, so the colours never move. Chosen over a squeezed rainbow (all six always showing, shifting as it grows) and repeating stripes.
- **Letterbox names:** a plain name (`bootscreen`, `windowserver`) is the system's, and only system programs may open one. Anyone else's start with their user name and a slash: `paul/notes`. The kernel checks both, so nobody can take another person's names. Chosen over a reserved list in the kernel and a `system.` prefix.

What's built:

- **Letterboxes** (`kernel/core/letterbox.c`, `GS_CALL_LETTERBOX` 41): `GS_BOX_OPEN` (name, who may post) gives a box number; `GS_BOX_POST` (a `struct gs_post`: to, data, length); `GS_BOX_COLLECT` (box, `struct gs_message`, wait in ms) gives the length or `GS_ERR_NO_MESSAGE`; `GS_BOX_CLOSE`. libgs: `gs_box_open`, `gs_box_post`, `gs_box_collect`, `gs_box_close`.
  - Who may post: `GS_POST_SAME_USER` (the default: the box's user and the system), `GS_POST_ANYONE`, `GS_POST_SYSTEM`.
  - Each message is stamped by the kernel with the sender's task and user. Up to 256 bytes; 16 waiting per box (`GS_ERR_BOX_FULL` after that); posting never waits.
  - Names: up to 31 letters, digits, `.`, `-` or `_`, with one `/` for a user's names. A name is free again when its program closes it or ends.
  - 4 boxes a program, with room for every program's 4, as claims do.
  - Collecting sleeps until a message comes or the time is up; posting wakes the owner at once (new in the scheduler: `task_sleep_unless` and `task_wake`). It only wakes the owner if it's waiting in a collect, so a `gs_sleep` elsewhere isn't cut short.
- **init tells bootscreen** (`userland/include/bootscreen.h`): it counts the steps first (each start-up item, the name list, login), then posts "step n of m" as each is done. Only the latest matters: if bootscreen hasn't opened its letterbox yet, init tries again on its next round (every 20 ms until start-up is done, then every 500 ms as before). The name list's step comes when `nameupdate -full` ends; init still doesn't hold login back for it. With no screen, bootscreen ends and init stops telling it.
- **bootscreen** opens `bootscreen` (system-only post), draws, then fills the bar with each message. On the last step it fades: 30 steps over half a second, each worked out from the picture as it was, skipping steps if the CPU falls behind. Then it gives the screen back (black) and ends. If init said nothing for a minute it would fade anyway.
- Ink gained `ink_fill_within` (keep only the part of a shape inside another), so the bar's fill stays inside its rounded track.

Tested:

- A test program (kept out of the repo), 34 checks in QEMU: opening, a name taken twice, bad names, a 5th box, closing, posting to nobody, too big, the stamp, waiting 200 ms for nothing (200 ms), 16 then full, 16 back in order, someone else's box, a sleeping collector woken by a post at once (it waited 300 ms for a post sent after 300 ms), a name free once its program ended; and as paul: plain names and `bob/x` refused, `paul/x` fine, system-only and same-user boxes refused, an anyone box fine, the stamp showing paul's user.
- Start-up in QEMU, screendumps every 0.08 s: the bar two-thirds filled (tidy and login started), then full (the name list done), then the fade to black, then the text login on serial.
- `make run-text`: no screen, login straight away.
- Setup, login, the task menu (8 tasks: bootscreen has ended; memory as before), `tbdemo`.

### Piece 4 done (5 Dec 2026): the name

- **The fonts on the disk:** `System/Fonts/Ada.64` and `System/Fonts/Ada.64 Mono`, type TTF. The disk build now depends on `make fonts`.
- **stb_truetype v1.28** in `userland/ink/stb_truetype.h`, unchanged. Ink supplies what it needs: memory, and maths from libgs (`math.h` gained `sin`, `cos`, `atan`, `acos`, `log`, `exp`, `pow`, `fmod`; checked against the C library on Linux to about 1 part in 10^11).
- **The font checker** (`userland/ink/fontcheck.c`), our own, run on every font before stb_truetype sees it. It checks everything stb reads for what Ink asks of it: the table list and that every table lies inside the file; head, hhea, maxp; hmtx long enough; every letter's place in order and inside glyf; every simple outline's contours, flags and points inside its own space; every compound letter's parts real and never including themselves; every Unicode character map stb might choose, including format 4's search numbers (stb trusts them) and format 0's own length. A font that fails is refused with a reason ("has a compound letter that includes itself").
  - Refused for now: PostScript outlines (CFF, "OTTO"), collections (.ttc), compound letters joined by points.
  - Ink also keeps a letter number from a character map below the font's count before asking stb for its width (stb doesn't check that).
  - Not used yet, so not checked: kerning (kern, GPOS). Ink doesn't ask stb for it; text has no kerning yet.
- **Ink's text** (`userland/ink/font.c`): `ink_open_font` (reads and checks a file), `ink_font_from_memory`, `ink_text_width`, `ink_text`, `ink_font_metrics`. stb hands over each letter's outline and Ink fills it with its own filler, so letters look like Ink's shapes. Sizes are in points (the em is the size).
- **"GS/OS 64"** in Ada.64 at 26 points, white, centred under the badge on whole points so the strokes stay sharp. If the font can't be used, bootscreen says why (in grey, on the system console) and the screen goes without its name.
- **The cursor** (Paul's idea, 5 Dec 2026): straight after the 4 of "GS/OS 64", Ada.64's cursor (U+F814, the Apple IIe's checkerboard) flashes twice a second: a quarter of a second on, a quarter off, like a computer waiting to be typed at. The name stays centred on its own. bootscreen waits for init's messages only until the cursor is next due to change. A font without the cursor just has no cursor (Ink gained `ink_font_has`). Tested in QEMU with the disk slowed down so start-up took 10 seconds: GS/OS's own clock showed a change every 250 ms. At normal speed start-up takes under half a second in QEMU, so the cursor has barely shown before the fade; once the chime comes (stage 2), the fade waits for it, so it will flash a few times.
- **A silent chime until stage 2** (Paul's choice, 5 Dec 2026): start-up is so quick that the screen was gone in under half a second. The fade already waits for the chime to finish, so until the chime exists, a silent one stands in: it "starts" a second after the screen comes up and "rings" for two, so the screen shows for about 3 seconds, the cursor flashing, then fades. The text login on serial is ready straight away, as before. Chosen over a minimum time that stays for good (against the no-made-up-time rule) and leaving it fast until stage 2. Stage 2 replaces the silent chime with the real one's length (`CHIME_START_MS`, `CHIME_MS` in `bootscreen.c`). Tested in QEMU: the bar full at 0.4 s, the fade at 3.4 s.
- **The Mac window** (5 Dec 2026): `make run` opened a tiny window. QEMU's Mac window starts at 640 by 480, before GS/OS sets 1080p, and with `zoom-to-fit` it keeps that size, only fixing the shape. Now the Makefile uses plain `-display cocoa`, so the window opens at GS/OS's size: on a Retina screen, 960 by 540 points, one screen dot per GS/OS dot. Not tested on a Mac from here.
- **Retuned for 26 points** (as the font notes asked): the mock-up is now scaled 1.625 points a unit (26 / 16) instead of 1.75. The badge is about 94 by 104 points, the bar 195 by 7, and the bar's bands meet on whole points.

Tested:

- On Linux under the address and undefined-behaviour checkers: Ada.64 and Ada.64 Mono accepted and drawn; then 400,000 damaged copies (random bytes, big numbers, cut short), each either refused or opened and drawn in full (every printable letter, and widths for code points up to U+30000). Also a version with compound letters and format 0 and 6 character maps, damaged the same way. 
  - This found two real holes, both fixed: format 0's own length (stb reads that far), and Ink's filler being sent impossible coordinates by a damaged compound letter's scale (the filler now keeps points within a million points and clamps slopes that drift; also tested with 200,000 random paths with huge and tiny numbers).
- Refused as they should be: a compound letter that includes itself (fontTools itself goes round for ever on that one), an OTTO file, a font cut short, a text file. 
- In QEMU: the name drawn under the badge; a broken font put in its place gives the grey message and the badge and bar still show.

## Stage 2 done (5 Dec 2026): the boot chime

**Decided on the way (Paul's choices):**

- **The startup screen animates** (asked for when he saw it run): it comes up empty, then the logo fades in, and the bar glides to each point of real progress.
- **The chime is a WAV built on the Mac.** A recipe in the repo (`sounds/startup.py`) is played by a small instrument (`tools/build-sounds.py`, Python's own library only, so nothing to set up) into a standard WAV. It goes on the disk as `System/Sounds/Startup`, type WAV, and GS/OS plays WAV files, so any sound could replace it. Chosen over GS/OS working the sound out live (no file, but no way to play other sounds) and a recording of Paul's own (played the same way, so still possible).
- **The chime is "Swell"**: E-flat major seventh with a ninth on top (Eb, Bb, G, D, F), a mellow organ-like tone that swells in over 0.12 s and dies away over 3.2 s. Chosen over "Warm bell" (D-flat major 9, struck like a bell) and "Glass" (A major add 9, a quick rising spread; "too Windows"). Our own: not any Apple chime.

**New idea: samples.** Sound is stored as a long list of numbers, each how far the speaker cone is pushed at one moment: 48,000 of them a second for each speaker (stereo), each 16 bits. A WAV file is those numbers with a short header saying how many a second and how many speakers.

What's built:

- **The sound driver:** `kernel/hal/qemu-virt/sound.c`, virtio-sound (QEMU's virtual sound card, virtio device 25). It sets up one playing stream (16-bit, the file's rate and channels), then hands the card the sound in pieces of a twentieth of a second. Each piece is three buffers: which stream, the samples, and an answer the card writes once it has played the piece, so counting answers tells how far the sound has got.
- **The hardware layer's sound calls** (`hal.h`): `hal_sound_find`, `_can`, `_start`, `_queue`, `_done`, `_waiting`, `_stop`. The Pi will have its own.
- **The kernel's side:** `kernel/core/sound.c`. The start-up list says `Sound: ready` or `Sound: none`. `GS_CALL_SOUND` (42), system programs only (a sound server that mixes everyone's sounds comes later): `GS_SOUND_PLAY` (a `struct gs_sound`: samples, bytes, rate, channels) copies the samples and returns at once; `GS_SOUND_LEFT` says how many ms are still to play; `GS_SOUND_STOP`. One sound at a time (`GS_ERR_BUSY`); up to 16 MB (`GS_SOUND_MAX`); a kind the card can't play gives the new `GS_ERR_BAD_FORMAT`. On every timer tick the kernel collects played pieces and hands over more, keeping half a second ahead. A sound plays to the end even if its program ends.
- **Streaming (added 6 Dec 2026, for GS/BASIC's sound through GS/Term, and the sound server later):** a program can make a sound a bit at a time and hand each bit over with `GS_SOUND_MORE` in `struct gs_sound`'s `flags` (the spare field, so no new call). The bit follows the sound playing now with no gap: the card isn't stopped between bits. If nothing is playing it just starts. Only the program that started the sound can add to it (others get `GS_ERR_BUSY`), at the same rate and channels (else `GS_ERR_BAD_FORMAT`). To keep the kernel's memory small, it holds at most 8 bits, and says `GS_ERR_BUSY` while more than 2 seconds wait: try again a little later. `GS_SOUND_LEFT` counts every bit; `GS_SOUND_STOP` drops them all. Without the flag nothing changes.
- **libgs:** `gs_sound_play`, `gs_sound_add` (the same, with `GS_SOUND_MORE`), `gs_sound_left`, `gs_sound_stop`, and `gs_play_sound(path, &ms)`, which reads a WAV file (16-bit PCM, mono or stereo) and plays it (`userland/lib/sound.c`). Nothing in the file is trusted: every chunk's length is checked against what's left of the file. `gs_wav_parse` does the reading, apart, so it can be tested.
- **bootscreen** plays `System/Sounds/Startup` about a second after the logo starts to come up, and the fade waits until `gs_sound_left` says it has finished.
- **`make run`** gives QEMU a sound card played through the Mac's speakers (`-audiodev coreaudio`, `-device virtio-sound-device,streams=1`). One stream, for playing only, so macOS has no reason to ask for the microphone. `QEMU_AUDIO=...` changes where the sound goes (tests record it with `QEMU_AUDIO="wav,path=chime.wav"`). `make run-text` has no sound card. `make sounds` builds the chime; the disk build does it too.

Tested (cloud workspace, QEMU 8.2, on test disks):

- The chime recorded from QEMU's sound card: all 3.2 seconds.
- A test program (kept out of the repo), 17 checks, run twice: quiet to start; a rate the card can't play and 3 channels refused; a bad address refused; nothing to play is fine; a 1-second sound plays, says about 1000 ms left, refuses a second sound while it plays, and ends after 990 ms; 44.1 kHz mono plays; stop; 30 rounds of play and stop at odd moments, then quiet and playing again; a missing WAV, a text file and the chime itself through `gs_play_sound`.
- A user's own program is refused (`GS_ERR_DENIED`).
- The WAV reader fuzzed on Linux under the address and undefined-behaviour checkers: 200,000 damaged copies of the chime (bytes changed, lengths made huge, cut short), each refused or read safely.
- Start-up frames with the sound: empty screen, the logo fading in, the bar gliding to two thirds (start-up items, login) then on to full (the name list), the chime, then the fade once the chime has finished. Setup, login, `catalog`, `help`; `make run-text` says `Sound: none`.
- Built and booted from your folder as it stood, with the other sessions' fonts.

Streaming tested (6 Dec 2026, QEMU on a scratch disk, a test program kept out of the repo): a 440 Hz tone in 10 bits of 0.1 s through `gs_sound_add`, each added when about 50 ms was left; `GS_SOUND_LEFT` never reached 0 between them, and the recording has no gap or jump. Also: another rate or channels refused, no flag refused, another program refused, the 8-bit limit, stop, a 3-second sound then a bit refused, and the chime still plays.

Not tested: sound on Paul's Mac (coreaudio), and the new window size there.

## Stage 3 done (5 Dec 2026): keyboard and mouse

Paul's choices, asked one at a time:

**New idea: virtio input.** QEMU's keyboard, mouse and tablet are all one kind of virtio device. Each sends small events: key down, key up, moved, button pressed. One driver in the hardware layer covers them all.

- **The pointer: both kinds, the tablet in QEMU.** The driver and kernel take "moved by" events (a mouse) and "is at" events (a tablet). `make run` gives QEMU a tablet, so the Mac pointer slides in and out of the window with no grabbing. The Pi's USB mouse fits later with no change above the hardware layer. Chosen over a mouse only (grabbing on the Mac) and a tablet only.
- **Events reach programs through a new input call.** One system program at a time opens the input and collects events from a queue in the kernel; collecting sleeps until an event comes. If the queue fills, pointer moves are merged, so a key is never lost. Users' programs are refused; they'll get events from the window server. Chosen over posting to a letterbox (16 messages, too few for a moving pointer).
- **Key numbers are USB's** (HID usage codes) above the hardware layer. The Pi 400's keyboard sends them as they are; QEMU's Linux numbers are converted by a table in the hardware layer. The Mac's Command key arrives as USB's GUI key, the system key in the design notes, as do the Pi key and the Windows key. Chosen over Linux's numbers and our own.
- **Letters are worked out in libgs, from layout files**, as macOS and Linux desktops do (only Linux's old text console does it in the kernel). Programs get both the key number (for games and shortcuts) and the letter (for typing), as on macOS. Each person picks their layout; the kernel only passes key numbers on. Chosen over the kernel (policy in the kernel) and tables built into libgs.
- **The first user is the start of `System/windowserver`.** It starts when the startup screen has faded, owns the screen and input, fills the screen with #1C1C24 and shows the pointer. Keys are printed in grey on the serial console as letters, for now. Stage 4's login plugs into it. This changes "the screen stays black after the fade": it shows the dark grey and the pointer instead. Chosen over a throwaway test program.
- **The pointer is black with a white edge**, the classic IIgs look, drawn with Ink and shown by the display as the hardware pointer. Chosen over white with a dark edge and a rainbow band.
- **Key repeats are made by the window server.** The hardware layer passes on only real down and up, dropping any repeats a device sends (USB keyboards don't repeat at all). The pause and speed are each person's own settings (default about half a second, then 30 a second), set later in the Keyboard panel. Chosen over the kernel making repeats (a system-wide policy in the kernel) and trusting the device (the Pi would have none).
- **Layouts are JSON files** (Paul's choice), in `System/Keyboards`, type JSON, no extension. Each key is its USB number, then what it types plain, with Shift, with Alt, with Alt-Shift, plus a section for dead keys (two-step accents, like Alt-E then E for é). JSON has no comments, so notes can't go inside a layout.
- **Read by our own JSON reader** in libgs, checking every length and depth, fuzzed on Linux under the address checker, like the font and WAV checkers. Chosen over jsmn (it only finds where things are) and cJSON (thousands of lines, a tree of small pieces).
- **Three layouts:** `British (Mac)` (the default for now, since Paul tests on a Mac), `British` (PC, the Pi 400's UK keyboard) and `US`. A Mac's British keyboard and a PC's put some symbols in different places (Shift-2 is `@` on a Mac, `"` on a PC).

**Decided on the way (Paul's choice): the window server lends the screen to GS/Term.** GS/Term (stage 5, built early by another session) also wanted the screen. Now GS/Term asks the window server for it through the `windowserver` letterbox. The window server hides its pointer and gives the screen back, but keeps the keyboard and types each key into the front console, as the serial line would. When GS/Term ends (logout), it takes the screen back. One owner of input, as the spec says. Chosen over the window server giving up the keyboard too (two programs decoding keys) and only starting in Desktop mode (no keyboard for the CLI on screen).

### What's built

- **The driver:** `kernel/hal/qemu-virt/input.c`, virtio-input (device 18), for up to 4 devices. It asks each what it is (a keyboard has the A key; a mouse moves by; a tablet is at), hands it 64 buffers and uses its interrupt. Linux key numbers become USB ones by one table. Repeats are dropped (value 2, or a "down" for a key already down). Moves and positions are gathered until the end of each report, then sent before any button changes in it, so a click lands where the pointer is. A tablet's range is scaled to 0 to 65535, to the nearest step.
- **Device interrupts:** the first in GS/OS. The GIC needed each one aimed at CPU 0 (`GICD_ITARGETSR` in `board.c`). When an input interrupt wakes the window server and the CPU was idle, it runs at once, not at the next heartbeat.
- **The hardware pointer:** `hal_pointer_image`, `hal_pointer_move`, `hal_pointer_hide` in `hal.h`, on virtio-gpu's pointer queue (queue 1) in `screen.c`. A 64 by 64 picture with real see-through.
- **The kernel's side:** `kernel/core/input.c`, `GS_CALL_INPUT` (43): `GS_INPUT_OPEN`, `_COLLECT` (up to 32 events a call, sleeping until one comes), `_CLOSE`, system programs only, one at a time. A queue of 256; from three-quarters full, a move is merged into the one before it if that was a move too (never across a click); a full queue counts events as lost. The start-up list says `Keyboard and pointer: keyboard tablet` (or `none`). The screen call gained `GS_SCREEN_POINTER` and `GS_SCREEN_POINTER_AT`; the pointer is hidden when the screen is given back. `GS_CONSOLE_TYPE` (14, system only) types bytes into the front console as if from serial, Ctrl-T, Ctrl-N and Ctrl-E included.
- **Stopping wakes:** a program asked to stop while asleep (a long `gs_sleep`, waiting for a message or a key) is woken, so it stops at once, not up to a minute later. Found when the window server took a minute to stop. Every kernel wait loops and checks again, so waking early is safe.
- **JSON:** `userland/include/json.h`, `userland/lib/json.c`, our own reader (RFC 8259). Every string checked as proper UTF-8, nesting at most 64 deep, text at most 4 MB. A key used twice in one object and `\u0000` are refused. Errors give the line: "line 12: expected , or ]".
- **Layouts:** `userland/include/keyboard.h`, `userland/lib/keyboard.c`: `gs_keyboard_open`, `gs_keyboard_type` (a key and the modifiers held give 0, 1 or 2 characters), dead keys, Caps Lock (Shift's letter only where the plain one is a small letter, so 2 stays 2), `gs_key_name`. Ctrl or the system key held types nothing (a shortcut).
- **The layout files:** `disk/keyboards/*.json`, on the disk in `System/Keyboards` under their own `"name"`: `British (Mac)`, `British`, `US`. One key per line, so they're easy to read and change. British (Mac) follows the key numbers QEMU's Mac window sends: the § key as 0x64, the ` key by Z as 0x35.
- **`System/windowserver`** (`userland/system/windowserver.c`): init starts it once the startup screen has gone (a service that may finish: with no screen it ends with 0 and isn't restarted). It fills the screen with #1C1C24, shows the pointer (black, white edge, drawn with Ink on whole points so its straight edges are crisp), follows the tablet or mouse, keeps track of the modifier keys one by one (letting go of one Shift with the other held still counts), makes repeats (500 ms, then every 33 ms), and prints keys and clicks in grey on the system console. While lent, keys go to the front console as xterm's codes (arrows `ESC [ A`, with modifiers `ESC [ 1 ; m A`, Backspace 127, Ctrl and a letter its control code).
- **GS/Term:** asks for the screen each time it finds it busy (`userland/include/windowserver.h`, `WINDOWSERVER_LEND_SCREEN`), so it works whichever starts first.
- **`make run`** adds `-device virtio-keyboard-device -device virtio-tablet-device`. `make run-text` has neither.

### Tested (cloud workspace, QEMU 8.2, test disks)

A small VNC client (kept out of the repo) stands in for the Mac window: it moves the tablet, clicks and types, and receives the pointer's picture from QEMU. QEMU's `screendump` doesn't include the hardware pointer, so screenshots are the screen with that picture drawn on at the pointer's place.

- The screen dark grey with the pointer; clicks reported at exactly the dots sent, corners included (0,0 and 1919,1079); right button and wheel.
- Keys through QEMU's monitor: `@` `"` `#` `€` on British (Mac); Alt-E then E gives é, then U gives Ü, then X gives ´x; Caps Lock gives A but 2 stays 2; § and ±; F5; keypad; Ctrl-C and Command-Q type nothing; a held key repeats 30 times in 1.5 s.
- A mouse instead of a tablet: moves from the middle, stopping at the screen's edges.
- The queue, with a test program (kept out of the repo) not collecting for 5 s while 1,200 moves and 6 key presses came in at 1,000 a second: 212 events, every key in order, moves merged after three-quarters full, nothing lost, the last position exact.
- Stopping the window server from the task menu: it stops at once (after the fix above), init starts it again, and the pointer comes back.
- With GS/Term: a CLI login, GS/Term borrows the screen (pointer hidden), and keys typed in the "window" run `cat -v` and type `@é#` at the prompt; Up brings back history; Ctrl-T opens the task menu; `logout` typed there ends GS/Term and the window server takes the screen back with the pointer.
- `make run-text`: `Keyboard and pointer: none`, no window server, login and `tbdemo` as before.
- The JSON reader and layouts on Linux under the address and undefined-behaviour checkers: 30 layout tests, 11 broken layouts refused with reasons, and 200,000 damaged files, each refused or read safely, agreeing every time with a strict standard check.

Found along the way: QEMU itself drops whole reports when a device's 64 buffers fill in one instant (1,200 moves sent in under a millisecond). A real mouse sends 60 to 125 a second, and GS/OS hands buffers back at once from the interrupt.

### Not tested, and known

- Not on Paul's Mac: whether the Mac pointer shows on top of GS/OS's in the window (two pointers), whether § and ` come through swapped on a British Mac keyboard, and whether QEMU's window keeps Command-key shortcuts (Command-Q quits QEMU).
- The Alt layers of `British (Mac)` and `British` are from what macOS's and Windows' layouts type, not checked against real machines. Left Alt is treated as AltGr on the PC layout.
- The layout, repeat pause and speed are the defaults: per-person settings wait for the graphical login. Before anyone logs in, keys and clicks are printed at the login prompt on serial, so they can land in the middle of it.
- **Waiting for several things at once:** at first the window server polled (its letterbox every 100 ms, the borrower every half second). Fixed the same evening with bells (below): it now sleeps until something happens.
- A mouse moves one dot per step, with no speed or acceleration yet (the Mouse panel).

## Bells (5 Dec 2026, after stage 3): waiting for several things at once

**Paul's choice: bells, like the Amiga's signals.** Chosen over a list passed in each call (Unix's `poll`: more code, growing with every new source) and putting everything through letterboxes (stretching them to fit input). macOS (kqueue) and Linux (epoll) keep a registered list in the kernel because servers watch thousands of network connections; if GS/OS ever needs that, a call like theirs can come alongside, as macOS keeps Mach ports beside kqueue. Built before stage 4 so the graphical login doesn't sit on polling.

- **Each program has 32 bells** (`bells` and `bell_mask` in `struct task`). Each thing it waits on is given a bell: `gs_box_bell(box, n)` rings on each post, `gs_input_bell(n)` when keys, moves or clicks come, `gs_screen_bell(n)` once, when the screen is next given back (opening the screen yourself ends that watch).
- **`gs_bell_wait(bells, ms)`** (`GS_CALL_BELL` 44, `GS_BELL_WAIT`) sleeps until any of them rings or the time runs out, and gives (and takes) the bells rung, 0 if none. A bell rung while the program wasn't waiting stays rung, so nothing is missed. `GS_BELL(n)` is bell n's bit.
- **`gs_bell_ring(task, bells)`** (`GS_BELL_RING`): one program rings another's, if it's the same user's, or any for the system.
- Kernel: `task_ring` and `task_bell_wait` in `sched.c`, about 50 lines; each source calls `task_ring`. Ringing is safe from interrupts.
- **The window server** sleeps on three bells (input, its letterbox, the screen) and a key repeat's time. No more polling: it wakes only when there's something to do. A crashed or stopped GS/Term gives the screen back too, and the window server takes it at once.

Tested in QEMU (test disk; a test program kept out of the repo), 21 checks: no bells gives 0 at once; nothing rung gives 0 after the time (200 ms); a post rings its bell at once and the letter is there; a bell taken by a wait is gone; a bell rung while not waiting stays rung; waiting for another bell ignores it, and it stays; another program rings one, waking the waiter after 300 ms; two rung before waiting are both given; ringing the system's task as paul refused; ringing a missing task; bell 32 refused, -1 (none) fine; a user's program can't take the input or screen bell. The window server on bells: typing into GS/Term, logout handing the screen back with the pointer, GS/Term stopped from the task menu handing it back, clicks, and 30 repeats in 1.5 s.

## Stage 4 done (5 Dec 2026): the graphical login

Paul's choices, asked one at a time:

- **A new program draws it: `System/loginwindow`** (SYS), like macOS's loginwindow. It borrows the screen from the window server, which keeps the pointer and sends it keys and clicks. Chosen over the window server drawing it (it would hold login code, breaking "it never draws what's inside a window") and over `System/login` drawing it (two owners of input, and one big program).
- **Only `System/login` checks passwords.** The login screen posts the name and password to login's letterbox and waits for the answer, so serial and the screen can never disagree.
- **After login, Desktop mode goes to GS/Term for now**, with a grey note: "The desktop isn't built yet, so you're in the CLI for now." One line in login changes when the desktop exists. Chosen over an empty desktop with only Log Out, and over sending Desktop people back to the login screen.
- **Serial and the screen at once: first one in wins.** Logging in on either makes the other go away. The session shows on both (GS/Term copies serial), with no second login. At logout, both logins come back. Chosen over the screen taking over serial (breaks tests and SSH) and two sessions at once (left for SSH).
- **Each icon is the person's colour with the first letter of their name** in white Ada.64 (39 points, three dots a stroke). Now replaced by each person's picture, keeping the letter for anyone without one: see "People's pictures" below. Chosen over a person shape and two letters (GS/OS keeps only a user name).
- **Picking someone: the others fade away and the picked icon glides to the middle** (0.35 s, slow-fast-slow), like macOS today. The password field appears under it, with a ← button beside it; Esc does the same. Chosen over a ring on the picked icon with the row left as it is, and one person at a time.
- **Shut Down and Restart are in the badge's menu at the top**, not buttons at the bottom (Paul's change to the design notes). Both act at once, with no question: nobody is logged in, so nothing can be lost. The screen fades to black, then login asks programs still running to quit and turns off, as `shutdown` at the login prompt does.
- **A slim menu bar across the top**, the same bar the desktop will have: the badge on the left, the time and date on the right. Chosen over a lone badge and a big clock (a one-off look) and both.
- **Nobody is picked at first, unless there's only one person.** Then they're already in the middle with the field ready. Chosen over the last person (it tells anyone at the computer who used it last) and never picking.
- **A new disk shows a welcome note** ("Welcome to GS/OS 64. Finish setting up in the terminal.") and setup stays on serial. (Replaced on 7 Dec 2026 by the setup assistant: see "The setup assistant" below.) Login tells the login screen when the first person exists. A graphical setup waits for windows.
- **The menu bar uses Ada.64 for now.** The font is set in one place (`FONT_PATH` in `loginwindow.c`), so Kare.12 or Kare.64, the menu fonts being drawn in another session, drop in once one is on the disk.

Small calls made in building (Paul to change any): a 24-hour clock ("Sat 5 Dec  20:41"), updated each minute; names shown with a capital ("Paul"); everyone in `System/Accounts` is shown (as `System/Users` lists them); a wrong password shakes the field and empties it, after the same 1-second wait as serial; Left and Right move a white ring between people, Return or Space picks; Ctrl-Space opens the badge menu (as in the Toolbox), Up and Down move in it, Return chooses, Esc closes; the field shows dots, the IIe checkerboard cursor flashing after them, and "Password" in grey when empty.

### How it works

**New idea: borrowing the screen.** The window server owns the screen, the keyboard and the pointer. It lends the screen to one system program at a time, and stays in charge of who has it, so programs never race for it.

1. The borrower opens a letterbox of its own and calls `gs_borrow_screen` (libgs, `userland/lib/windowserver.c`), which posts `WINDOWSERVER_LEND_SCREEN` with its letterbox's name and how it wants keys.
2. The window server steps aside as soon as the screen is free and posts `WINDOWSERVER_LENT` back. Only then does the borrower open the screen. At start-up the startup screen still has it, so the login screen is given it straight after, and the window server's grey never shows.
3. Keys go one of two ways: typed into the front console as if from serial (`WINDOWSERVER_TYPE_KEYS`, GS/Term, pointer hidden), or posted to the borrower's letterbox as `WINDOWSERVER_EVENTS` (`WINDOWSERVER_SEND_EVENTS`, the login screen, pointer shown). A letter carries up to 10 events (`struct ws_event`: key number, the letters it typed from the keyboard layout, the modifiers, where the pointer is); pointer moves are merged, so only the latest goes.
4. When the borrower ends or closes the screen, the window server takes it back. One asking while it's lent (GS/Term, while the login screen fades) is next in line.

GS/Term uses `gs_borrow_screen` too now (its own letterbox, `gsterm`), so it no longer asks again every 100 ms.

**The pointer belongs to whoever holds input** (kernel `screen.c`): the window server can move it and change it while another program has the screen. With nobody holding input it's the screen owner's, as before. It's hidden when the input holder lets go, or when it hides it (lending to GS/Term).

**Login waits on serial and its letterbox at once**, with bells. New kernel call: `GS_CONSOLE_KEY_BELL` (15), `gs_console_key_bell(n)`, rings a bell when a key comes on the caller's console. Login's serial prompts now type a key at a time in its own loop, so letters from the login screen are seen meanwhile. Login's letterbox is `login`; the login screen's are `loginwindow` (from login) and `loginwindow.input` (from the window server). Messages are in `userland/include/loginwindow.h`: `LOGIN_CHECK`, `_OK`, `_WRONG`, `_GO_AWAY`, `_SHUT_DOWN`, `_RESTART`, `_PEOPLE_CHANGED`.

**Shared drawing:** the badge (`ink_badge`), the rainbow (`ink_rainbow`) and one step of a fade (`ink_dim`) moved into Ink (`userland/ink/look.c`), so the startup screen and the login screen share them, and the desktop's menu bar will too.

**Start-up and login:** login starts `System/loginwindow` whenever nobody is logged in. With no screen (`make run-text`) it ends at once and login works on serial as before.

**Colours:** the login screen shows each person's colour, read (as the system) from their own `Home/Settings/System Settings.ini`, which is otherwise private. Paul's design shows it on purpose.

## People's pictures (5 Dec 2026, built)

Each person shows on the login screen as a picture from Paul's set of 20 (`docs/designs/user-pictures`, made by `tools/user-pictures.py`), not just a letter.

**Paul's choices:**
- **Our own SVG reader in Ink**, over pictures turned into dots on the Mac at build time, and over a ready-made SVG library. The pictures stay sharp at any size and at 4K.
- **The picture as drawn, with a 3-point ring in the person's colour** round it. The keyboard's white ring sits outside that. Chosen over the picture alone and over a picture tinted to their colour.
- **Where they live:** the pictures are in `System/Pictures/People`, each named as in its SVG's `aria-label` ("Vacuum tube"). Each person's own `System Settings.ini` says which is theirs: `picture = Vacuum tube`.
  - A new account gets one at random (setup and `user add`), preferring one nobody else has.
  - An account from before pictures gets one at its next login. Until then it keeps the letter.
- **Changing it:** a Picture drop-down in System Settings' Appearance panel, chosen by name.

**What was built:**
- **The SVG reader** (`userland/ink/svg.c`): `ink_open_picture`, `ink_picture_from_memory`, `ink_picture_size`, `ink_draw_picture(c, pic, x, y, w, h, opacity)`, `ink_dispose_picture`. It reads a picture once into shapes, then draws it at any size, fitted and centred (SVG's usual "meet"). `ink_draw_picture_stretched(c, pic, x, y, w, h, left, top, right, bottom, opacity)` (added 10 Dec 2026, for themes) fills the box exactly instead: one unit is one point, the edges keep their size and only the middle stretches, so round corners stay round and lines keep their width (`docs/theme-speed-test.md`).
  - It reads: `svg`, `g`, `path`, `rect`, `circle`, `ellipse`, `line`, `polyline`, `polygon`, `clipPath` (nested up to 4 deep), `defs` (`title`, `desc` and `metadata` are skipped); paths with every command (M L H V C S Q T A Z); `transform` (matrix, translate, scale, rotate, skewX, skewY); fill, stroke, stroke width, caps, joins, miter limit, opacity; `style=""`; colours by hex, `rgb()` and a few names.
  - **Added 10 Dec 2026, for themes** (`docs/theme-speed-test.md`): colours as `rgba()`, `hsl()`, `hsla()`, `#rgba`, `#rrggbbaa`, `currentColor` and the 148 CSS names; `<use>` and `<symbol>` (defined before, up to 8 deep, never inside itself); `<style>` sheets with tag, `.class` and `#id` selectors, inside and `>`, read before the picture wherever they are, and applied in CSS's order (attributes, then the sheet by specificity, then `style=""`). Animation and `:hover` rules are skipped. Dashed lines (`stroke-dasharray`, `stroke-dashoffset`): cut as the picture is drawn, so a stretched picture keeps its dash lengths as it keeps its line widths. Text (`<text>`, `<tspan>`): turned into outlines as the picture is read, in GS/OS's own fonts from `System/Fonts` (Ada.64, Ada.64 Mono, Woz.40; any other font is Ada.64, Paul's choice), so it's moved, clipped, stretched and filled like any shape. `ink_text_outline` in `font.c` gives Ink's letters as outlines for it. Even-odd fills (`fill-rule`, `clip-rule`; `ink_path_even_odd` in Ink). Filters for shadows and glows (`feGaussianBlur`, `feDropShadow`, `feOffset`, `feFlood`, `feComposite`, `feMerge`, `feColorMatrix`, `feBlend`): a filtered shape or group is drawn onto a clear block, filtered, then laid on the canvas (`ink_blur`, `ink_draw_dots` in Ink). Animation elements and other namespaces' elements (an editor's own) are skipped, as never drawn.
  - It refuses anything it can't draw, with a reason ("uses filters, masks or markers, which GS/OS can't draw yet"), rather than drawing it wrong. Refused for now: patterns, filters, masks, markers, dashes, text, images, the even-odd fill rule, `<style>` sheets.
  - **Gradients** (added 7 Dec 2026, for Rex Rocket's close-ups; Paul's call): `linearGradient` and `radialGradient` with their `stop`s (offset, `stop-color`, `stop-opacity`, as attributes or in `style=""`), `gradientUnits` (the shape's box by default, or the picture's units), percentages, `gradientTransform`, `spreadMethod` (pad, reflect, repeat), a focal point (`fx`, `fy`), and `href` to borrow another gradient's stops and settings. Used as `fill="url(#id)"` or `stroke="url(#id)"`, defined before the shape, like clips. Up to 1024 gradients of 16 stops (128 until 12 Dec 2026; Little Foxcroft's painted rooms have hundreds). A gradient of one length-less line or one stop is its last colour; one with no stops draws nothing, as SVG says.
  - In Ink: `ink_gradient` and `ink_fill_gradient`, through the same fill as flat colours. Each fill works out 256 colours along the gradient (mixed with their see-through amounts taken in, so a fade to clear doesn't go grey), then each dot looks its colour up.
  - Tests: `tools/svgpng` draws any SVG with Ink on Linux or a Mac, to PNG. `tools/svgtest/run.py` checks 23 gradient cases by measuring colours where the SVG standard says what they must be (and that bad ones are refused with the right reason). All 75 SVGs GS/OS already draws came out byte for byte the same before and after.
  - Limits: 1 MB, 8,192 elements, 32 deep, a million numbers, 64 clips.
- **New in Ink:** cubic curves (`ink_cubic_to`), strokes (`ink_stroke`: caps, joins, miters), closed outlines, and filling inside up to 4 clips (`ink_fill_within_all`). `ink_read_file` (`userland/ink/files.c`) is shared by fonts and pictures. libgs gained `tan`, `atan2` and their float forms.
- **Accounts** (`accounts.h`): `pictures_path`, `pictures_list`, `account_picture` (theirs, if set and still there) and `account_give_picture`.
- **The disk:** `make` runs `tools/user-pictures.py` into `build/pictures` and adds each SVG to `System/Pictures/People`.
- **The login screen** loads each person's picture once and draws it in `draw_face`. Anyone without one still gets their letter.
- **System Settings:** Picture, under CLI Colour in Appearance. (*Since 8 Dec 2026 your own settings wait for Save, a button and ^S, and closing with changes not saved asks Save, Don't Save or Cancel; Apps still changes at once. Paul's choice.*)

### Tested

- On Linux under the address and undefined-behaviour checkers: all 20 pictures drawn and compared with cairosvg (a mean difference of at most 0.22 out of 255 a dot). A test file with arcs, S and T curves, polygons, joins, `style`, matrices, skews and opacity matched to within 4 dots. 14 refusal cases gave the right reasons. 400,000 damaged files: each refused with a reason or drawn in full, with no checker errors and no hangs. This found one hang (numbers after a path's Z), now fixed.
- In QEMU on a test disk: setup gave Paul a picture; `user add` for sam, bob, ann and joe printed each one's picture, all different; the login row showed them with their rings, the keyboard ring, picking and the password field; the Picture drop-down opened on Paul's own, choosing Red LED saved it and the login screen showed it after logout; an account with no settings file (as from before pictures) showed its letter, then after logging in on serial got a picture nobody had (Space invader); `make run-text` as before.

### Known

- **New people's colours** (Paul's choice, A): `user add` picks a colour at random, preferring one nobody has yet, as pictures are picked (`account_pick_colour`; `account_colour` reads anyone's from their settings). Before this everyone added got Blue, so rings vanished on blue pictures. Tested: Paul Blue, then six added people got red, yellow, orange, purple, green, then yellow again. A ring can still match a picture's own background by chance; that person can change either in System Settings.
- The drop-down's ▾ showed as "?" in GS/Term: Ada.64 had no ▾. Fixed (below, "Eight characters added to Ada.64").
- If your picture has gone from the folder, the drop-down shows the first one until you pick (a drop-down always shows a choice). Nothing is saved until you do, and login gives you a new one.
- Group opacity is applied shape by shape, so overlapping parts of a see-through group look a little darker than in a browser. None of Paul's 20 do this.
- Test tip: the startup screen holds the keyboard until it has gone (about 6 s), so keys sent earlier are dropped. Wait for the login screen's menu bar before pressing keys.

### Stage 4 tested (cloud workspace, QEMU 8.2, test disks)

Keys through QEMU's monitor (`sendkey`), clicks through a small VNC client, screenshots with `screendump` (the pointer drawn on from VNC's copy of it).

- A new disk: the welcome note, setup on serial, then the one person already picked with the field ready.
- Three people (blue, red, green): the row, the ring moving with Right, Return picking, the others fading and the field coming up; a wrong password shaking the field (frame by frame) and emptying it; Esc back to the row; clicking Bob and logging in.
- Logging in on the screen with "pa" half typed at the serial prompt: serial says "sam logged in on the screen", GS/Term comes up, no second login.
- Logging in on serial: the login screen fades away, GS/Term comes up. Logout brings the login screen back.
- Desktop mode: GS/Term with the grey note.
- The badge menu by clicking (Restart restarted GS/OS) and by Ctrl-Space, Down, Return (Shut Down turned off).
- Keys from the QEMU window typed into GS/Term after a screen login (`catalog`), the task menu (Ctrl-T) on GS/Term, `logout` typed there.
- The window server's pointer hide when lending to GS/Term returns OK (QEMU's VNC doesn't report a hidden pointer, so it was checked from inside).
- `make run-text`: no screen, the serial login and a session as before.
- Paul's folder as it stood at 21:00, with the other session's fonts, built and ran: setup, login on the screen, logout.

### Not tested, and known

- Not on Paul's Mac: the login screen in the QEMU window (Command-key shortcuts, the Mac pointer over ours).
- The glide when picking takes 0.35 s, quicker than the test's screenshots can catch; its frames weren't checked one by one (the shake's were).
- If a program asked to quit cancels a Shut Down or Restart from the menu, the screen stays black for up to 10 seconds, then the login screen comes back.
- If a borrower crashes after being told the screen is its own but before opening it, the window server waits for the screen for ever. Not seen; it would need the window server to notice the task ending.
- At start-up the login screen looks for the window server's letterbox every 20 ms while the startup screen has the screen (a few seconds), because the window server only starts once the startup screen has gone. With the screen free and no window server for 5 s, it takes the screen itself.
- Typing on serial after GS/Term starts shows the welcome twice on serial (GS/Term's first redraw replays the console). It was like this before stage 4.
- No Caps Lock warning in the password field yet.

## Stage 6 (windows): decisions so far

Pieces, in order: shared memory; the window server stacking plain windows; the Toolbox's graphics back end (`tbdemo` in a real window); the look. Each with Paul's questions first and a screenshot once working.

- **Shared memory: the program makes the block and gives it** (Paul's choice A, 5 Dec 2026). A program asks the kernel for a block and names the program it gives it to; the kernel gives the block a number, which the program posts (for windows, to the window server). The kernel keeps the block until both have let go. The receiver can be given it read-only. The memory counts against the maker's own limits. General, so a sound server or a shared clipboard can use it later. Like macOS's IOSurface and Wayland. Chosen over the window server making and lending each block (the server pays for every window) and over named blocks like letterboxes (more names to manage; blocks outliving both programs).
- **Two pictures per window: double buffering** (Paul's choice B, 6 Dec 2026). The program draws into the back picture while the screen shows the front one, then posts "swap". The window server swaps them and says when the old one is free to draw into again, so a half-drawn picture (tearing) never reaches the screen. Twice the memory per window (a full-screen window at 2K is about 15 MB a picture). The Toolbox does the swapping, so programs never see it. Like macOS and Wayland. Chosen over one picture and accepting the odd flicker, and over the window server keeping its own copy of each window (it would pay for every window again, and copy on every change).
- **Resizing makes new pictures at the exact size** (Paul's choice A, 6 Dec 2026). The program makes a new pair that fits; once the window server has swapped to them, the old pair is freed. No memory wasted, smallest code. How quick a 15 MB block is to make while dragging is to be measured in QEMU; if it's slow, rounding blocks up can be added inside the Toolbox later with nothing else changing. Chosen over blocks rounded up (smoother, some waste, a shrink rule) and screen-sized pictures (about 30 MB for every window).
- **Live resizing** (Paul's choice A, 6 Dec 2026). The program draws again at each size while the grip is dragged, so the content reflows as you go, as on macOS today. Moving a window is always live (the window server only copies the same picture to a new place). If measuring shows live resizing is too slow, the window server can fall back to an outline without the program knowing. Chosen over an outline drawn once on letting go (IIgs and classic Mac) and over stretching the old picture until letting go (blurry mid-drag).
- **The name: shares** (Paul's choice A, 6 Dec 2026). Calls `gs_share_make`, `gs_share_give`, `gs_share_open`, `gs_share_drop`. Plain, says what it does, clashes with nothing. Chosen over noticeboards (could be read as a circuit board) and slates.
- **The window server draws the frame; the program draws only the inside** (Paul's choice B, 6 Dec 2026). The frame is the title bar with its pinstripes, the close and zoom boxes, the info bar, the key bar strip and the resize grip. Every window looks the same; a frozen program's window can still be dragged or closed; the frame code lives in one place, not in every program; on resizing the frame keeps up at once while the inside catches up. The info bar's and key bar's text are sent to the window server as words. The shares (two pictures) hold only the inside. "The window server never draws inside windows" still holds. Chosen over the Toolbox drawing the whole window (a frozen program freezes its frame; frames could differ) and over the Toolbox drawing the frame and telling the server where its parts are (frame code in every program, and the server trusting each program's map).
- **Where a new window appears: the program suggests, the window server decides** (Paul's choice C, 6 Dec 2026). A program may suggest a spot, ask to be centred (dialogs), or say nothing. The window server keeps every window on the screen, cascades windows with no suggestion (each a little down and right of the last), and remembers where each program's windows were last, so a program opens where it was left. Chosen over the program placing its windows alone (piles up, can go off screen) and the window server placing everything (programs can't place a dialog or palette).
- **A click on a window at the back** (Paul's choice C, 6 Dec 2026): it comes to the front. Clicks on the frame act at once (dragging the title bar, the close and zoom boxes, the resize grip, the scroll bars); clicks inside only bring the window forward, and a second click acts, as on the IIgs. Roughly macOS. Chosen over the first click only ever bringing it forward (IIgs, classic Mac) and over every click acting at once (Windows, most Linux desktops).
- **Desktop mode, until the Finder exists: an empty desktop with GS/Term in a window** (Paul's choice A, 6 Dec 2026). The dark desktop and the slim menu bar, the badge menu with Log Out, Restart and Shut Down, and GS/Term as an ordinary window, so commands can be typed and programs started, their windows opening beside it. CLI mode stays exactly as now (GS/Term on the whole screen). This answers "how the CLI and the desktop share the screen" in Still to decide. Chosen over an empty desktop alone (programs started from serial) and over a key flipping between a whole-screen GS/Term and the desktop.
- **The Toolbox in a real window: cells for placing, real graphics for drawing** (Paul's choice B, 6 Dec 2026). A cell becomes an 8 by 16 point box, used only to place things. Buttons, check boxes, radio buttons, drop-downs, lists, tabs, bars and alerts are drawn properly with Ink (rounded, smooth, in Ada.64); text areas (GS Edit) stay in Ada.64 Mono so columns line up. Keeps "write once": GS Edit, System Settings and the task menu run in a window unchanged. Chosen over drawing the cell grid as GS/Term does (looks like a terminal in a window) and over programs measuring in points in graphics (two layouts per program).
- **Text or graphics: by how the program was launched** (Paul's choice A, 6 Dec 2026). Launched from a terminal or the CLI (any shell prompt, GS/Term's window included): the text Toolbox. Launched in the GUI (the Finder later; for now an `open` command typed in GS/Term, as on macOS): the graphics Toolbox. The launcher asks the kernel to mark the program "launched on the desktop"; the kernel stamps it (it can't be faked, it isn't passed on to programs that one starts, and it only works in that person's desktop session), and `tb_start` asks for it. Programs never choose, so "write once" holds; GUI-only features are left out in text. So the same program can run as both at once: GS Edit in a window, and GS Edit in text inside GS/Term. Chosen over a `-gui` word on the command line (seen by every program, and typeable where it can't work) and over going by the console (launching from the terminal would give a window).
- **One GUI copy per person; text copies always separate** (Paul's choice B, 6 Dec 2026). If a person's GUI copy of a program is already running, launching it in the GUI again hands it the file instead, and it opens a new window (as on macOS); the Finder needs this for double-clicks. Each text launch is its own copy, one per shell, as now. Needs a letterbox per program for the person (named like `paul/GS Edit`) and a new `TB_EVENT_OPEN` ("open this file"); `open` posts to that letterbox if it's there, and launches the program if not. Chosen over a copy per launch (two sets of menus, easy to switch between programs without noticing) and over each program choosing in `package.info` (another setting; every Toolbox program wants this).
- **The same file in two copies: the Toolbox claims it, for every program** (Paul's choices A and A, 6 Dec 2026). A window says which file it shows (a call like `tb_window_file`, used by Standard File's Open and Save and by a program opening a file named on its command line), and the Toolbox claims the file (`GS_CALL_CLAIM`, which already exists). If another program holds the claim, the window opens read only with a note ("notes.txt is open in another copy of GS Edit"); Save As still works. The claim goes when the window is disposed, moves with Save As, and is freed by the kernel if the program ends or crashes. Programs have no choice, so nobody can write one that stomps on another's file. Chosen over a date check when saving (finds the clash only after the work is done; can be added later for changes by non-Toolbox programs).
- **Claims are binding, but only on changing** (Paul's choice A, 6 Dec 2026, with his rule). While a program holds a claim, the kernel refuses anything another program needs U or D for: writing, renaming, moving, deleting, setting the type (`GS_ERR_BUSY`). Reading, and so copying, still works for everyone. It fits the existing access checks, so it goes in one place. Chosen over keeping claims polite (a program that skips the Toolbox, or `copy` onto the file, could still overwrite it). To build: the 4-claims-a-program limit raised; claims tied to the file itself rather than the path as typed (so another spelling of the same path can't slip past); every program that writes files checked first (`copy`, `move`, the shell's `>`, GS BASIC's files, `System/nameupdate`).
- **Settings: write only what changed** (Paul's choice A, 6 Dec 2026). Two copies of a program (GUI and text) share one settings file. When saving, libgs's `settings.c` re-reads the file, puts in only the lines this copy changed, and writes it back, holding a brief claim so two copies saving at once take turns. Fixed once in libgs, for every program. The other copy sees the change when it next reads its settings. Chosen over last save wins (a known way to lose a change) and over copies telling each other at once (a new message; can be added later).
- **One Scrap for each person, kept by a small system program** (Paul's choice B, 6 Dec 2026). Copy and paste work between every Toolbox program and between copies (GUI, text, the serial line). A system program, started by login for each person's session, holds the Scrap in memory; the Toolbox reaches it by letterbox, and big copies go in a share. No disk writes, and ready for pictures later. Programs don't change: the Toolbox's cut, copy and paste use it. Its name, and what happens to the Scrap at logout, to agree when it's built. Chosen over a file in the person's home (disk writes on every copy) and over leaving it per program.
- **How the Toolbox's drawing becomes graphics: the managers say what to draw, each back end draws it its own way** (Paul's choice A, 6 Dec 2026). The managers stop writing cells and call a small set of drawing calls ("a button here, this size, this name, default, has the keys", "a check box, ticked", "a list row, highlighted", "text in Mono"). The text back end turns each into today's cells, so text looks exactly as now; the graphics back end draws each with Ink at 8 by 16 points a cell. Layout stays in one place; only the back ends know cells or dots; each back end redraws only what changed. Built in steps, checking text looks identical after each before any graphics are drawn. Chosen over labelling each cell and rebuilding shapes from them (guessing, fragile) and over two painters per control (layout doubled, managers touching dots).
- **Menus in graphics: the window server draws them, the program describes them** (Paul's choice A, 6 Dec 2026). One menu bar along the top, the window server's (badge, name, clock), shows the front program's menus. The Toolbox sends the window server a description of its menus (titles, items, shortcuts, ticks, greyed out) in a share, since it can be bigger than a letter, and sends only what changed after that. The window server draws the bar and opens the menus; a choice comes back to the program as `TB_EVENT_MENU`, as now. Every menu looks the same, and a frozen program's menus still open. Chosen over the program drawing each open menu (a round trip on every click; a frozen program's menus wouldn't open) and over a menu bar in each window (against the design notes).
- **Opening the desktop's menu bar from the keyboard** (Paul's choice C, 6 Dec 2026). Keyboard shortcuts are always good in the GUI too. Ctrl-Space goes to the front window like any key: in a GUI program the Toolbox opens the desktop's bar with it, and in GS/Term it goes through to the text program inside, which opens its own menus. The system key and Space (Command on a Mac, the Windows key on a PC, the Pi key on the Pi 400) always opens the desktop's bar, even from GS/Term. Left from the first menu reaches the badge menu. Menu shortcuts on the desktop use the system key. If the system key can't be used (on a Mac, macOS keeps Command-Space for Spotlight, so QEMU may never see it: to check), Ctrl-Alt takes its place. Chosen over Ctrl-Space alone (from GS/Term the desktop's bar can't be reached) and over a separate key such as F10 (the habit doesn't carry over from text).
- **A window's inside snaps to whole cells** (Paul's choice A, 6 Dec 2026). While resizing, the inside grows and shrinks a whole cell at a time (8 points across, 16 down), so there are never half cells or odd strips at the edges, and nothing redraws until a cell is gained or lost (as macOS's Terminal does). Programs can give a smallest size (and a largest, if they want), so a dialog can't be squashed until its controls overlap. Chosen over any size with a strip left over and over stretching the spacing (text shifts by fractions; mono columns stop being exact).
- **The zoom box: your size and a zoomed size, as on the IIgs** (Paul's choice A, 6 Dec 2026). Zoom switches between the size you dragged the window to and its zoomed size. By default the zoomed size fills the screen below the menu bar; a program can set its own (GS Edit might choose 100 columns and the full height). Snapped to whole cells; instant, no animation for now. Chosen over always filling the screen (Windows' maximise; very long lines on a wide screen) and over fitting the content (macOS; the program must keep saying how big its content is). A can do that too for a program that wants it.
- **GS/Term in a window: it opens a plain window and keeps its own drawing** (Paul's choice A, 6 Dec 2026). In Desktop mode GS/Term asks the window server for an ordinary window (libgs's window calls) and draws its grid into the window's pictures instead of onto the screen; its terminal code is unchanged. Resizing the window changes the console's rows and columns, so programs inside are told the new size. Its letters use the Toolbox's cell (8 by 16 points). CLI mode keeps the whole screen, as now. Paul's note: some day GS/Term may be rewritten on the Toolbox, though it can never run as text itself (it is the terminal), so it may always stay an outlier; to see. Chosen over rebuilding it on the Toolbox now (a big rewrite; the Toolbox isn't built for escape codes; CLI mode at risk).
- **One GS/Term window per shell** (Paul's choice A, 6 Dec 2026). Each shell has its own GS/Term window; New Shell (Ctrl-E, or GS/Term's menu) opens another, and closing a window closes its shell. Keys typed into a window go to its shell. Needs the kernel to keep a copy of each shell's output, not only the front one's (`GS_CONSOLE_MIRROR` today), a contained change in `console.c`. The 7-shell limit stays for now. Like macOS's Terminal. Chosen over one window switching shells with Ctrl-N (one shell visible at a time) and over one window with tabs (the same kernel change, still one visible, tabs drawn outside the Toolbox).
- **`open` gives the prompt back at once, and the program has no console** (Paul's choice A, 6 Dec 2026). `open` launches the program in the GUI (or hands the file to the copy already running) and returns straight away. The program isn't attached to the shell: what it prints goes nowhere for now, and to the system log once there is one. The same as when the Finder launches things later. Like macOS. A `-w` switch to wait could come later. Chosen over its text showing in the shell (messy; closing the shell would stop it) and over the shell waiting until it quits (the shell tied up).
- **GS/Term's menus: a small set now** (Paul's choice A, 6 Dec 2026). Shell: New Shell, Close Shell. Edit: Paste (types the Scrap into the shell). Shortcuts with the system key (Ctrl-Alt as the fallback). The menu format the Toolbox sends to the window server lives in libgs, so GS/Term uses the same one. Copy comes later, with selecting text by mouse. Chosen over no menus (an empty bar, no Paste) and over the full set now (selection and a View menu: too much for piece 3).
- **GUI-only features in text: the Toolbox notices and says so** (Paul's choice B, 6 Dec 2026; *built 7 Dec 2026, step 8: see "Piece 4, step 8"*). No flag for programmers to get right. The Toolbox knows which of its calls are GUI-only. In text, if one is made while the program is handling a menu choice, the Toolbox shows a Note, "This needs the desktop.", and greys that item out for the rest of the run. Works because a program handles one event at a time. A GUI-only call made later (from a timer, say) can't be tied to an item and is quietly ignored, as rule 2 already says. Chosen over a flag that hides items (relies on the programmer) and over both.
- **Dialogs and alerts on the desktop: their own window, centred over the program's window, blocking only that program** (Paul's choice A, 6 Dec 2026). The new-window message says which window a dialog belongs to; the window server centres it over that window and keeps it in front of it. The program's other windows can't be used until it closes (a click brings the dialog forward, with a beep once alert beeps exist); every other program carries on. Fits `tb_run_dialog`, which already waits. Chosen over macOS-style sheets (a Toolbox dialog blocks the whole program anyway; more window server code) and over the whole desktop waiting, as on the IIgs (one program's question would freeze everyone's windows).
- Piece 3's design questions are all answered (6 Dec 2026).
- **Pieces renumbered** (Paul's choice, 6 Dec 2026): piece 3 is the Toolbox in a real window (steps 1 to 4 below); piece 4 is two copies safely, the Scrap and GS/Term in windows (steps 5 to 7); piece 5 is the look (pinstripes, info bar, auto-hide, scroll bars). Paul hand-tests each step.
  1. Drawing calls, text unchanged. **Done** (below).
  2. The launch flag, `open`, and the graphics back end: `open tbdemo` in a real window; dialogs centred over their window. **Done** (below).
  3. Menus in the desktop's bar: the menu format in libgs, drawn by the window server; Ctrl-Space, system-key-Space (Ctrl-Alt fallback), Left to the badge menu. **Done** (below).
  4. Resizing (live, whole cells, smallest sizes) and the IIgs zoom; measure making a 15 MB share while dragging.
  5. One GUI copy per person (`TB_EVENT_OPEN`); document windows that claim their files; binding claims in the kernel (U and D); settings write only what changed. (GS Edit's one new call written into `editor-spec.md` for the GS/Edit session.)
  6. The Scrap program.
  7. GS/Term in windows: a copy of each shell's output, one window per shell, Shell and Edit menus, Paste; Desktop mode opens one at login.
  8. Tidy up: the "This needs the desktop" note, docs, Project copies, the live design doc.
- To ask in piece 4: the scroll bars count as part of the frame (question 8), so the window server would draw them; how they look and how the program tells the server what's scrolled. *Changed 7 Dec 2026: the Toolbox draws them, on every list and text area (see "Scroll bars").*

### Piece 1 done (6 Dec 2026): shares

**New idea: shared memory.** Each program has its own map of memory, so normally no program can see another's. A share is a block of memory put into two programs' maps at once: the same pages, seen by both. Nothing is copied.

What's built:

- **The call:** `GS_CALL_SHARE` (45), in `kernel/core/share.c`. libgs: `gs_share_make(bytes, &info)`, `gs_share_give(number, task, flags)`, `gs_share_open(number, &info)`, `gs_share_drop(number)`. `struct gs_share_info`: number, writable, address, bytes.
- **Make:** fresh zeroed pages, mapped into the maker, counted in its memory. Up to `GS_SHARE_MAX` (64 MB, enough for a 4K window's picture).
- **Give:** maker only, to a running task, with `GS_SHARE_READ_ONLY` if wanted. Giving again before it's opened changes the flag; once it's open there, `GS_ERR_EXISTS`.
- **Open:** only a program it was given to. Read-only shares are mapped read-only, so writing to one stops the program. Opening twice gives the same address.
- **Drop:** unmaps it. The pages go back to the system when nobody holds it and nobody has an unopened gift. A program ending drops everything it holds or was given (`share_release_for`, before its map is freed).
- **Limits:** each program may hold 64 shares (`GS_SHARE_HOLDS`), and the table has room for every program's 64, so it can't fill. A share has 4 places: the maker and 3 others. Numbers count up and aren't reused soon.
- **Memory blocks** (`memory.c`): a share sits in the program's block list, marked as a share. `gs_free_memory` refuses its address (drop it instead). `memory_map_share` maps a list of pages that needn't be side by side, so a big share never needs one long run of free memory.

Tested in QEMU (test disk, a test program kept out of the repo), 25 checks: nothing and over 64 MB refused; 10,000 bytes gives 3 zeroed writable pages; `gs_free_memory` refused; giving to yourself, to no such task, an unknown share and unknown flags all refused; a child given it read-only reads every byte, opens twice at the same place, can't give or free it, and drops it; a child not given it is refused; a child writing to a read-only share is stopped and the share is unchanged; a child given it writable changes a byte the maker then sees; a child given it just before the maker drops it still opens and reads it, and after that it's gone; 16 MB filled and summed by a child; 64 shares then "too many"; 50 rounds of 1 MB made and dropped with free memory unchanged. Free memory was the same before and after the whole run (520,888 KB). The login screen and a CLI session as before.

Not tested yet: a share between two different people's programs (only one person logs in at a time today); the speed of making a 15 MB share while resizing (piece 3).

### Piece 2 done (6 Dec 2026): the window server stacks windows

What you see: Desktop mode logs in to an empty desktop (the dark background, the slim menu bar with the badge, the person's name and the clock). `windowtest` (`/Apps/Window Test`, temporary like `tbdemo`), started from the serial line, opens three windows; they cascade, can be dragged by the title bar, come forward when clicked, take clicks and keys, and close from the close box. The badge menu has Log Out, Restart and Shut Down.

How it works (`windowserver.h` has the whole conversation):

- **The program's side** (libgs, `userland/lib/windowserver.c`): `gs_window_new` makes the window's two pictures as shares, gives them to the window server read-only and posts `WINDOWSERVER_NEW_WINDOW` (size in points, a suggested place, its letterbox, the title). `gs_window_back` says which picture is free to draw into; `gs_window_show` posts `WINDOWSERVER_SHOW`; `gs_window_title`, `gs_window_close`; `gs_window_events` and `gs_window_note` read the letters that come back. The window appears at its first SHOW.
- **Double buffering:** the window server shows the picture named in SHOW from then on, and gives the one it showed before back with a `WS_FREE` event. A program never draws into a picture on the screen.
- **Events** (`struct ws_window_events`): `WS_KEY`, the buttons and `WS_MOVED` (only while a press inside is held), measured in dots from the inside's top left; `WS_CLOSE` (the close box: the program decides); `WS_FRONT`, `WS_BACK`; `WS_FREE`; `WS_REFUSED` (no desktop session, too big, too many, or its pictures weren't given).
- **The window server** (`userland/system/windowserver.c`): keeps up to 32 windows, back to front. It works out what changed, draws that area again in one go (desktop, frames, each window's inside copied from its picture, the menu bar, the badge menu), then shows it, so nothing is seen half drawn. The frame is plain for now: title bar, name, red close box, green zoom box (zooming comes with resizing). Clicks follow Paul's choices: a window at the back comes forward; a click inside acts only if it was already at the front; the frame acts at once. Keys go to the front window. Esc closes the badge menu.
- **Where windows go:** a suggested place (`WS_PLACE_AT`), centred (`WS_PLACE_CENTRE`), or else where that program's window was last (only for its first window), else cascaded 24 points down and right. Always kept on the screen, below the menu bar. Places are remembered per program in `Home/Settings/Windows.ini` (`Window Test = 420, 300`, in points), the person's own file, written when a drag ends (small call, Paul to change).
- **Who may open windows:** the desktop's person (and the system), only during a desktop session. The window server's letterbox now takes post from anyone; borrowing the screen and the session messages are still for system programs only.
- **Login:** in Desktop mode (with a screen) login posts `WINDOWSERVER_DESKTOP` instead of starting GS/Term, with a note that there's no Finder yet so programs start from the serial line. The badge menu posts `LOGIN_LOG_OUT`, `LOGIN_RESTART` or `LOGIN_SHUT_DOWN` to login, which ends the session (then restarts or shuts down, asking programs to quit as usual). CLI mode is unchanged. With no screen, Desktop mode is the CLI.

New kernel pieces, small:

- **`GS_BOX_OWNER`** (`gs_box_owner`): the task id of the program that opened a letterbox, so a program knows who to give its pictures to.
- **`GS_BELL_ON_END`** (`gs_bell_on_end(task, bell)`): ring my bell once when that task ends. The window server uses it to take away a crashed or stopped program's windows at once, with no checking round. In `sched.c`, one place for each pair of tasks, so it can't fill.
- **`GS_SCREEN_SIZE`** (`gs_display_size`): any program may ask the screen's size and dots per point.

Tested in QEMU at 2K (2560 by 1440, 2 dots a point), clicks through a small VNC client, keys through the monitor:

- Desktop mode: the empty desktop with the menu bar; `windowtest`'s three windows cascaded, the front one with coloured boxes and the others grey; a click inside Window 1 at the back brought it forward and counted no click; a second click left a dot where it landed; "hi!" typed into it; Window 1 dragged across the screen; Window 3's close box closed it; the badge menu, then Log Out back to the login screen.
- Logging in again: Window 1 opened where it had been dragged; the others cascaded.
- A program that opens a centred window and then crashes: its window went away as it was stopped.
- Restart from the badge menu: GS/OS restarted.
- CLI mode: GS/Term as before; `windowtest` there is refused and ends.
- With no screen (`make run-text`): `windowtest` says it can't open a window.
- Shares' 25 checks again, all passing, no memory lost.

Known, and for later:

- The frame is plain (piece 4: pinstripes, info bar, auto-hide, scroll bars, resize grip).
- No resizing or zooming yet (piece 3, with the Toolbox).
- The badge menu works by pointer and Esc only; Ctrl-Space comes with the Toolbox's menus.
- Each drag redraws the area the window left and the area it went to as one rectangle, so a long diagonal drag redraws more than it needs to. Fast enough in QEMU; to measure on the Mac.
- The window server only redraws when something changes, so a program that draws a new picture straight after the last (an animation) gets as many frames as the window server can copy.
- A program's own Ctrl-C isn't a way to stop it (as before): Ctrl-T's Stop is.
- Not tested on your Mac.

### Piece 3, step 1 done (6 Dec 2026): drawing calls, text unchanged

**What changed.** The Toolbox's managers (windows, menus, controls, alerts, TextEdit) used to write characters and colours straight into the text grid. Now they call drawing calls that say what to draw ("a button, the default, with the keys", "a list row, chosen", "a character, selected"), and the text back end turns each into the same cells as before.

- The calls are a table, `struct tbp_drawing` in `userland/toolbox/tb_private.h`, used as `tbp->button(...)`. The text back end's table is in the new `userland/toolbox/text_draw.c`. The graphics back end will be a second table, chosen at `tb_start` (step 2).
- The text look (block colours, ☑ ◉ symbols, the rainbow strip, box lines) now lives only in `text_draw.c`. The managers keep the layout (where things go, in cells).
- The grid calls (`tbx_text`, `tbx_fill`, `tbx_box`, `tbx_clear`) are used only by the text back end now.

**Tested.**

- On Linux, under the address and undefined-behaviour checkers: `tbdemo` and a new test program for tabs, bars, drop-downs and greyed-out controls, driven by 9 key scripts (window 1's controls, every menu, TextEdit with selection, undo and find, Find, Go to Line, Text Settings and its alert, the floating window, Open and Save with folders, Replace?, New Folder and the refusals, "Save changes?", lists) at 100 by 32, 80 by 24 and 60 by 20. Everything sent to the screen was compared byte for byte with the build from before the change: all 27 runs identical.
- In QEMU on a test disk, old and new builds side by side, screens captured with colours: System Settings (panels, Apps, a drop-down's alert), GS Edit (typing, selection, Find, menus, "Save changes?", Open), and Ctrl-T's three tabs: identical (the clock aside).
- Tools kept in the cloud workspace, not the repo: the Linux stand-ins for the gs_ calls and the key scripts.

### Piece 3, step 2 done (6 Dec 2026): Toolbox programs in real windows

What you see: in Desktop mode, `open tbdemo` (or `open gsedit notes.txt`, `open settings`) typed on the serial line opens the program in real windows on the desktop. Buttons, check boxes, radio buttons, drop-downs, lists, tabs and bars are drawn with Ink in the look of the approved designs; text areas and fields are in Ada.64 Mono. Dialogs (Find, Go to Line, Open and Save) and alerts are windows of their own, centred over the window they belong to. Typing `tbdemo` at a prompt still gives text, as before.

**Launching in the GUI (kernel):**

- `GS_CALL_SPAWN` takes a fourth argument, `GS_SPAWN_DESKTOP`; libgs `gs_spawn_on_desktop`. Anyone may ask for it for a program they start; it isn't passed on to programs that one starts.
- Such a program has no console: its console is `GS_CONSOLE_DESKTOP` (8). What it prints goes nowhere, it never gets console keys, and it can't take a console's screen or key bell. `GS_CONSOLE_STATUS` reports 8 as its console, which is how libgs `gs_on_desktop()` (and so `tb_start`) knows. The kernel sets it, so a program can't fake it. `console.c` treats 8 as "none" everywhere.
- **`open`** (`userland/commands/open.c`): finds the program as the shell does (name lists, then the current folder; a name with a / is a path), launches it on the desktop and gives the prompt back at once. It refuses when there's no screen.
- **Polite quit by bell:** `GS_QUIT_BELL` (5): ring this bell when I'm asked to quit. A GUI program sleeps on bells, not keys, so this is how it hears a logout. The Toolbox uses it.

**The Toolbox's graphics back end** (`userland/toolbox/graphics.c`, `graphics_draw.c`):

- Chosen in `tb_start` when `gs_on_desktop()`; pop-ups (`tb_start_popup`, the task menu) stay text.
- Each shown Toolbox window becomes a window on the desktop (`gs_window_new`) the first time it's painted; hiding it closes it there; disposing it forgets it. Titles follow `tb_set_title`. A program bringing a window forward (`tb_show_window`) tells the window server with a new letter, `WINDOWSERVER_FRONT`.
- **Sizes:** a window's inside is its cells (8 by 16 points each) plus a margin: a cell's row top and bottom, two columns each side, any title-bar controls, and the row of buttons. A window made with 0 rows or columns gets 76 by 24.
- **Drawing:** the same drawing calls as text (`struct tbp_drawing`), drawn with Ink: rounded buttons (the default blue with a ring; an alert's default in the alert's colour, as the design notes ask), check boxes with a tick, radio buttons, drop-downs with a chevron and their menu, lists with the blue highlight (grey without the keys) and headings over a rule, tabs underlined in blue, bars, fields as dark wells with a blue edge when they have the keys, and alerts with their strip and sign (circle i, triangle !, octagon x). Mono letters are drawn once each and kept (as GS/Term does). The text cursor is a thin white bar.
- **Only what changed is drawn:** each window's drawing calls are first added up into a number (no dots drawn); a window whose number matches what's on the screen isn't drawn again. Measured in QEMU at 2 dots a point: about 20 ms for a key in `tbdemo`'s window 1 (all three windows each time was about 140 ms).
- **Keys:** the window server's keys become the same `GS_KEY_` values as in text (arrows, Home, End, Page Up and Down, Delete, Return, Esc, Backspace, Tab and Shift-Tab, Shift, Ctrl and Alt bits; letters as UTF-8 bytes). Shortcuts: the system key and a letter, or Ctrl-Alt and a letter, or Ctrl and a letter as in text.
- **Clicks:** a click becomes the cell it landed in, and goes to the topmost control there that takes clicks: a button presses, a check box ticks, a radio button chooses (the one under the pointer), a drop-down opens (and its menu picks the row clicked; anywhere else closes it), a list row is chosen (the chosen row again acts as Return), a tab changes, a field or text area takes the keys.
- **The window server's news:** the close box gives `TB_EVENT_CLOSE` (in a dialog or alert, as Esc); a window brought forward with a click gives `TB_EVENT_FRONT`; a refused window ends the program (it has nothing to show).
- **Dialogs and alerts** (Paul's choice A): their own window (`gs_window_new_dialog`), centred over the window they belong to. The window server keeps them modal for their program only: a click on any of that program's other windows brings the dialog forward. `struct ws_new_window` gained `parent` and `flags` (`WS_WINDOW_MODAL`).
- The event loops (`event.c`, `dialog.c`, `alert.c`) now wait through one call, `tbx_wait`, which gives keys, clicks and window news from either back end.

**Also fixed:** the desktop's badge menu (Log Out, Restart, Shut Down, from piece 2) ended the session without asking programs to quit first, so unsaved work could be lost; only the shell's `logout` asked. Login now asks first (`gs_quit_programs`), as `logout` does, and Cancel keeps the session.

**Tested in QEMU at 2560 by 1440 (2 dots a point), test disk in Desktop mode:**

- `open tbdemo`: three windows, cascaded, window 1 at the front with the keys on Beep (white edge). Clicks on Dog and Loud; a click into the text field, then typing (the field's edge turns blue). Ctrl-F: the Find dialog centred over the window; a click on the window behind left the dialog in front; "zebra" and Return: window 3 came forward and a Note alert over it; Return closed it. A click on Second window's title brought it forward; clicks and arrows on its list. Ctrl-O: Standard File's Open dialog, Esc.
- Typing into notes.txt, then Log Out from the badge menu: tbdemo's "Save changes?" Caution alert (Save in yellow, ringed); Cancel kept the session.
- `open gsedit Documents/hello.txt`: typed a line, Ctrl-Q, "Save the changes?", S saved it; `type` showed the file.
- `open settings`: the panels; a click opened the Picture drop-down's menu, a click on Breadbox computer chose it.
- Text unchanged: the Linux byte-for-byte runs (27, as in step 1) and System Settings, GS Edit and Ctrl-T in QEMU in CLI mode, compared with the build before step 1 (only the task menu's CPU figures differ).

**Known, and for later:**

- (Done in step 3: menus in the desktop's bar, below.) No menus on the desktop yet (step 3): menu shortcuts work, Ctrl-Space does nothing there, and the text-only Window menu isn't added.
- (Fixed the same day: the info bar and key bar now show, in the frame; see "The frame, as in the designs".) Title-bar controls (tbdemo's "edited") sit in a row of their own at the top.
- A click in a text area gives it the keys but doesn't yet move the cursor to where you clicked; selecting by dragging isn't there either.
- (Fixed the same day: alerts have no title bar, as in the designs.)
- Wide characters (Chinese, emoji) aren't in Ada.64 or Ada.64 Mono: they show as boxes or ?.
- `open` in CLI mode (with a screen but no desktop session) starts the program, which is refused and ends without a word. To make it say so, the window server would need to answer "is there a desktop for me?".
- No resizing or zoom yet (step 4). `print("\a")` beeps go nowhere (alert beeps are stage 9).
- Not tested on your Mac.

### The frame, as in the designs (6 Dec 2026, Paul's choice A: brought forward from piece 5)

The window server now draws each window's frame as in `docs/designs.html` (Window, Task Manager), measured from its drawing:

- **The window:** dark (#2c2c38), with 8-point rounded corners. A window's picture is clipped to the rounded corners at the bottom (and at the top for alerts), blended into what's behind.
- **The title bar:** 28 points, #383848, the title in white in Ada.64 at 12 points. Six rainbow pinstripes (1.5 points, 3.5 apart) run either side of the title, from 34 points in, with a gap round the title.
- **The close box:** a 14-point red square with a 1.5-point edge and a pale red inside (the red a quarter strong over the title bar). **The zoom box:** the same in green, with a smaller 8-point box in its top left corner.
- **A window at the back:** no stripes, its title grey, and its boxes grey outlines, as GS/OS did. (The designs only show the front window; this is my reading. Paul to confirm.)
- **The info bar:** a 16-point strip (#32323f) under the title bar, its words in Ada.64 at 11 points (#a8a8b8). A tab in the words puts the rest on the right, as in the design ("6 items … 412 GB free"). **The key bar:** the same strip along the bottom. Each shows only when the program sets words for it, so the frame grows by 16 points. Both drag the window, as the title bar does.
- **Alerts** have no title bar, as in the designs: the rounded box with its coloured strip and a faint edge (`WS_WINDOW_ALERT`, `gs_window_new_alert`).
- New letter: `WINDOWSERVER_SET_TEXT` (`struct ws_window_text`, `gs_window_text`), which the Toolbox sends when `tb_set_info` or `tb_set_key_bar` change. So TextEdit's "Line 3 of 13 · Column 7" and the key bars show on the desktop.
- Still to come with resizing (step 4): the resize grip, scroll bars and auto-hide.

Tested in QEMU at 2 dots a point: `tbdemo`'s three windows (the front with stripes, the others plain), notes.txt's info bar following the cursor and its key bar, the floating window's close box closing it, Find's dialog, a Note alert and the "Save changes?" Caution alert with no title bar, and `windowtest`'s windows in the new frame.

### Speed (6 Dec 2026, being measured; Paul's choice A: measure first, then fix the biggest cause)

Paul found the desktop jerky on his Mac. What's known:

- The GPU (virtio-gpu in 2D) only shows the finished picture and the pointer. All drawing is done by the CPU: Ink in each program, and the window server putting the windows together.
- QEMU was running with no `-accel`, so on the M1 it works through every ARM instruction in software.

Built to measure:

- **`make run ACCEL=hvf`** (Makefile): `-accel hvf -cpu host`, so GS/OS runs on the M1 itself through macOS's Hypervisor.framework. The kernel already uses the virtual timer (the one hvf gives a guest), starts at EL1 or EL2, and powers off through PSCI with `hvc`, so it may run as it is. **Not known:** it can't be tried in the cloud workspace (Linux, no hvf).
- **Frame Times** (System Settings, Graphics, "Show Frame Times"; moved out of the badge menu, Paul, 7 Dec 2026; `frame times = on` in System Settings.ini): on, the menu bar shows how many times a second the window server drew the screen, and on average how long drawing took and how long showing it took (copying it to the display), with the slowest, over the last second.

First numbers (cloud workspace, emulated, 2560 by 1440 at 2 dots a point, dragging `tbdemo`'s window about): **5 a second, draw 118 ms, show 1 ms, slowest 180 ms.** So the time goes on the window server's own drawing, not on the GPU's copying. Likely causes, to check after Paul's numbers: each step of a drag redraws one rectangle covering both where the window was and where it went; every frame fills its whole window shape with Ink before the picture covers it; and the emulated CPU.

To measure on the Mac: Frame Times on, drag a window about for a few seconds, and read the bar; then the same with `make run ACCEL=hvf`.

**Paul's first numbers (his Mac, `make run`, emulated):** draw 320 ms a frame, show 0 ms. And under `ACCEL=hvf` the kernel started and mounted the disk, then the screen stayed black: nothing after it, before init.

**Found and fixed (6 Dec 2026):**

- **Drawing:** a breakdown in the cloud gave about 98 of 111 ms to window frames. Ink drew every shape, plain rectangles too, through its general smooth-shape filler, mixing each dot with decimals even where the shape covers it fully; and the frame filled each window's whole rounded shape before its picture covered it. Now `ink_rect` works out each dot's share from its row and column (edges mixed, the rest set straight), the shape filler sets fully covered dots straight, and the frame draws only its bars (top and bottom corners rounded with small pieces), the picture's corners being rounded as it's copied. Cloud, dragging: **draw 16 ms, 19 a second** (was 118 ms, 5 a second); it looks the same. Every program's Ink drawing gains too.
- **hvf (likely cause):** the kernel never told the CPU when it had written new code. Real ARM chips keep separate data and instruction caches, so a program just loaded can run stale bytes; QEMU's emulation doesn't model the caches, so it never showed. Now `load_segments` pushes each code page out of the data cache (`dc cvau`) and drops old instructions (`ic ialluis`) before the program runs (`arch_push_code`, `arch_code_ready` in `arch.h`). The Pi 400 would have needed this too. **Not known** until Paul tries it: whether that was the only thing stopping hvf.
- Frame Times counted the pause before a drag as part of it ("0 a second"); it now counts from the first frame after a pause.
- Still to do if needed: a drag redraws one rectangle covering both where the window was and where it went.

**Paul's numbers after the drawing fix (his Mac, `make run`): 50 a second, draw 8 ms, show 3 ms, slowest 20 ms: "smooth as butter".** hvf still stopped after the disk.

**hvf, the real cause: the interrupt controller** (Paul's choice A, 6 Dec 2026). Under hvf QEMU uses macOS's own interrupt controller, a GICv3 (`info qtree` showed `hvf-arm-gicv3`); the kernel only knew GICv2, so no heartbeat ever came and the idle task waited for ever. Now the hardware layer (`kernel/hal/qemu-virt/board.c`) supports both: at start-up it asks the distributor its version: first where a GICv2 keeps it (`0xFE8`, safe on both), and only if that isn't 1 or 2, where a GICv3 does (`0xFFE8`, which stops the CPU on a GICv2). The CPU's ID register isn't used to decide (under hvf it said no GICv3, and the Pi's CPU says yes with a GICv2); the start-up list shows both values, e.g. "Interrupt controller (GICv3, CPU 1, version 3)". It then sets up a GICv3 (affinity routing, CPU 0's redistributor at `0x080A0000` woken, its own interrupts such as the timer enabled there, device interrupts routed to CPU 0, the CPU side through its registers) or a GICv2 as before. The start-up list says which ("Interrupt controller (GICv3)"). Tested in the cloud under QEMU's emulated GICv3 (`-M virt,gic-version=3`): the heartbeat, init, the login on serial, and the desktop with keys and the pointer; and GICv2 as before. **Not known:** hvf itself, until Paul tries it. The instruction-cache fix above stays: it's needed on real ARM chips either way.

**Result (Paul's Mac, 6 Dec 2026):** under `make run ACCEL=hvf` GS/OS starts, finds the GICv3, and runs the desktop: draw about 2 ms a frame, dragging smooth at about 60 a second (the display's own rate). Emulated (`make run`): about 50 a second, draw 8 ms. The jerkiness was the window server's own drawing, not the GPU. Frame Times stays in the badge menu for now (temporary). **`make run` uses hvf on a Mac** (Paul's choice A, question 31, 6 Dec 2026); `make run ACCEL=tcg` emulates as before. Linux and the cloud workspace stay emulated. Test both ways now and then: each catches mistakes the other forgives.

### Piece 3, step 3 done (6 Dec 2026): menus in the desktop's bar

What you see: in Desktop mode the bar shows the badge, then the front window's menus (`open tbdemo`: File, Edit, Search, View, Window). A click on a title opens its menu, which stays open; pressing, dragging down and letting go chooses too; with a menu open, the pointer moving along the bar opens the others. Items show ticks on the left and shortcuts on the right as the tiny badge and the letter; greyed items, separators, and the badge itself faded on a greyed item. Ctrl-Space in a Toolbox program, or the system key and Space (Ctrl-Alt-Space too), opens the first menu with its first item lit; Left from it reaches the badge menu. While a dialog or alert is up, the menus stay, all greyed. Clicking another program's window shows its menus; a program with no menus (`windowtest`) or no windows at all leaves only the badge.

**How it works:**

- **The format (libgs, `windowserver.h`, "Menus"):** a program builds a description with `gs_menus_new`, `gs_menus_add_menu`, `gs_menus_add_item` (words, shortcut letter, `WS_ITEM_DISABLED`, `_TICKED`, `_SEPARATOR`) and hands it to `gs_window_menus(window, description)`. libgs keeps what the window server has and sends only what changed: a new description in a share (made, given read-only, posted as `WINDOWSERVER_MENUS`, dropped at once; the window server copies and drops it too), or, when only ticks and greys changed (4 or fewer), one `WINDOWSERVER_MENU_ITEM` letter each. Limits: 16 menus, 128 items a menu, 63 bytes a word (cut at a whole letter), 64 KB. GS/Term can use the same calls in step 7.
- **Choices** come back as a `WS_MENU` window event (the menu, the item, and the description's number, so a choice made from a description since replaced is ignored). The Toolbox turns it into `TB_EVENT_MENU` as before, or brings a window forward for the Window menu.
- **The window server** (`userland/system/windowserver.c`) checks every description before keeping it (every place inside it, every word ending within it; a share already holding a window's picture is refused). It draws the bar and the open menu (`draw_bar`, `draw_open`), takes every key while a menu is open (as in text: Left and Right, the badge's menu included, Up, Down, Home, End, Page Up and Down, Return, Esc or Ctrl-Space to close, a letter jumps to a menu; a shortcut closes it and goes to the window), scrolls a menu taller than the screen (the highlight stays in sight; the wheel scrolls it), and closes a program's menu when another window comes to the front. The badge menu is now drawn by the same code (its Frame Times tick moved to the left, like every tick).
- **`WINDOWSERVER_OPEN_MENUS`**: Ctrl-Space in a Toolbox program asks the window server to open the bar; it does only for the front window.
- **The Toolbox** (`graphics.c`, `menu.c`): each window's menus are sent when it's painted (a floating window sends the bar of the window behind it, as in text; a dialog sends none, so its window's show greyed). On the desktop every shortcut works, reserved letters too (Ctrl-T, Ctrl-N...): the system key (or Ctrl-Alt) and a letter becomes a private key, `TBX_COMMAND`, that matches any item's letter. If no menu uses it, it becomes Ctrl and the letter as in text (dropped for H, I, J and M, which would be Backspace, Tab and Return), so a dialog's ^X ^C ^V work with the system key too. Ctrl alone still works as in text. The Window menu is now on the desktop too (question 33).

**Tested:**

- Text unchanged: the Linux byte-for-byte runs (27 runs: tbdemo and the extra test program, 9 key scripts at three sizes, under the address checker): all identical to the build before this step.
- A host test under the address checker (`build/test-tools/host/menus/`): libgs's "only what changed" against the window server's own checker over 20,000 random changes (ticks, greys, renamed items, words cut at 63 bytes, menus and items added and removed, separators, and a full letterbox now and then, which the next call catches up on): the window server's copy always matched. Then 200,000 damaged descriptions (bytes changed, places pointing anywhere, cut short): 153,731 refused, 46,269 taken, nothing read outside.
- QEMU at 2560 by 1440 (2 dots a point), Desktop mode, `open tbdemo`: the bar; clicking File, moving to Edit (greyed Undo and Redo, Ticket's T shown with the badge though it's reserved in text); View > Read Only by click: "Last menu: View: Read Only (item 2)" and the tick came through; Ctrl-Space (File, Open lit), Left (the badge menu), Left (the Window menu, Toolbox demo ticked), Down twice, Return: notes.txt came forward; system key and Space; Command-O: the Open dialog, the bar greyed, opened from the keyboard with every item grey; Esc and the menus came back; Command-B: the floating window, the bar still tbdemo's; Ctrl-F as in text: Find, greyed; Command-Q: tbdemo quit and the bar emptied to the badge. `windowtest`: the badge only; system key and Space opened the badge menu. `open gsedit Documents/hello.txt` and `open settings`: Settings' File menu, then a click on GS Edit's window gave GS Edit's File, Edit, Search, View; typing then Command-W: "Save the changes?" with the bar greyed, Esc back.

**Known, and for later:**

- Paul's Mac (6 Dec 2026, 15:11): Ctrl-Option (the Ctrl-Alt fallback) works. Still to check there: how many Command-letters reach GS/OS through QEMU (question 35), and Command-Space (Spotlight).
- The bar's menu titles stop before the name and clock (300 points kept for them); a program with more menus than fit loses the rest from the bar. Not a problem for any program today.
- A tall menu scrolls with the keys and the wheel; there's no scrolling by holding the pointer on its "more" arrows yet.
- If the window server's letterbox is full when menus change, the Toolbox tries again at once until it isn't (only while it's full).
- The bar uses Ada.64 at 13 points, as the badge menu did (Kare is on the disk now: one place to change, `FONT_PATH`).

### Piece 3, step 3: decisions (6 Dec 2026)

- **What the bar shows: the badge, then the front window's menus, no program name** (Paul's choice A, question 32). As on the IIgs and in the design notes ("system badge, then File, Edit, View, Special"). The front window's pinstripes show which window is in charge; the badge menu's Running list will tick the front program once it's built. Chosen over the program's name as a menu of its own (macOS; a menu every program gets) and over the name as a grey label on the right (close to the dropped app list). The label can be added later if A proves confusing.
- **The Window menu stays on the desktop, with the same rules as text** (Paul's choice B, question 33). The Toolbox adds it when a program has more than one window, ticks the front one, and choosing one brings it forward (`TB_EVENT_FRONT`). A keyboard way to reach a buried window; programs don't change. Chosen over leaving it out (no keyboard way to a buried window) and over a key cycling the program's windows (a macOS habit, no list).
- **While a dialog or alert is up, the program's menus stay in the bar, all greyed out** (Paul's choice A, question 34). You can still see whose dialog it is; nothing can be chosen until it closes; the badge menu still works. Matches dialogs taking every key and handling their own edit keys. Chosen over showing only the badge (the bar jumps about) and over leaving safe items usable (new rules about which items are safe).
- **Shortcuts in menus: always the tiny badge, then the letter** (Paul's choice A, question 35). As in the design notes. Ctrl-Alt and the letter quietly works too. Not known: how many Command-letters reach GS/OS through QEMU on the Mac (Spotlight keeps Command-Space; QEMU's own menus may take some, such as Command-Q). To try once step 3 is built; if many are eaten, revisit with B (show Ctrl-Alt where the system key doesn't work). Chosen over B now (menus differing by machine) and over showing both (cluttered, wider menus).
- **Command on the Mac: left as it is** (Paul's decision, question 36, 6 Dec 2026). On Paul's Mac, macOS catches Command before QEMU sees it; Ctrl-Option works. The menus keep the badge, and GS/OS goes on taking both the system key and Ctrl-Alt. QEMU's `full-grab=on` (asking macOS for every key) was tried in the Makefile and taken out again: Paul thought it could cause problems later. On the Mac, use Ctrl-Option; on the Pi 400 and PCs the system key will work.
- Small calls (Paul to change any): with no windows open, the bar shows only the badge; a click on the empty desktop leaves the front program's menus in the bar. Every menu opens either way, as the badge menu does: click and it stays open, or press, drag and let go. Keys in an open menu are the same as in text.

### Piece 3, step 4: decisions (6 Dec 2026)

- **What step 4 covers: resizing, the zoom box and the resize grip only** (Paul's choice A, question 37). Live resizing in whole cells, smallest and largest sizes, the IIgs zoom, the grip, and measuring how quick a 15 MB share is to make while dragging. Scroll bars and auto-hide stay in piece 5 (the look), as the build plan says: scroll bars need their own design first (how a program tells the window server what's scrolled), and auto-hide is only the look. Chosen over adding scroll bars now (step 4 roughly doubled) and over everything the handover listed.
- **Snapping to whole cells: the program states its rules, the window server snaps** (Paul's choice A, question 38). When it opens a window (and whenever it likes later) the program tells the window server its cell size, the fixed margin round the cells, and its smallest and largest size. While the grip is dragged, the window server rounds to whole cells and keeps to the limits, so the frame follows the pointer at once; it tells the program only when a cell is gained or lost, and the program draws again at the new size. One small letter per cell, and GS/Term can give its own cell size the same way. Chosen over the program snapping (the frame waits on the program at every pointer move; a busy program makes the grip feel stuck) and over every window snapping to 8 by 16 (forces cells on windows not built from them, such as `windowtest` or a picture viewer).
- **While the program catches up: the old picture stays put, gaps filled plain** (Paul's choice A, question 39). Until a picture at the new size arrives, the window server shows the old one pinned to the inside's top left at its real size; new space to the right or below is filled with the window's own colour (#2c2c38), and shrinking simply crops it. The new picture replaces it in one go. Nothing is ever stretched, the code is small, and Toolbox windows (dark, placed from the top left) barely show the gap. As macOS does with a slow app. Chosen over stretching the old picture (blurry, turned down in question 12) and over the frame waiting for the program (undoes question 38: a slow program makes the grip lag).
- **The resize grip: over the corner, or at the end of the key bar** (Paul's choice A, question 40). With no key bar, the window server draws the grip (about 12 points square, the design's diagonal lines) over the inside's bottom-right corner, as in the designs; with a key bar showing, it sits at the key bar's right-hand end and the words stop short of it. The window server draws it and takes clicks on it; programs do nothing. Costs no space, and the Toolbox's margin round the cells keeps that corner blank. To check before building: that no button row reaches the corner in a resizable window (dialogs don't resize). Chosen over a strip of its own (16 points taller, unlike the design) and over no grip with any edge dragging (against the design, hard to find and to hit).
- **The smallest size, by default: the Toolbox works it out from the window's controls** (Paul's choice A, question 41). The smallest size is where every control still fits in full; stretching controls (made with 0 rows or columns, such as a text area or a list) count as a few cells (about 4 rows by 10 columns). A program can still set its own smallest and largest size with one call (a name like `tb_set_size_limits`, to agree). Programs do nothing, yet a window can't be squashed until its controls overlap; one rule, in one place. (Layout already stretches 0-sized controls to fill the window, as text does for the terminal, so no new layout rules are needed.) Chosen over the opening size being the smallest (a big window could never shrink) and over one fixed default for all (a window with many controls could be squashed).
- **Which windows resize and zoom: every ordinary window, by default** (Paul's choice A, question 42). Every normal window gets the grip and a working zoom box; floating windows, dialogs and alerts don't. A program that wants a fixed size says so with one flag (a name like `TB_WINDOW_FIXED_SIZE`, to agree); `TB_WINDOW_RESIZE` and `TB_WINDOW_ZOOM` go, as they'd mean nothing (toolbox-spec to be updated when built). Found: no program asked for those flags (GS Edit, System Settings, `tbdemo`, Scout pass only `TB_WINDOW_CLOSE`), though every window already shows a zoom box. Programs don't change, so "write once" holds. Chosen over only windows that ask (every program edited, GS Edit included; zoom boxes vanish meanwhile) and over floating windows too (small fixed panels; a grip would get in the way).
- **A window's size is remembered with its place** (Paul's choice A, question 43). The program's line in `Home/Settings/Windows.ini` gains the size: `GS Edit = 420, 300, 100, 40` (the place in points, then the size in the window's own steps: cells for a Toolbox window, points for a window with no cells). Its first window reopens where and how big it was left, kept within its smallest and largest size and on the screen. The zoom box's "your size" lives only in memory while the window is open. Chosen over the place only (a resize redone every time) and over remembering the zoomed state too (one more thing to save; the zoomed size can change between runs).
- **A keyboard way to zoom: a Zoom item in the Window menu; resizing by pointer only** (Paul's choice A, question 44). Zoom switches sizes exactly as the zoom box does, with a shortcut (letter to agree); fine resizing stays with the grip. Desktop only (zooming means nothing in text). Programs don't change. Chosen over a resize-with-arrows mode as well (more window server code, a mode to explain) and over no keys for now.
- **When the Window menu shows: on the desktop, whenever the front window can zoom** (Paul's choice A, question 45). On the desktop the Window menu is there even with one window: Zoom first, then a separator and the list of windows (only if there's more than one). In text nothing changes: the menu shows only with more than one window, and has no Zoom, so text stays byte for byte the same. Updates question 33 for the desktop. Chosen over keeping the more-than-one-window rule (one-window programs such as Settings and Scout would have no Zoom key) and over Zoom in the badge menu (a window action among system ones).
- **Zoom's shortcut: the system key and M** (Paul's choice A, question 46). M is reserved in text, so no program uses it and it can never clash; Zoom is desktop-only, where the system key works with any letter. On a Mac: Ctrl-Option-M. Chosen over L (reserved too, but means redraw in text) and over no shortcut (three or four keys through the menu).
- **A program's own zoomed size: a call of its own, `tb_set_zoom_size(w, rows, columns)`** (Paul's choice A, question 47, asked while building bit 3; he first chose C, then changed to A). In content cells, like `tb_set_size_limits`; 0 fills the screen that way, so GS Edit could call `tb_set_zoom_size(w, 0, 100)` for 100 columns at full height. The window server's rules gain the zoomed width and height in points (0: the screen), so libgs windows such as `windowtest` and GS/Term can use it too. The zoomed size is kept within the smallest and largest size and the screen. Ignored in text. The zoom size stays separate from the largest size, as on the IIgs. Chosen over two more numbers in `tb_set_size_limits` (six numbers in one call, easy to mix up; limits and zoom are different ideas) and over the zoomed size simply being the largest (a program couldn't allow windows wider than its zoom).
- **Where a zoomed window sits: it grows from where it is** (Paul's choice A, question 48). The top-left corner stays put and the window grows right and down; if that would take it off the screen, it slides up or left just enough to fit (the window server's existing keep-on-screen code). The default zoom (the screen below the menu bar) fills the screen, so it ends up there anyway. Zooming back returns the window to your size and your place, as on the IIgs. Chosen over always moving to the top left below the menu bar (a 100-column GS Edit would jump to the far left) and over centring (it always moves, even when it would fit).
- **Moving or resizing a zoomed window: resizing ends the zoom, moving doesn't** (Paul's choice A, question 49). Dragging the grip makes the new size your size and clears the window's zoomed flag; the next zoom zooms again. Moving it keeps it zoomed, and the zoom box still takes it back to your old size and place. As on the IIgs and classic Mac: the zoom box always does something you can see. Chosen over both ending the zoom (nudging a zoomed window aside loses your size) and over neither (after shrinking a zoomed window, the zoom box could go back to the size it already is, and seem to do nothing).
- **Closing a zoomed window saves your size, not the zoomed one** (Paul's choice A, question 50). If a window is closed or its program quits while zoomed, `Windows.ini` gets your size and place from before the zoom (`remember` uses the kept size when the zoomed flag is set). It reopens as you last set it up yourself; one click zooms it again. Fits question 43: the zoomed size can change between runs. Chosen over saving what's on the screen (it would reopen big but not zoomed, with your own size lost).
- **Zooming a window already at its zoomed size: it fills the screen instead** (Paul's choice A, question 51). If a window not marked zoomed already matches its zoomed size (dragged there, or opened at it), the zoom box zooms it to the screen below the menu bar (within its largest size); zooming back returns it to the size it was. The zoom box always does something. Chosen over doing nothing (seems broken in that case) and over shrinking to the smallest size (not what a zoom box suggests).
- Bit 3's design questions (47 to 51) are all answered (6 Dec 2026).
- Step 4's design questions are all answered (6 Dec 2026). Built in three bits, each hand-tested (Paul's choice): 1, the window server's side, with `windowtest`; 2, Toolbox windows; 3, zoom. Left to measure while building: how quick a 15 MB share is to make while dragging (question 11), and whether live resizing needs the outline fallback (question 12). Left to check: that no button row reaches the grip's corner in a resizable window (question 40).

### Piece 3, step 4, bit 1 done (6 Dec 2026): the window server resizes windows

What you see: in Desktop mode, `open windowtest`. Window 3 has the resize grip (two short diagonal lines) in its bottom-right corner; dragging it resizes the window live, a whole cell (8 by 16 points) at a time, between its smallest and largest size. Window 1 resizes by the point; Window 2 has no grip and keeps its size. Each shows its size and how long the last resize took. Tab in a window makes `windowtest` pretend to be slow (a second's wait before each resize), to see the old picture kept in place while it catches up.

How it works (`windowserver.h`, "Resizing"):

- **`WINDOWSERVER_SIZE_RULES`** (`struct ws_size_rules`, libgs `gs_window_size_rules`): step, base, smallest and largest, in points, sent at any time. No rules, or a step of 0: a fixed size, no grip. Refused (made fixed) for alerts and for steps or bases bigger than the screen.
- **Snapping** (`snap`, `snap_side`): the inside is base plus whole steps, at least the smallest (or one step) and 120 points wide (so the boxes and some title fit), at most the largest and the room to the screen's right and bottom edges. The frame follows the pointer at once; the program is told only when the size changes (**`WS_RESIZED`**, x and y the new size in dots).
- **New pictures** (**`WINDOWSERVER_PICTURES`**, `struct ws_pictures`, libgs `gs_window_resize`): libgs makes the new pair (shared code with opening a window, `make_pair`), gives them, posts the letter and lets go of the old pair. The window server keeps the new pair aside until its first SHOW, showing the old picture until then pinned to the inside's top left, with new space in the window's colour (#2c2c38) and anything extra cropped (`draw_inside`, `inside_dot`); then it lets go of the old pair, which the kernel frees. A newer pair that comes before the last was shown replaces it.
- **Stale notes:** each pair is numbered (`pair` in `struct gs_window` and the window server's window), and `WS_FREE` carries it in x, so a "picture free" note about the old pair, arriving after a resize, is ignored (`gs_window_note`).
- **The grip** (`draw_grip`): drawn by the window server over the inside's bottom-right corner, or at the key bar's right-hand end (the key bar's right-hand words stop short of it). Its corner, 16 points square, takes the press (`PART_GRIP`) and acts at once, bringing the window forward.
- **Fixed on the way:** a window closing while its title bar, close box or inside was held (or now its grip) left the window server pointing at the empty slot. `remove_window` now lets go of all four.

Tested in QEMU at 2560 by 1440 (2 dots a point, emulated), Desktop mode, `open windowtest`:

- Window 3 dragged out: 70 by 22 cells (exactly 20 across and 6 down more), the frame following; shrunk past its smallest: 260 by 132 points (30 by 8 cells); grown past its largest: 636 by 484 (77 by 30, the most whole cells within 640).
- Slow (Tab) and grown: the old 476 by 340 picture pinned at the top left with the new space plain, then the new picture a second later.
- Window 1 by the point: 397 by 243. Window 2: no grip.
- **Making the two new pictures (question 11), emulated:** 5 ms for two 1.5 MB pictures, 8 to 22 ms for 2.5 to 3.2 MB, 21 to 53 ms for two 4.8 MB. A full-screen window's 15 MB pair is still to measure (bit 2), and on the Mac under hvf.
- `tbdemo` on the desktop as before (no grips: Toolbox windows send no rules until bit 2). The menus host test (20,000 rounds, 200,000 damaged descriptions) passes with the same counts as before.
- Not changed in bit 1: the Toolbox and anything in text.

Paul hand-tested bit 1 on his Mac (6 Dec 2026, 16:35): Windows 1 and 3 resize. (Toolbox windows such as `tbdemo`'s don't yet: bit 2.)

Known, and for bit 2 or 3: windows still don't remember their size; the zoom box does nothing yet, and dialogs show one though they won't zoom (question 42); `windowtest`'s own words overlap when it's made very small (its layout, not the window server's).

### Piece 3, step 4, bit 2 done (6 Dec 2026): Toolbox windows resize

What you see: in Desktop mode, every ordinary Toolbox window (`open tbdemo`, `open gsedit`, `open settings`) has the grip, and resizes live a cell at a time; text areas re-wrap and stretching controls fill the window as it changes. Floating windows and dialogs keep their size. The info bar's and key bar's words are cut short with "…" when the window gets too narrow.

How it works:

- **The rules** (`graphics.c`, `send_rules`): each ordinary window tells the window server: steps of 8 by 16 points, the base (the room round its content: margins, title-bar controls, the button row), and its smallest (and any largest) content, sent again whenever they change.
- **The smallest size** (`tbw_limits`, `window.c`; question 41): where every control fits in full. Stretching controls (0 rows or columns) count as 4 rows by 10 columns; title-bar controls and the button row count across. **Hidden controls count too** (my call, on top of question 41: System Settings shows one panel at a time by hiding the others, so each panel must fit when shown without the window changing size by itself; Paul agreed, 6 Dec 2026). The window server's own floor (120 points across) still applies. `tb_set_size_limits` replaces it.
- **Which windows** (`tbw_resizable`; question 42): not floating windows, dialogs or `TB_WINDOW_FIXED_SIZE` (new, in `toolbox.h`; `TB_WINDOW_ZOOM` and `TB_WINDOW_RESIZE` taken out, as no program used them).
- **A resize** (`WS_RESIZED`): the content takes the new size (`desk_rows`, `desk_columns` in `tb_window`; the size the program made it with is kept as it was), and the program gets **`TB_EVENT_RESIZE`** with `window` and the content's new size. At the next paint the pictures are made again to fit the surface (`gs_window_resize`), so several resizes waiting are handled in one.
- **The bars' words** (`bar_words`, `fit_words` in the window server): the right-hand part goes first, then the words are cut a letter at a time and end in "…". Before, words longer than the window spilled past its edge (found when narrowing notes.txt).

Tested in QEMU (2560 by 1440, 2 dots a point, emulated), Desktop mode:

- `tbdemo`'s window 1 grown to 29 by 101 cells (its "Content" line followed), and shrunk to its smallest, 16 by 86: its labels are made 70 columns wide from column 16, so nothing narrower fits them in full (the rule working as chosen).
- notes.txt (a stretching text area with line numbers): re-wrapped narrower and wider; smallest about 4 rows by 11 columns (the title gives way to stripes); grown to the screen's edges; its key bar cut to "^Q Q…" before the grip.
- System Settings shrunk to its smallest, then Apps and File Colours shown: every panel fits.
- GS Edit: the text re-wraps as the window narrows.
- **15 MB (question 11), emulated:** two 12.5 MB pictures (`windowtest`'s Window 1 dragged to nearly the whole screen) took 90 ms to make, so a full-screen 15 MB pair is about 110 ms emulated: about 9 new sizes a second at most while dragging a whole-screen window. Paul to measure under hvf (Window 1's "last resize" line). If it's too slow there, rounding sizes up inside the Toolbox (question 11) or the outline (question 12) can come later.
- Text unchanged: the Linux byte-for-byte runs (27: tbdemo and tbextra, 9 key scripts at three sizes, under the address checker), merged tree against Paul's tree just before: all identical, no errors. The menus host test passes, same counts.
- Merged with the Scout session's changes to `toolbox.h` and `tb_private.h` (row icons), which arrived meanwhile.

Paul accepted bit 2 (6 Dec 2026, 16:58).

Known: a window's size isn't remembered yet and zoom does nothing (bit 3); spotted in GS Edit, not looked into: at the end of a wrapped row that's exactly full, the text cursor shows just before the last letter (TextEdit's drawing, not resizing).

### Piece 3, step 4, bit 3 done (6 Dec 2026): zoom

What you see: in Desktop mode, every window that resizes has the green zoom box; dialogs, alerts, floating windows and fixed-size windows have none (`windowtest`'s Window 2 lost its box). A click zooms the window, growing from where it is; another click puts it back where and how big it was. On the desktop a Toolbox program's Window menu has Zoom first, with the system key and M (Ctrl-Option-M on the Mac). Each program's first window reopens at the place and size it was left.

How it works:

- **The rules** (`struct ws_size_rules`): two new numbers, `zoom_w` and `zoom_h`, the zoomed inside in points (0: the screen below the menu bar). The Toolbox fills them from `tb_set_zoom_size` (question 47; `graphics.c`, `send_rules`; `window.c`).
- **The window server** (`zoom`): a window keeps a zoomed flag and your size and place. Zooming snaps the zoomed size to the window's steps and limits within the whole screen below the menu bar (`snap`'s new `anywhere`), keeps the top left and slides the window back on screen if it must (`move_and_size`, `keep_on_screen`; question 48). A window already at its zoomed size zooms to the screen instead (question 51). Dragging the grip clears the flag; moving doesn't (question 49). The program is told with `WS_RESIZED`, as for the grip. Only resizable windows have the box (`draw_frame`, `window_at`).
- **`WINDOWSERVER_ZOOM`** (libgs `gs_window_zoom`): does what the zoom box does. The Toolbox sends it for the Window menu's Zoom (`tbg_zoom`).
- **The Window menu** (`menu.c`, `bar_menus`): on the desktop, Zoom (shortcut M) when the window can zoom, a line, then the windows if more than one; `listed_from` says where the list starts. The system key and M is found by `shortcut`. In text: no Zoom, and the menu only with more than one window, as before.
- **`Windows.ini`** (`remember`, `remembered`): `Window Test = 64, 68, 500, 300`: the place in points, then the size in the window's steps (cells for the Toolbox, points for `windowtest`'s Window 1); your size if the window is zoomed (question 50). Written after a move, a resize and a zoom. A program's first window takes the size when its first rules come (`set_rules`, `restore_w`).
- **`windowtest`:** Window 1 gives its own zoomed size, 500 by 300 points; Window 3 zooms to its largest.

Tested in QEMU (2560 by 1440, 2 dots a point, emulated), Desktop mode, on the tree merged with the Scout session's desktop layer (e00611e and the changes after it):

- `windowtest`: Window 3 zoomed to 636 by 484 (its largest, 77 by 30 cells) from where it was, and back to 420 by 260 in place. Window 1 to its own 500 by 300 and back. Window 1 dragged by hand to exactly 500 by 300, then zoomed: it filled the screen below the bar, 1280 by 668 (question 51), and came back. Window 2: no zoom box.
- `Windows.ini` after zooming back: `Window Test = 64, 68, 500, 300`.
- Scout: the Window menu shows Zoom with the badge and M; choosing it fills the screen; the system key and M (`sendkey meta_l-m`) zooms it back. Shrunk, quit and opened again: it came back at 109 by 13 cells, where it was left.
- `tbdemo` with a temporary `tb_set_zoom_size(one, 0, 60)` (not kept): zoomed to full height and 86 columns (its smallest, since 60 is too narrow for its controls); its Window menu showed Zoom, a line and its three windows; the Open dialog has no zoom box.
- Text unchanged: the 27 Linux byte-for-byte runs (under the address checker) identical to the tree before, both before and after merging; no errors. The menus host test passes with the same counts.

Paul accepted bit 3 (6 Dec 2026, 18:25).

**Scroll bars stay in piece 5** (Paul's choice A, question 52, 6 Dec 2026). Step 5 comes next, as planned. Chosen over bringing scroll bars forward now (clashes with the Scout session's list work in `controls.c`) and over designing them now and building later.

Known: when a program's first window reopens at a remembered size, its first picture is the size it was made, shown for a moment with the new space plain, until the program draws at the new size (the usual catching up). `tb_set_zoom_size` isn't called by any program yet; GS Edit's 100 columns is for the GS/Edit session.

### Piece 4, step 5: decisions (6 Dec 2026)

Step 5 is built in five bits, each tested before the next (Paul's plan, 6 Dec 2026): 1, binding claims in the kernel; 2, every program that writes files checked; 3, settings write only what changed; 4, document windows claim their files (`tb_window_file`); 5, one GUI copy per person (`TB_EVENT_OPEN`).

- **Question 53: a claim is on the file itself, by a UUID in its entry** (Paul's choice B). Every file and folder gets a 16-byte UUID. Chosen over where the entry sits on the disk (changes when the file moves) and over tidying the path into one spelling (a spelling we forget slips past).
- **Question 54: 64 claims a program, in a fixed table** (Paul's choice A). About 40 KB in all, less than the old table of paths. Chosen over 256 each (192 KB, mostly empty) and a table that grows (more kernel code; one program could use up memory).
- **Question 55: UUID version 7, the time first, then random** (Paul's choice B, because the Scout session is building the Bin). UUIDs sort by age, which suits an index later. Chosen over version 4 (all random) and a counter kept by the disk (repeats across disks).
- **Given (not asked):** a new file or folder gets a new UUID; a copy gets a new one; renaming, moving, saving, the Bin and back keep it.
- **Question 56 and 57: no upgrade code, in the kernel or anywhere** (Paul's rule and choice B). Upgrading is kernel bloat. While the format is still settling, an older disk is refused and rebuilt with `make new-disk`; the old version 1 to 2 upgrade went too. Chosen over the kernel upgrading at mount, files getting ids when next touched, and `mkvol` upgrading on the Mac.
- **A Btrieve-style database now?** Paul asked (6 Dec 2026). Not for step 5: a claim check needs no lookup on disk (the kernel already has the entry, so its id). A UUID index (finding a file by id, for aliases and the Bin) and turning libgs's `db.c` into a B-tree are later jobs, once something needs them and they're measured.

### Piece 4, step 5, bit 1 done (6 Dec 2026): file ids and binding claims

What you see: in a shell, `rename`, `move`, `delete`, `filetype` and saving over a file another program has claimed say "In use by another program", however the path is typed; `copy` from it still works. Older disks are refused.

How it works:

- **Format version 3** (`gsfs_format.h`): `struct gsfs_entry` gains `id[16]`, taken from its spare bytes, so entries stay 512 bytes. `gsfs_make_id` (`gsfs.c`) lays out a version 7 UUID from milliseconds and 10 random bytes; whoever mounts a disk for writing gives `gsfs.new_id`. The kernel's (`files.c`) uses the clock at start-up plus `timer_ms`, and `random_fill` (`syscall.c`, now also behind `GS_CALL_RANDOM`); `mkvol`'s uses the Mac's clock and `arc4random_buf`. The boot loader mounts read only, with none. The root folder gets one at format, every new item in `gsfs_create`.
- **No upgrading:** `gsfs_mount` gives `GSFS_ERR_OLD_VOLUME` for an older disk ("Made by an older GS/OS 64: make a new disk (make new-disk)"); `gsfs_needs_upgrade`, `gsfs_upgrade` and the kernel's and `mkvol`'s calls to them are gone.
- **Claims by id** (`claim.c`): the table holds the program and the file's id, 64 a program (2,048 places). `claim_busy(entry)` says `GS_ERR_BUSY` if another program holds it. It's called wherever U or D is checked: in `checked_lookup` (`access.c`, for admins too), and in `sys_delete` and `sys_rename`, which check D and U themselves. So it covers saving over, set type, hidden, defrag of one file and compacting a folder, as well as delete, rename and move. A save that began before the claim fails at its end (`close_file`), keeping the old file. The holder itself is never refused, so `nameupdate` and the name lists still write what they claim.
- **`struct gs_file_info.id`:** every program can see a file's id (for the Bin).

Tested in QEMU (text, a fresh test disk, 6 Dec 2026):

- With `notes.txt` claimed in shell 2 by a test program (`claimtest`, not kept): from shell 3, saving over it by `notes.txt`, `Documents/../notes.txt` and `/Main Drive/Users/paul/notes.txt` all said "In use by another program"; so did `rename`, `move`, `delete` (full path) and `filetype ... BAS`. `copy notes.txt copy.txt` worked, and the copy had a new id. Shell 1's save, begun before the claim, failed at its end with the same message and the file was untouched.
- 64 claims held, the 65th "Too many". After letting go: saved over and renamed fine; the id was the same after the save and the rename (`01a24ced-49c9-7878-adb2-b670cd6bbd0b`, made 19:55:49 that day).
- Login, `nameupdate` and the shell's name lists work (they claim and write their own files).
- `make` on the old disk stops with "Made by an older GS/OS 64: make a new disk (make new-disk)".
- Text unchanged: the 27 Linux byte-for-byte Toolbox runs (under the address checker) identical to the tree before; no errors. (`build/test-tools/host/gstub.c` gained a `tbg_zoom` stand-in, missing since bit 3.)

Found for bit 2: the shell has no `>` (nothing to check there); `copy` never writes over an existing file; `filetype` asks "Change it?" before finding the file is claimed.

Paul accepted bit 1 (6 Dec 2026, 20:22), tested on his Mac with `claimtest`. (Bit 3, settings, accepted 7 Dec 2026 after his hand test.)

Known: a claim on a file its holder deletes stays until the program ends or releases it by the old path (which no longer finds it); harmless, since ids are never reused. Defrag can't rewrite a claimed file (it needs U).

### Piece 4, step 5, bit 2 done (6 Dec 2026): refusals name the program, and each program knows its app

- **Question 58: who holds a claim** (Paul's choice A). `GS_CLAIM_HOLDER` (path) gives the holder's task id, or 0; it needs only to find the file. libgs: `gs_claim_holder(path)`, and `gs_error_about(path, err)`, which is `gs_error_text` except that a busy file names its program, "In use by GS Edit", or "In use by another program" if it isn't one of yours (the task list shows only your own). Chosen over keeping the general message and over the holder giving a description with each claim.
- **Question 59: name and UUID from the package** (Paul's choice A). A program's task name was already its package's (the shell and `open` run the APP folder, so GS Edit runs as "GS Edit"; plain commands as their own name). New: the kernel keeps which app it is, `struct process.app_id`: the APP folder's UUID, or a plain program's own (`find_program`), shown as `gs_task_info.app`. It stays the same if the app is renamed or moved, or its program replaced. For bit 5: "is this app already running for this person?" by UUID, and its letterbox can be named after the UUID within today's letterbox rules. Chosen over the name alone and over a display name in `package.info`.
- **The programs that write files, checked:**
  - `delete`, `rename`, `move`: "In use by GS Edit" (`gs_error_about`).
  - `filetype`: says the file is in use before asking "Change it?", not after.
  - `copy`: nothing to do. It only reads the file it copies, and never writes over an existing file.
  - The shell has no `>`.
  - `System/nameupdate` and the name lists: nothing to do. They claim the lists they write, and a holder is never refused.
  - Tidy and Defrag (`housekeep.c`): a claimed file is left as it is, saying who has it.
  - **For other sessions** (their files, not changed here): GS Edit (`gsedit.c`, `why`), GS BASIC (`gsbasic.c`, `say`) and Scout (`scout.c`, `show_error`) already show "In use by another program" when refused. To name the program, each can use `gs_error_about(path, err)` in place of `gs_error_text(err)`. GS Edit's claiming its own files comes with bit 4.
- `claimtest` (in the tree since f8cac1c, test only) gained `-tasks`: each of your programs with its app UUID.

Tested in QEMU (text, a fresh test disk): with `notes.txt` claimed by `claimtest` in shell 2, from shell 3 `delete`, `rename`, `move` and `filetype ... BAS` all said "In use by claimtest" (`filetype` without asking first). `claimtest -tasks` showed GS Edit (running in shell 1) as "GS Edit" with app `01a24d1b-6f8d-7b9d-8aad-f4e9504980cb`, the same UUID as its folder `/Main Drive/Apps/GS Edit`; the three shells shared one app UUID; the system's own tasks show none. Text unchanged: the 27 Linux byte-for-byte runs identical, no errors. The merged tree (with the other sessions' work in progress) builds cleanly. Not tested: a busy file held by another person's program (it should say "another program").

Paul accepted bit 2 (6 Dec 2026, 20:51).

### Piece 4, step 5, bit 3 built (6 Dec 2026): settings write only what changed

Not yet hand-tested by Paul or committed. Changed: libgs `settings.c` and `settings.h`, and `claimtest.c` (test only). No kernel change. Bundle `build/step5-bit3.tgz`, md5s `build/step5-bit3.md5`, patch `build/step5-bit3.patch`; before, `build/md5-step5-bit3-start.txt`.

What you see: two copies of an app with the same settings file open (two System Settings, two GS Edits, an app and the window server) no longer undo each other's changes. Each change is kept; for the same setting, the later save wins (question 60).

How it works (all in libgs, so every program that uses settings gets it):

- **Each copy remembers what it changed** since opening or its last save: the setting's name and new value, or that it was taken out. A second change to the same setting replaces the first.
- **Saving:** makes the file if it's missing (`gs_create`, which refuses if another copy got there first, so it's safe), claims it, reads it again, puts this copy's changes in, writes it if that changed anything, and lets go. Afterwards the copy's settings read as the file does, the other copy's changes included.
- **The claim is brief:** a save waits up to a second for one held by someone else (the file open in GS Edit after bit 4, say), then gives "In use by ..." (`GS_ERR_BUSY`). A second, so the window server can't hang on it.
- **A file that can't be read properly** is still never saved over, but it's judged when saving, not when opening: one that was fixed in between now saves. A damaged file with nothing changed still gives `GS_ERR_BAD_FILE`, as before.
- **`claimtest -set FILE NAME VALUE`** sets one line, waits for Return, then saves, so two copies can overlap on purpose.

Tested in QEMU:

- Text, a fresh disk, shells 1 and 2: shell 1 set `wrap = on` and waited; shell 2 set `tabs = 8` and saved; shell 1 saved: the file had both. **The tree before lost `tabs = 8`.** The same line: shell 2 saved `colour = Green`, then shell 1 `colour = Red`: Red. With `claimtest t.ini` holding the file in shell 2, a save from shell 1 said "In use by claimtest" after a second, the file unchanged. A new file was made private (owner read, update, delete).
- Desktop (2560 by 1440): two System Settings windows; one picked Red, then the other (still showing Blue) picked Pocket calculator: the file had both, and a new GS Term's prompt was red. `Windows.ini` still saves on closing.
- Text unchanged: System Settings, GS Edit, the open dialog and the task menu captured (`qcmp.py`) on the old and new trees: the same, apart from the random login picture, CPU percentages, and `t.ini`'s size (the fix itself).
- Merged with the other sessions' work in progress (Makefile, window server, Toolbox, GS Edit, Scout) at 21:56: builds cleanly, the same results.

Known: a copy that changes a setting and changes it back still counts it as a change, so its save puts back its own value over the other copy's. A program that already holds a claim on its own settings file would lose that claim when settings save (nobody does).

### Piece 4, step 5, bit 4 built (7 Dec 2026): document windows claim their files

Paul accepted bit 4 (7 Dec 2026). Changed: the Toolbox (`window.c`, `event.c`, `tb_private.h`, `toolbox.h`) and GS Edit (`gsedit.c`). No kernel change. Patch, test scripts and screenshots in `build/step5-bit4/`.

Decided (7 Dec 2026, Paul):

- **How a program knows (A):** `tb_window_file` returns `GS_OK`, or `GS_ERR_BUSY` if another program has the file; `tb_window_read_only(w)` asks at any time. The program greys its own Save. Chosen over a new event (every app handling it) and over the Toolbox greying a flagged Save item (the Toolbox knowing what menu items mean).
- **Telling the person: a message box** when the window is first shown, from the Toolbox, so every app gets it. Then the title bar's "read only" mark. Chosen over a note strip in the window and over sharing the info bar.
- **When the other copy lets go: nothing** (B). The window stays read only and no message shows; open the file again to change it. **This replaces question 62's changing note.** Chosen over a message box once and over a message at Save.

What you see: open a file another program has (a second GS Edit, say) and a message box says "“notes.txt” is open in GS Edit, so this window is read only. You can still type, and Save As will keep your changes." ("another program" if it isn't one of yours). The title bar says "read only"; you can type; Save is greyed; Save As saves a copy and the window becomes that file's, claimed and changeable; closing with changes asks "Save As… / Don't Save / Cancel" (question 61). Meanwhile, while a window shows a file, nobody else can save over, rename, move or delete it ("In use by GS Edit").

How it works:

- **`tb_window_file(w, path)` claims the file** (`gs_claim`, no waiting), as well as noting it for reopening. Not folders, `--` words or a file that doesn't exist yet (that's claimed when it's given again after the first save, as GS Edit does). A file we may not change (no U, locked) isn't claimed and isn't "read only" here: the program already knows that (GS Edit's own read only, with no typing).
- **The claim goes** when the window is disposed or given another file (Save As). The kernel keeps one claim a program for each file, so two windows of one program showing the same file share it; it's let go when the last of them stops. Released by the path it was claimed by, which still finds it, since nobody else can move a claimed file.
- **Once read only, stays read only** until the window is given another file, even if given the same file again (question 62 as changed above).
- **The message box** is shown from `tb_next_event` (`tbw_tell_held`), so the program has finished making the window first; one at a time.
- **GS Edit claims before reading.** It used to read the file and then say which it was: another copy could have saved in between. Now it makes (or reuses) the window, says the file, then reads it; if the read fails, the window goes (or the Untitled one goes back as it was). New `drop_doc`, shared with Close.

Tested in QEMU (a throwaway disk; `build/step5-bit4/`):

- Text, over serial (`t1.py`, `t3.py`): with `notes.txt` held by `claimtest` in shell 1, `gsedit notes.txt` in shell 2 showed the message box ("open in claimtest"); after OK, typing worked, Ctrl-S did nothing, the File menu skipped the greyed Save to Save As; Save As `copy.txt` saved it, and then from shell 3 `delete copy.txt` said "In use by GS Edit" while `notes.txt` was still claimtest's; Ctrl-S worked again; after Quit, `copy.txt` deleted. Quitting with changes in a read-only window: "Save As… / Don't Save / Cancel".
- `t2.py`: GS Edit with `notes.txt` open: `delete`, `rename` and `claimtest -w` refused, "In use by GS Edit"; GS Edit's own Save worked. `t4.py`: `gsedit new.txt` (not there yet): Ctrl-S made it and claimed it ("In use by GS Edit"); Close let it go (deleted).
- Desktop, 1280 by 800 (`dtest.py`): two GS Edits on `notes.txt` (`open` starts a second copy until bit 5): the second showed the message box (`d1-message.png`), then "read only" in its title bar, typing allowed (`d2-readonly.png`).
- Text unchanged: the 27 Toolbox text runs byte for byte the same as before, no checker errors (`build/test-tools/host/stub.c` gained stand-ins for `gs_claim`, `gs_release`, `gs_claim_holder`, `gs_tasks`).
- Merged into Paul's folder (7 Dec, ~03:40; none of the five files had changed since the copy); the folder, with other sessions' work in progress, builds cleanly.

Known: Scout's folder windows aren't claimed (folders are skipped), so a folder shown in Scout can still be renamed or moved elsewhere. The Toolbox stand-ins on the Mac never report a holder, so the text runs don't cover the message box (QEMU does).

### Piece 4, step 5: the rest of the decisions (6 Dec 2026, questions 60 to 67)

Paul answered the remaining questions before the building, so later sessions can carry on from here.

- **Question 60 (bit 3): two copies change the same setting: the later save wins, for that line only** (A). Every other change from both copies is kept. Chosen over the first save winning and over the second copy asking (a dialog inside libgs, during background saves).
- **Question 61 (bit 4): a read-only window can still be typed in** (A). Save is greyed out; Save As keeps the changes under a new name; "Save changes?" on closing offers Save As. Chosen over view only and over Save asking to save a copy.
- **Question 62 (bit 4): when the other copy lets go, the window stays read only** (A). *Changed 7 Dec 2026 (Paul): no note and no check; the read-only message is now a message box when the window opens, and nothing shows when the other copy lets go. See "bit 4 built".* Was: Its note changes to "notes.txt is no longer open elsewhere. Open it again to change it." The Toolbox checks (`gs_claim_holder`) when the window comes to the front, not all the time. Reopening loads the latest from disk. Chosen over becoming editable by itself (old text could undo the other copy's save) and over a "Try Again" button (needs reloading in the Toolbox).
- **Question 63 (bit 5): letterbox names are `PERSON-UUID/APP-UUID`**, 32 + 1 + 32 = 65 characters, always the same length, never clashing; the letterbox name limit becomes 65 (Paul's choice, replacing "user name/" names, which could run out of room).
- **Question 64: people and groups become UUIDs everywhere, before bit 5** (B, "get it all over and done with"). Owners and groups on disk, every running program's identity, access checks, accounts (`System/Users`, login, `user`, `password`, settings), `gs_api.h`'s structures. Its own job. Chosen over giving people UUIDs now and switching the rest later, and over folding it into bit 5.
- **Question 65: room in the entry: the longest name becomes 251 bytes** (A, was 255), so owner and group (16 bytes each) fit in a 512-byte entry. A new disk (no upgrades). Chosen over dropping the aux type and over 1024-byte entries.
- **Question 66: no fixed ids in the code** (A, Paul: hard-coded ids are "a recipe for disaster down the line"). `mkvol` makes fresh UUIDs for the system and the built-in groups (admin and the rest) when it builds a disk, kept in the volume header; the kernel reads them at start-up and compares against them. Only all zeros is fixed, meaning "not set". A file from another GS/OS 64 disk has owners this disk doesn't know: shown as unknown, everyone's access only, until an admin uses `owner`. Chosen over fixed well-known UUIDs and over keeping them in `System/Users` and `System/Groups` (the kernel would need those files to know who the admins are).
- **Question 67 (bit 5): `open` hands the running copy the file's UUID, not its path** (C). 16 bytes in a letter, and it still works if the file moves. Needs a way to find a file by its UUID: **the UUID index, now its own job** (Paul, 6 Dec 2026: "we really need the index/Btrieve now"), handed to another session. Chosen over raising the letter size to 1 KB for a path and over the path in a share.

- **Question 68 (bit 5): `open GS Edit` with no file, when it's already running, brings its front window forward** (A), as clicking a running app does on macOS; nothing new is made (if it has no windows, nothing shows). Chosen over a new empty window and over "forward, or an empty window if it has none".
- **Given (not asked):** if two `open`s race and both launch, the second copy finds the letterbox already taken in `tb_start`, hands its file to the first and quits.

**Order from here:** bit 3 (settings) and bit 4 (document windows) in the step 5 session; meanwhile the UUID index session does people and groups as UUIDs (questions 64 to 66) and then the index, since both change `gsfs_format.h`, `gsfs.c` and `mkvol`; then bit 5, which needs both.

### Piece 4, step 5, bit 5: plan and decisions (7 Dec 2026)

Built in four parts, each tested before the next:

- **5a, letterbox names:** a Toolbox program's letterbox becomes `PERSON-UUID/APP-UUID` (question 63). The kernel checks the part before the slash against the person's id, and the name limit grows to 65 (`GS_BOX_NAME` 66; the `box` in `ws_new_window` and `LEND_SCREEN` grows to match, still well inside a letter). A second copy finding the name taken is how "already running" is known. Nothing else changes yet.
- **5b, handing over:** the launcher (`gs_spawn_on_desktop` in libgs, used by `open`, Scout and drops on apps) asks if the app's letterbox is open (`GS_BOX_OWNER`); if so it posts the file ids instead of starting a copy. If two launches race, the second copy finds the name taken in `tb_start`, hands its files over and quits. The running copy's Toolbox gets the letter.
- **5c, the apps:** `TB_EVENT_OPEN` in GS Edit and the others that open files; `open GS Edit` with no file brings its front window forward (question 68), done by the Toolbox so every app gets it. The window server already lets a program bring its own window forward (`WINDOWSERVER_FRONT`), so no new window server message is expected.
- **5d, tidying:** drops on a running app in Scout, docs.

Decided:

- **Question 69: the running copy gets a path** (A). Its Toolbox opens the file by id (`gs_open_id`), asks where it is now (`gs_info_open`), and gives the app `TB_EVENT_OPEN` with that path. Apps already work with paths. If the file has gone, the Toolbox says so and the app hears nothing. Chosen over the id (every app repeating the same work) and over both (two things that could disagree).
- **Question 70: files given at the first launch still come in argv** (A). `TB_EVENT_OPEN` is only for files handed to a copy that's already running; each app sends both to the same "open this file" code. Text mode is untouched. Chosen over the Toolbox turning argv into `TB_EVENT_OPEN` too (every app changing how it starts, and the Toolbox telling files from options).
- **Question 71: never more than one copy** (A). Every Toolbox program opened on the desktop is one copy per person, apps and plain programs alike; a program that wants more windows opens them itself. Text mode in shells is unaffected, and GS/Term (not a Toolbox program) keeps one per shell. Chosen over a `copies = many` line in package.info (a special case).
- **Question 72: a file that doesn't exist yet is handed over by its full path** (A). Files that exist go by id; `open gsedit new.txt` with GS Edit running sends the new name as a full path, and the running copy opens an empty window for it, as a first launch does. A path too long for a letter says "Too long". Chosen over the launcher making an empty file first (left behind if never saved) and over saying no (`open` acting differently when the app is running).

**5a built (7 Dec 2026), in a copy, not merged:** held back until 5b, since on its own a second `open` of a running app does nothing (before, it started a second copy, which bit 4 made safe). Patch, test scripts and screenshots in `build/step5-bit5/` (`5a.patch`, against Paul's folder as of 12:11).

- **The kernel** (`letterbox.c`): a name that isn't the system's must start with the person's id as 32 lowercase hex digits, then `/`. What comes after isn't checked: a program could open a name after another app, but only for the same person, who could open that file anyway. `GS_BOX_NAME` is 66.
- **libgs:** `gs_app_box_name(name, app)` makes `PERSON/APP`; `app` NULL means this program's own (found through `gs_tasks`).
- **The Toolbox** (`tbg_start`): opens that one name, in place of `paul/toolbox.1` to `.99`. If it's taken, `tb_start` fails (5b hands the files over instead).
- **The window server:** box names in `ws_new_window`, `LEND_SCREEN` and its own copies grow to 66 bytes (`ws_new_window` checked to fit a letter).
- **Window Test and Solitaire** (which talk to the window server directly) use `gs_app_box_name` too, so they're one copy each as well.

Tested in QEMU (Desktop mode, 1280 by 800, `a1.py`, `a2.py`): Scout at login, GS Edit, Window Test and Solitaire all open their windows; a second `open gsedit` and `open windowtest` start no second copy (`claimtest -tasks`). A test program (`boxtest`, not in the tree) found: this person's id with any app part opens; a plain name, `alice/x`, another id, and the id in capitals are refused; 66 characters is "Bad name". The 27 Toolbox text runs are byte for byte the same as before, all `rc=0`, no checker errors.

**5b and 5c built (7 Dec 2026), in the same copy, not merged.** Patch for 5a to 5c: `build/step5-bit5/5abc.patch` (against Paul's folder as of 12:11).

- **libgs** (new `handover.c`): `gs_hand_over(box, argc, argv)` posts `struct gs_handover` letters (`gs.h`): up to 15 ids a letter; a name that doesn't exist yet as its full path, in order with the rest; no files, "come forward". Arguments starting with `-` are options and aren't handed over (so `open Scout --apps` with Scout running only brings it forward).
- **`gs_spawn_on_desktop`** (so `open`, Scout and drops on apps alike): finds the app's id (`gs_info` on its path), and if `PERSON/APP` is open (`gs_box_owner`), hands the files over and returns the running copy's task id. If it ended just before the letter went, it starts a new copy after all.
- **The Toolbox:** `tb_start` finding its name taken (two launches raced) hands its own argv over and says no, so the program ends as when the screen is refused. A letter makes the app come forward (its front window is sent to the window server again). Each file is opened by id, asked where it is now and given to the app as `TB_EVENT_OPEN` with `path` (new in `tb_event`), one at a time, after painting, so each window is on the desktop before the next. A file that can't be opened: a message box, "A file given to this program can't be opened: ...".
- **GS Edit** opens `TB_EVENT_OPEN`'s path as it does argv's (`open_file`, which brings it forward if it's already open); **Scout** opens it as a folder window. Other apps just come forward. Window Test and Solitaire (no Toolbox) ignore the letters, so a second `open` of them does nothing.
- "Too long" (question 72) is `GS_ERR_TOO_BIG`, "Too big", rather than a new error code.

Tested in QEMU (Desktop mode, 1280 by 800, `b1.py` to `b4.py`, screenshots `b1` to `b10`): with GS Edit and Scout running, `open Scout FOLDER` opened a folder window in the running Scout; `open gsedit a.txt` opened it in the running GS Edit, in front; `open gsedit` with no file brought GS Edit's window in front of Scout's; `open gsedit new.txt b.txt types.txt` gave an empty new.txt and b.txt; two files at once both opened; `open gsedit types.txt` with it already open brought it forward. Two `open gsedit` sent back to back with no GS Edit running gave one GS Edit with both files (the second copy, task 18, handed over and ended). Only ever one GS Edit and one Scout in `claimtest -tasks`. The 27 Toolbox text runs are byte for byte the same, all `rc=0`, no checker errors (`gstub.c` gained a stand-in for `tbg_next_open`).

Found: with several files where one is already open (`open gsedit new.txt b.txt types.txt`), the last (types.txt) should end in front but b.txt does. The window server tells a program "your window is in front" (`WS_FRONT`) for the program's own requests too, and the Toolbox takes a late one (from b.txt's window opening) as the person's choice, after it has already asked for types.txt. It isn't new: a drop of several files on GS Edit would do the same.

- **Question 73: the window server says who asked** (A). `WS_FRONT`'s code is `WS_FRONT_ASKED` when the program asked (showing a new window, `WINDOWSERVER_FRONT`), 0 when the person did (a click, the Window menu, a window closing). The Toolbox doesn't follow one it asked for: it notes it and sends its own front window again. Chosen over the Toolbox guessing which notices will come back, and over leaving it. Fixed and tested: types.txt now ends in front (`b4-three.png`).

**One copy, many windows** (Paul asked, 7 Dec): two documents side by side are two windows of the one GS Edit, so copying and pasting between them works (the Toolbox's scrap is the program's own). Tested: Select All and Copy in a.txt, `open gsedit new.txt`, Paste: all 166 lines in new.txt (`b5.py`, `b11-pasted.png`). Between different programs waits for the Scrap (step 6).

**5d done (7 Dec 2026): merged into Paul's folder (~12:55), not committed. Paul accepted bit 5 (7 Dec 2026, ~13:00: "all looking good").** Patch `build/step5-bit5/5abcd.patch` (5a to 5d, against the folder as of 12:11; none of its files had changed since). Changed: `gs_api.h`, `letterbox.c`, `gs.h`, `gs.c`, new `handover.c`, `toolbox.h`, `tb_private.h`, `event.c`, `graphics.c`, `windowserver.h`, `windowserver.c`, `gsedit.c`, `scout.c`, `windowtest.c`, `solitaire.c`. README and design-notes updated.

- **A drop on a running app in Scout** (`d1.py`): b.txt dropped on GS Edit's row in Scout's Apps window opened in the running GS Edit, in front (`d3-dropped.png`); still one GS Edit. Scout's comment on `open_in_app` updated.
- **Merged as tested:** the patch applied to a fresh copy of the folder, which matched the work copy (apart from the Oceanus session's `world.h`) and built cleanly; there `b1.py`, `b5.py` and `d1.py` gave the same results and pictures, and the 27 Toolbox text runs were byte for byte the same as before, all `rc=0`, no checker errors. Then applied to the folder; every patched file matches the fresh copy.

To try by hand (Desktop mode): `open gsedit notes.txt`, then `open gsedit other.txt` (a second window, one GS Edit in Ctrl-T's list); click Scout, then `open gsedit` (GS Edit comes forward); drop a text file on GS Edit in Scout; copy and paste between two GS Edit windows.

Known: options (`--apps`) aren't handed over, so `open Scout --apps` with Scout running only brings it forward; Window Test and Solitaire (no Toolbox) ignore handed-over files and "come forward"; a file moved between `open` and the running copy opening it is untested (it goes by id, so it should be found).

Not tested yet: a drop on a running app in Scout (it goes through `gs_spawn_on_desktop`, so it should hand over too); a file moved between `open` and the running copy opening it.

### Piece 4, step 6: the Scrap (7 Dec 2026)

Copy and paste between programs (the decision is under "Stage 6 (windows): decisions so far": one Scrap for each person, kept in memory by a small system program started by login; the Toolbox reaches it by letterbox, big copies go in a share). Today each program's Toolbox keeps its own (`textedit.c`).

Built in four bits, each tested before the next:

1. **The Scrap program and libgs calls** (`gs_scrap_put`, `gs_scrap_get`), with a small test command. Tested over serial between two shells.
2. **The Toolbox uses it:** `tb_text_cut`, `tb_text_copy` and `tb_text_paste` go through libgs, so every app gets it unchanged; if the Scrap can't be reached, the program's own scrap as now. Tested between GS Edit and System Settings, and GUI and text copies; the 27 text runs byte for byte the same.
3. **GS/Term's Paste** types the Scrap into the shell (no longer greyed).
4. **Tidying:** logout, big copies, docs, the hand-test list.

Copying from GS/Term stays for later, with selecting text by mouse.

Decided:

- **Question 77: the program is `System/Scrap`** (A), named as on the IIgs and in the Toolbox. Chosen over `Clipboard` (other systems' word) and `scrapkeeper` (clunky).
- **Question 78: at logout the Scrap is emptied** (A). The Scrap program ends with the session; nothing is written to disk, so a copied password doesn't outlive it. Keeping it to the next login could be added inside the Scrap program alone later. Chosen over saving it in `Home/Settings` at logout and over keeping it running until shutdown.
- **Found (not asked):** there is one session at a time on the whole computer (one `login`; serial and the screen are two ways into it, and extra shells belong to it), so one Scrap a person is one Scrap a session. At logout login stops every program the person runs (`stop_all`).
- **Question 79: the Scrap runs as the person, like any app** (A). Login starts it in each session, as it does the task menu; its letterbox is `PERSON/APP` like every app's, found the way `open` finds a running app. Only the person's programs and the system may post. Logout ends it, which empties it (question 78). GS/Term (the system) can still reach it. Chosen over a system program with a plain letterbox `scrap`, started and stopped by login, and over one system program from start-up to shutdown told to empty at each logout (a lost message would show the last person's Scrap).
- **Question 80: several kinds at once, each labelled with its file type** (A), as the IIgs Scrap Manager and classic Mac did. A copy may put in, say, TXT and a picture; a paste takes the kind it understands. The Toolbox puts in only TXT for now. Chosen over one kind at a time (a picture program couldn't offer its text too) and over plain text with no label (pictures would change the format).
- **Question 81: the Scrap keeps its own copy** (A). A copy hands the kinds over in a share; the Scrap copies them into its own memory (counted against it, not the program copied from); a paste gets a read-only share back. Paste works after the program copied from has quit or crashed. Chosen over the program copied from keeping it and the Scrap asking it at paste time (lost if it quits; a frozen program hangs a paste; every app answering requests).
- **Question 82: up to 64 MB a copy, the share limit** (A). Bigger says "Too big to copy" and the Scrap keeps what it had. No new limit. To check in QEMU how a big copy does at 512 MB (it's briefly there three times: the app, the share, the Scrap). Chosen over 16 MB (one more number) and 1 MB (Select All on a long file would fail).
- **Question 83: bit 1 is tested with a real command for everyone** (B): showing the Scrap and putting a file into it from a shell, useful in CLI mode and on the serial line. Its name, options and help to design. Chosen over a test program kept in the tree (`claimtest`'s way) and one outside it.
- **Question 84: the command is `scrap`** (A), with switches as `cat` has (letters together in any order). The word used everywhere else; no clash with the program `System/Scrap` (another folder, and the shell never runs system programs by name). Chosen over `clip` (a second word for one thing) and a pair such as `toscrap` and `fromscrap`.
- **Question 85: a small set of switches** (A). `scrap` prints the Scrap's text ("The Scrap is empty." if none); `scrap FILE` puts a file's text in, replacing what was there (not text: "Only text can go in the Scrap for now"); `scrap -v` lists each kind and its size; `scrap -e` empties it. Chosen over adding `-t TYPE` now (nothing pastes pictures yet; it can come with them) and over only printing and putting in.

### Piece 4, step 6, bit 1 built (7 Dec 2026): the Scrap program and `scrap`

Built and tested; **merged into Paul's folder (7 Dec 2026), not committed** (question 86, Paul: merge now). The patch applied to a fresh copy of the folder (after df84ae0), built cleanly and gave the same `t1.py` results; then applied to the folder, every file matching the fresh copy. Patch, test script and serial log in `build/scrap-bit1/` (`bit1.patch`). No kernel change. README and design-notes updated.

- **`System/Scrap`** (source `userland/system/scrapserver.c`, since the command is already `scrap` in the build): login starts it after the task menu, as the person. It opens `PERSON/APP` (its own file's id); a second copy finds the name taken and ends. The Scrap is one share: a table (up to 8 kinds, each a file type, place and length), then the kinds. A copy's share is checked (the table read once, every kind inside the share) and copied into a new share of its own. A paste is given that share read only; if it can't be (a share has room for 4 holders), a copy of it.
- **libgs** (`scrap.c`, `gs.h`): `gs_scrap_put(kinds, count)` (0 empties), `gs_scrap_get(type, &scrap)` and `gs_scrap_done`, `gs_scrap_list`. Each call posts a letter naming the caller's answer box (`PERSON/scrap.TASK`, opened the first time) and waits up to a second; answers must come from the Scrap and carry the call's number, and a late one's share is let go. `GS_ERR_NOT_FOUND`: the Scrap isn't running (or, for get, has none of that kind).
- **`scrap`** (`userland/commands/scrap.c`), as question 85. A file counts as text as the system judges it (`ft_looks_like_text`, and no zero bytes). Text that doesn't end in a newline gets one when shown, so the prompt starts on its own line.

Tested in QEMU (text, a fresh throwaway disk, `t1.py`): empty at first; `scrap "/Main Drive/Read Me"`, then `scrap -v` ("TXT 314 B") and `scrap` (the text); from shell 2 the same Scrap; the kernel refused ("Only text can go in the Scrap for now"), a folder, a missing file, `-e` with a file, two files; `-e`, `-ve`, `-v FILE`; `tasks` shows Scrap; after logout and login, empty.

Not yet tested: a big copy (bit 4); the system (GS/Term) reaching the person's Scrap (bit 3 needs a way to name the person).

Bit 2 (the Toolbox uses the Scrap), decided:

- **Question 87: Paste stays on in the menu bar, as now** (A); with an empty Scrap it does nothing. On the desktop a program's menus are sent ahead, so it can't know when another program copies. Chosen over the Scrap telling every program on every copy so they grey Paste (a broadcast, and menus sent again each time) and over checking as the Edit menu opens (the window server opens it without asking the program). As on the IIgs and classic Mac. **Paul added: the right-click menu must have Cut, Copy and Paste too.**
- **Question 88: the Toolbox makes the right-click menu for every text area and text field** (A): Cut, Copy, Paste, a line, Select All. Cut and Copy greyed with nothing selected or in a password; Cut and Paste greyed when the text can't be changed; Paste greyed when the Scrap has no text (this menu is made at the click, so it can ask). The Toolbox does the choice itself; the app never sees the click. In text, the drop-down list, as Scout's. Chosen over apps adding their own items (a new call; can come later) and over each app making its own.

### Piece 4, step 6, bit 2 built (7 Dec 2026): the Toolbox uses the Scrap, and the text right-click menu

Built and tested; **merged into Paul's folder (7 Dec 2026), not committed** (Paul: merge). On a fresh copy of the folder (with other sessions' work in progress: Oceanus, Rex Rocket, the GPU session's `screen.c`) the patch applied cleanly, built, and gave the same `d1.py`, `d2.py` and text-run results; then applied to the folder, every file matching the fresh copy. `build/test-tools/host/stub.c` has the `gs_scrap_` stand-ins now (old copy `stub.c.before-scrap-bit2`). Patch, test scripts and screenshots in `build/scrap-bit2/`. No app changes, no kernel change.

- **Copy and Cut** (`textedit.c`) put the selection in the Scrap as TXT. "Too big to copy" (question 82) shows a message and the Scrap keeps what it had. If the Scrap can't be reached (not running, or no answer in a second), the program keeps its own, as before.
- **Paste** takes the Scrap's TXT; with none, nothing. Only if the Scrap can't be reached does it use the program's own.
- **libgs:** "the Scrap isn't running" is now `GS_ERR_NO_TASK` (it was `GS_ERR_NOT_FOUND`, which also means "none of that kind"), so the Toolbox can tell the two apart. `scrap` says the same as before.
- **The right-click menu** (`window.c`, `tbw_text_menu`): a right click on a text area or field (not greyed) opens Cut, Copy, Paste, a line, Select All, greyed as question 88. The cursor goes to the click, unless it's on the selection, which stays. The field gets the keys. The Toolbox does the choice; Cut and Paste give the program `TB_EVENT_TEXT`, as typing does, so GS Edit marks the file edited. Works in dialogs too (`dialog.c`), such as Standard File's name field. A right click anywhere else still goes to the program (`TB_EVENT_CONTEXT`), as for Scout.
- **Text mode:** there's no right click in text (GS/Term doesn't pass the mouse to programs), so the menu is desktop only for now; the keys (Ctrl-X, C, V) and the Edit menu use the Scrap in text too.

Tested in QEMU (Desktop mode, 1280 by 800, `d1.py`, `d2.py`):

- `scrap "/Main Drive/Read Me"` in the serial shell, then Ctrl-V in GS Edit on the desktop: the Read Me pasted (`d2-pasted.png`).
- Right click with nothing picked: Cut and Copy greyed, Paste and Select All on (`d3-menu-nothing-picked.png`). On a double-clicked word: the word stays picked, everything on (`d4-menu-on-word.png`); Copy, then `scrap` in the shell said "Welcome", `scrap -v` "TXT 7 B". Right click after the last line, Paste: "Welcome" there (`d6-pasted-welcome.png`).
- Save As: right click on the picked "new" in the name field (`d9-field-menu.png`), Paste: "Welcome.txt" (`d10-field-pasted.png`); saved as Welcome.txt with the text.
- GS Edit in text on the serial line: Ctrl-V pasted the Scrap (saved and checked with `type`); after `scrap -e`, Ctrl-A and Ctrl-C there put it back (`scrap -v`: "TXT 314 B").
- `t1.py` (the `scrap` command) gives the same results as bit 1.
- Text unchanged: the 27 Toolbox text runs byte for byte the same as the folder's, all `rc=0`, no checker errors. `build/test-tools/host/stub.c` needs stand-ins for the `gs_scrap_` calls (saying not running, so the Toolbox keeps its own); the new one is `build/scrap-bit2/stub.c`.

Not tested: the Scrap stopped while a program runs (the program's own scrap takes over; covered only by the text runs); a password field's menu (Cut and Copy greyed by the same flag as Ctrl-C).

### GS/Term runs as the person (7 Dec 2026, before bit 3)

Paul asked whether both GS/Terms (CLI mode's on the whole screen, and the desktop's in windows) run as the system. They did: login started them with `gs_spawn`, so they took login's identity, because they use calls only the system may make (reading a shell's output, typing into it, setting its size; and in CLI mode, the screen). That's a risk: GS/Term reads what the person's programs print, escape codes included, so a bug there could be used to run code as the system; its icon codes made it read SVG files as the system (guarded to icon files, but still, a package's `Icon` in someone else's private folder could be shown); and it could read and type into any shell. And it would need a special "whose Scrap" call for Paste.

- **Question 89: both GS/Terms run as the person** (A). The kernel lets the person a shell belongs to read, type into and size their own shells only, from the program that has that shell's window; in CLI mode, the screen can be lent to the person's GS/Term. Login starts GS/Term as the person, as it does the task menu. Paste then uses the ordinary calls. Built as its own bit before bit 3. Chosen over only the desktop's GS/Term now (CLI mode left with a known gap) and over leaving both as the system with the risk written down.
- **Question 90: CLI mode's GS/Term draws into a share and the window server shows it on the whole screen** (B), like a window with no frame. No person's program ever touches the screen (the kernel's rule, `screen.c`, stays true), and the window server stays in charge of what's on it. Chosen over the kernel lending the real screen to that one program (the screen's memory in a person's program: a subverted GS/Term could draw a fake login) and over leaving CLI mode's GS/Term as the system for now.

What it takes (an audit, 7 Dec): the kernel's console calls (read, type into, size a shell) allowed for the shell's owner from the program with its window; `gs_spawn_as` able to start a program with no console (today it lands on console 0, the system's); letterbox names `PERSON/gsterm` and `PERSON/gsterm-N`; at logout, login ends GS/Term before stopping the person's programs, and the polite quit round leaves terminals out (stopping one closes its shell, which could be the one logging out); the full-screen output stream (`GS_CONSOLE_MIRROR`) only for the program the window server shows full screen, and only while the front console is the reader's own (console 0, the system's, comes to the front for a moment at logout). GS/Term shows in the person's task list and can be stopped (as its close box). Fonts and System/Icons are readable by everyone; a package's `Icon` in someone else's private folder now shows the standard icon instead.

In three parts: **1**, the desktop's GS/Term as the person; **2**, CLI mode's, through the window server (question 90); **3**, GS/Term's Paste (step 6, bit 3).

### GS/Term as the person, and its Paste: built (7 Dec 2026)

All three parts built and tested; **merged into Paul's folder (7 Dec 2026, ~15:56), not committed.** The GPU session had changed `gs_api.h` and `process.c` meanwhile (other parts of them); the patch applied cleanly to a fresh copy with that work, built, and gave the same results (`p2`, `p4`, `p5`, `c1`, `d1`); then applied to the folder, every file matching the fresh copy. Patch, test scripts and screenshots in `build/scrap-bit3/` (`bit3.patch`).

**Paul (7 Dec): CLI mode's GS/Term needs a Paste too.**

- **Question 91: the system key and V** (A; Ctrl-Option-V on the Mac, Ctrl-Alt-V too), as in a GS/Term window. Chosen over Shift-Insert (many keyboards, the Pi 400's and Macs', have no Insert) and over both. Ctrl-V stays the programs' (GS Edit in the shell).

Built and tested; **merged into Paul's folder (7 Dec 2026, ~16:07), not committed** (on a fresh copy after db843fe the patch applied cleanly, built, and `c3.py` and `p5.py` gave the same results; then applied to the folder, every file matching). Patch `build/scrap-bit3/cli-paste.patch`:

- **Window server:** while GS/Term borrows a picture, the system key and V (or Ctrl-Alt-V) isn't typed: it posts GS/Term `WINDOWSERVER_PASTE` (40).
- **Kernel:** the terminal login named may type into the front console (unnamed `GS_CONSOLE_TYPE`), only while that console is its person's.
- **libgs:** `gs_picture_pastes(box)` counts the pastes asked for (kept too if one comes while `gs_show_picture` waits).
- **GS/Term:** pastes the Scrap into the shell in front, as Edit > Paste does in a window (the same filtering of control keys).

### Piece 4, step 8: tidying up (7 Dec 2026)

1. **"This needs the desktop."** Built and merged into Paul's folder, not committed (`build/step8/note.patch`; test `n1.py`). The desktop-only calls are `tb_set_painter`, `tb_set_size_limits`, `tb_set_zoom_size`, `tb_keep_place_as` and `tb_start_drag`. In text, made while the program handles a menu choice (the last event it got was `TB_EVENT_MENU`), the Toolbox greys that item and shows a Note, "This needs the desktop."; at any other time they're quietly ignored, as before. In `event.c` (`tbx_needs_desktop`), called at the top of each of those calls (`window.c`); `toolbox.h` lists them. Tested over serial with a throwaway program whose menu item sets a zoom size: the first Ctrl-K showed the Note, the second did nothing (greyed). The 27 Toolbox text runs are byte for byte the same, all `rc=0`, no checker errors (none of them makes those calls from a menu).
2. **The docs:** README, design-notes and desktop-spec checked for GS/Term's old description (a system program borrowing the screen); notes added where it changed.
3. **The Project copies** and 4. **the live design doc:** this session can't reach claude.ai (the Project or the artifact), so Paul updates them, or a session with that connector does.

### Piece 4, step 6: built (7 Dec 2026), accepted by Paul

Paul hand-tested it (7 Dec 2026): "it all works". Step 7 (GS/Term in windows) accepted at the same time.

Everything is merged into Paul's folder: bits 1 and 2 (committed), GS/Term as the person with its Paste, and CLI mode's Paste. Bit 4 (tidying) was docs and this list; Paul thought a big-copy test wasn't needed.

To try by hand (`make run`, Desktop mode unless it says CLI):

1. **Between programs:** in GS Edit, select some text and Copy; open System Settings (or Save As in GS Edit) and Paste into a field.
2. **Right click:** in GS Edit with nothing selected (Cut and Copy greyed); on a selected word (all on); Paste at the end; Select All. In a dialog's field too.
3. **The shell and the Scrap:** in a GS/Term window, `scrap` shows what you copied; `scrap -v`; `scrap "Read Me"`, then Paste in GS Edit; `scrap -e`, then Paste does nothing.
4. **GS/Term's Paste:** copy a command in GS Edit, then Edit > Paste (or the system key and V, Ctrl-Option-V on the Mac) in a GS/Term window; Return runs it.
5. **CLI mode:** set Start in to CLI, log in: GS/Term looks and works as before (typing, `cat`, Ctrl-T, Ctrl-E and Ctrl-N, GS Edit); copy in GS Edit, quit it, then Ctrl-Option-V at the prompt.
6. **Logging out:** with GS Edit and a GS/Term window open, Log Out from the badge menu, and `logout` typed in a GS/Term window; and in CLI mode. Each time the login screen comes back, and logging in again empties the Scrap (`scrap` says "The Scrap is empty.").
7. **GS/Term is yours:** `tasks` lists gsterm among your programs; Ctrl-T can stop it (its window closes, as with the close box).

Tested in QEMU, CLI mode (`c3.py`): "cat -v" copied in GS Edit in the shell; at the prompt the system key and V typed it (`c11-pasted.png`), Return ran it; Ctrl-Alt-V typed it again (`c12-ctrl-alt-v.png`). A GS/Term window's Paste the same as before (`p5.py`).

**Part 1, the desktop's GS/Term:**

- **Kernel** (`console.c`): the named console calls (a console's window size, its copy, typing into it) are allowed for the system and for the console's owner; reading and typing only by the program holding the window. Typing into the front console (no name) and the unnamed mirror stay the system's. New `console_terminal(task)`: a console's window or the mirror's reader. `process.c`: such a terminal isn't asked to quit (`GS_QUIT_ASK` says `GS_ERR_BUSY`, which the quit round skips), since stopping it closes its shell, perhaps the one logging out. `gs_spawn_as` can start a program with no console (`gs_identity.console = GS_CONSOLE_DESKTOP`); before, it put it on console 0, the system's.
- **login:** `gsterm --window N` started as the person with no console; the Scrap too (it was on console 0). At logout, CLI mode's GS/Term is ended before the person's programs are stopped.
- **GS/Term:** letterboxes `PERSON/gsterm-N` (any person's name must start with their id).

**Part 2, CLI mode's GS/Term** (question 90):

- **Kernel:** new `GS_CONSOLE_TERMINAL` (18, system only): login names CLI mode's GS/Term. Only that task may read the mirror (unnamed `GS_CONSOLE_MIRROR`) and set the screen's size (unnamed `GS_CONSOLE_SET_SIZE`), and it gets only what the person's own consoles show: console 0 (the system's, in front for a moment at logout) is never copied to it.
- **Window server:** a new way to borrow, `WINDOWSERVER_SHOW_PICTURE`: the borrower gives a share the size of the screen, read only, with its `LEND_SCREEN`; the window server keeps the screen and copies each part the borrower posts (`WINDOWSERVER_PICTURE_SHOW`) onto it, answering `WINDOWSERVER_PICTURE_SHOWN`; keys go into the front console as before. Only the system, or the task login named (`WINDOWSERVER_TERMINAL`, from login only), outside a desktop session, with a letterbox of its own, may borrow this way; one that asks before login has said waits. When the borrower ends (a bell on its end), the screen goes to the next borrower (the login screen) or back to the window server. `windowserver_message` gained `share`.
- **libgs:** `gs_borrow_picture`, `gs_show_picture` (`lib/windowserver.c`).
- **GS/Term:** draws into the share (`PERSON/gsterm` letterbox), and shows each changed part through the window server.

**Part 3, Paste** (step 6, bit 3): GS/Term's Edit > Paste is on (question 87: never greyed), shortcut system key and V. It types the Scrap's text into the shell as if from the keyboard; a new line (LF, CR or CR LF) is Return; other control keys (Ctrl-T, Ctrl-E, Esc) are left out, so a paste can only type text. Several lines run as several commands, as typing them would.

Tested in QEMU (1280 by 800, fresh throwaway disks):

- Desktop (`p1.py` to `p5.py`): GS Term from the shell opens a window; `tasks` lists gsterm among alice's own programs (only your own are shown, so it runs as alice); typing, `cat` with icons; Ctrl-E opens a second window, its close box closes it and its shell; `logout` typed in a GS/Term window logs out cleanly; the badge menu's Log Out with GS Edit and a GS/Term window open logs out, and the next login brings both back (gsterm again as alice). A test program (`contest.c`, not in the tree) as alice: typing into shell 1 (no window) and into GS/Term's shell 2 refused; reading shell 2's copy refused; taking shell 2's window "In use"; a closed console refused.
- CLI mode (`c1.py`, `c2.py`): GS/Term on the whole screen as alice (`tasks`), `cat` with icons, `help`, Ctrl-T's task menu over it and back, Ctrl-E and GS Edit in shell 2, Ctrl-N; `logout` from shell 1 asked GS Edit "Save the changes?" in shell 2 (GS/Term left alone), Don't Save, then the login screen; logging in again: GS/Term as before.
- Paste (`p5.py`): "cat -v" copied in GS Edit; Edit > Paste in a GS/Term window typed it (`p10-pasted.png`); Return ran it; the system key and V typed it again (`p11-shortcut.png`).
- Bits 1 and 2's `d1.py` the same as before.

Known: GS/Term's own messages ("can't open its letterbox") go nowhere now (it has no console). CLI mode's GS/Term has no Paste (it has no menus; the keys go to the programs in the shell). Each part GS/Term shows is copied onto the screen by the window server, with an answer each time; fine for text in these tests, not measured.

### People and groups as UUIDs: done (6 Dec 2026)

Questions 64 to 66, built by the UUID index session. **Format version 4: run `make new-disk`.** Decided along the way (Paul's choices):

- The account files write ids with hyphens, lowercase. A damaged `System/Accounts` stops login and names the line; setup runs only when the file is missing.
- `gs_volume` gives the disk's 5 built-in ids. Programs don't compare against them: the kernel says "system" or "admin" with `GS_WHO_SYSTEM` and `GS_WHO_ADMIN` (`gs_user_info.who`, `gs_task_info.who`, a letter's `from_who`).
- Run lists hold ids only, up to 32 on one line. `mkvol` turns `run groups = admin` in a command's source into this disk's admin group id; people can only be ids there. A run list that isn't all ids, or is too long, stops the app running for anyone (the kernel says "bad format"); `access ... run open` or `run owner` starts it again. `access` and System Settings still take and show names.

What changed: `gsfs_entry` has `gs_id owner, group` (the aux type moved after the forks, the name is 251 bytes, still 512 bytes an entry); the volume header has `struct gs_builtin_ids`; new items belong to the system (`gsfs_create`). `GS_CALL_SET_OWNER` takes two `gs_id` pointers, `GS_CONSOLE_NEW` a pointer to the person's id (`gs_console_new`). `struct ws_desktop`'s home is 184 bytes so it still fits a letter. `GS_SETTINGS_MAX_VALUE` is 1536, for a full run list. libgs: `gs_new_id`, `builtin_id`, `group_name` and `user_name` take ids. Scout keeps a Mac file's owner and group numbers beside the item.

Tested in QEMU on a fresh disk: setup makes alice (admin); she adds bob (users) and makes a file in her home; bob is refused her home and her file, owns his own, and `restart` (run groups = admin) refuses him; after a reboot all of it holds, and alice sees bob's files as his. A run list naming bob lets him run `tasks`; after bob is removed and a new bob added, the list shows "unknown" and the new bob is refused. Run lists with 32 ids run; 33, a name, a 1,500-character line refused; the first of two lines wins. A Desktop-mode login reaches Scout's desktop. The 27 Toolbox text runs are byte for byte the same (the test stub in `build/test-tools/host/stub.c` now has the new `gs_file_info` and `gs_user_info`, and stand-ins for settings, `gs_argc` and `gs_random`, which the Toolbox now uses).

### Removing a person: decisions (6 Dec 2026)

Paul's rules, from the reused-name test (a new person given a removed person's name found the old home, owned by the old id: the ids kept it safe, but it was left behind):

- **Removing someone removes everything they own**, anywhere on the disk, not just their home. They come off every run list too.
- **They're logged out straight away.**
- **The filesystem's rules still apply** to the admin doing it. A locked item, or one another program has claimed, isn't forced: the admin is asked what to do with it.
- **Anything kept goes to the admin doing the removal**, so nothing is left owned by an id nobody has. The account goes last.
- **Order (A):** the UUID index comes first, with two keys, file id and owner id, so "everything Bob owns" is one look-up. Removing a person is built on it. Until then `user remove` stays as it is.

### The UUID index: decisions (6 Dec 2026)

- **On each disk, kept by GSFS** (A), for the kernel and `mkvol` alike; the boot loader only reads.
- **Two keys:** file id, and owner id (for removing a person; later quotas and "everything Bob owns").
- **Each file id's record: where its entry is, and its folder's id** (A). One read finds it; following folder ids up to the root gives every folder above it, so opening by id checks R all the way down like a path does. Moving a folder changes only its own record.
- **Where it lives: blocks the volume header points to** (A), like HFS+'s catalogue. In no folder, so no program can see, open, rename or delete it. It grows block by block. `mkvol` can print it and check it against the disk.
- If an update is cut short, the index is rebuilt from the folders at the next start; the folders always win.
- Bits: 1, a B-tree module in `common/` (tested on the Mac against a plain list); 2, the index on disk, kept by `mkvol` and GSFS; 3, recovery; 4, opening by id; 5, removing a person.
- **The B-tree is general** (Paul's choice B, so nothing is limited later): keys up to 255 bytes and records (key and value) up to 1,000 bytes, any length, sorted by the caller's rule or plain bytes. The file index uses it now; libgs's `gsdb` can move onto it later with its calls unchanged (its records are small; one over 1,000 bytes would need more thought).

**Bit 1 done (7 Dec 2026): `common/btree.c`, `common/include/btree.h`.** About 740 lines; 15 KB of code; under 1 KB of stack a call; no library calls, so the same code serves the kernel, the boot loader, `mkvol` and libgs. 4 KB pages: page 0 describes the tree; nodes hold variable-length records with a table of places; a spare-page list; splits by bytes; a node under a quarter full joins a neighbour when both fit. The caller gives read, write and add-a-page (`struct btree_store`). Every page is checked as it's read: damage gives `BTREE_ERR_DAMAGED`, never a crash. `btree_check` checks a whole tree (order, depth, count, every page used once). Tested with `make test-btree` (`tools/btree_test.c`, under the address checker): random adds, replaces, deletes, gets and walks, each checked against a plain sorted list, in plain byte order and in gsdb's "no capitals first" order, growing, shrinking and growing again, reopened every 5,000 operations, then emptied; then 3,000 damaged copies each. 8 million operations over four seeds (trees 4 deep, 42,000 records): all correct, no crash. GS/OS builds and boots with it (the boot loader is 59 KB, was 43 KB).

Decided for bit 2 (7 Dec 2026): the index has **owner and group** keys (A: groups people make later can be removed the same way); **where an entry is: its slot number in its folder** (A), so a folder copied to new blocks when it grows changes nothing in the index.

**Bit 2 done (7 Dec 2026): the index on disk. Format version 5: run `make new-disk`.** The volume header has `struct gsfs_fork index` (never more than 4 runs; it grows like a folder, by `grow_fork`, which folders now share). Records (`gsfs_format.h`): file (kind 1, id) -> folder id and slot; owner (2, owner id, id); group (3, group id, id). Every entry write goes through `save_entry`, which compares the slot's old and new entry and calls `index_entry`; the root's (in the header) through `save_root`; compaction calls it for each item it slides. A move writes the new slot first, then clears the old: the file record already points to the new place, so clearing the old one leaves its records alone. Each `gsfs_node` now carries its folder's id and slot. If a change to the index fails, `fs->ix_bad` is set (the folders are still right; bit 3 rebuilds). A disk whose index can't be opened still mounts. `gsfs_index_place` finds where an id is (for bit 4). `mkvol index <image>` walks every folder and checks each item has exactly its three records, nothing extra, and the tree is sound; every `mkvol` command fails if it left the index behind.

Found and fixed on the way: `gsfs_move` wiped an item's name when it was moved into the folder it was already in (the new name was its own, cleared before being copied).

Tested: the whole Makefile build (214 items, 642 records) checks clean. Random `mkvol` runs, 5 seeds, about 6,800 operations (folders, files, moves, deletes, owner changes, folders emptied and compacted by `mkvol defrag`), the index checked after every batch of 40: always exact. A folder of 300 files grown while another filled the space after it (so it was copied to a bigger run): exact. In QEMU, GS/OS itself: setup, `user add`, create, copy, rename, move, a folder renamed, owner changes, 40 files made and 36 deleted, then a clean shutdown: exact (239 items). Then Tidy, left idle for 4 minutes, compacted the home folder (24 KB back): still exact. The 27 Toolbox text runs: identical. The kernel is 650 KB, the boot loader 62 KB. Bundle: `build/index-bit2.tgz`.

Decided for bit 3 (7 Dec 2026): **the disk is marked around each change** (A, over once a session and over a journal); **an item left in two places is finished, by a note in the header** (A, over keeping the first found and over leaving both).

**Bit 3 done (7 Dec 2026): recovery.** No new disk needed: the new header fields sit in spare bytes, and zeros mean "nothing under way".
- `index_changing` is set on the disk before an entry is written (`ix_mark`, from `save_entry`, `save_root` and compaction); the header write that ends every change (`commit`) clears it. Compacting a folder that's already small now commits too (it returned without, so the mark would have stayed).
- `moving`, `moving_folder`, `moving_slot`: the item moving and where to, written with the mark before a move between folders (`gsfs_move`) and before each item compaction slides (`note_move`).
- Mounting for writing (the kernel, `mkvol`) with the mark set, or an index that won't open, rebuilds it (`gsfs_index_rebuild`): every folder, depth first, without the call stack (up to `GSFS_IX_DEPTH`, 256, folders deep). A second copy of an id isn't walked into. If the noted item reached its new slot, the copy left behind is cleared: the move is finished. The kernel says "Index: rebuilt, N items (the last change was cut short)"; `mkvol` says so too. The boot loader (read only) leaves it.
- When the index itself grows by moving to a bigger run, its old blocks are freed only after the header points to the new ones (`ix_old`, freed in `commit`), so a rebuild can safely give back whatever the header names. A change cut short at that moment can leave a few blocks unused.
- **Found on the way, and older than the index:** a move or compaction cut short left the item in two folders (or two slots), sharing its data blocks, so deleting either would have freed the other's data. The note fixes that.
- Test only: `MKVOL_STOP_AFTER_WRITES=n` stops `mkvol` dead after n block writes.

Tested: every possible stopping point (stopped after 0, 1, 2... writes) of 10 kinds of change (add, add into a full folder so it grows, again, replace, move a file, move a folder, delete, owner, make a folder, compact), 215 in all: after each, the next mount gives an exact index (179 needed a rebuild). Moves: the file is in exactly one place afterwards, contents intact. The rebuild itself stopped at each of its 142 writes: the next mount still recovers. GS/OS: a move cut short on the Mac, then booted: the kernel rebuilt the index and finished the move. Six rounds of GS/OS killed during typed-ahead changes: exact each time. Bit 2's random test: exact. The 27 Toolbox text runs: identical. Bundle: `build/index-bit3.tgz`.

**Bit 4, opening by id: in four parts** (7 Dec 2026): 4a, finding an item by its id in GSFS (tested on the Mac); 4b, the kernel opening it for reading, with the full access checks; 4c, saving to a file opened by id (at close, found by its id again: moved, access checked at its new home; deleted or claimed, the save refused and the old file kept); 4d, libgs, a way to try it in the CLI, the docs.

Decided for bit 4 (7 Dec 2026): **a flag on the open call, `GS_OPEN_BY_ID`** (A), the 16-byte id where the path goes. Reading, writing and the resource fork work as before, and there's no new call number to clash with addo's. Chosen over a call of its own (most of open's code twice) and over turning the id into a path first (the file could move in between, and a program would learn the names of folders it may not read).

Decided for bit 4 (7 Dec 2026): **a program can ask an open file where it is now** (A): its path and info as they are at that moment, even after a move. For files opened by path too. Chosen over the open writing the path back (out of date once the file moves) and over the file handle alone (no window title, no claim by path). **Asked with a flag on the info call** (A, 7 Dec 2026): `GS_CALL_INFO` (fd, info, `GS_INFO_OPEN_FILE`, path buffer of `GS_PATH_MAX`, 512). No new call number. Chosen over a call of its own giving only the path (two steps, and a number to clash).

**Built (7 Dec 2026), merged 7 Dec 01:45:** `sys_info_open` (`syscall.c`) finds the open file again by its id with `checked_find_id`, so the same checks as a path; the open file then remembers where it was found. libgs: `gs_open_id(id, mode)` and `gs_info_open(fd, &info, path)` (`gs.h`, `gs.c`), for every program. A new file opened for saving has no id until it's saved (its node is now cleared at the open): `GS_ERR_NOT_FOUND`. Tested in QEMU (`idtest follow`, `s5.py`, `qemu-follow.log`), one file opened by path and by id: both follow a move and a rename; the folder made unreadable, "Not allowed (try addo)", then the path again once put back; deleted, Not found; a new file not saved, Not found (and saving it still works); the screen and a handle not open, "Bad file number". `mkvol index` clean.

**Bit 4b done (7 Dec 2026), merged 7 Dec 01:45: the kernel opens by id for reading.** `GS_OPEN_BY_ID` (0x200, `gs_api.h`) with `GS_OPEN_READ`, the resource fork too; files and folders (a folder by id lists like one by path). `checked_find_id` (`access.c`, `process.h`): R on every folder above (`gsfs_find_id`'s check, through `may`), then the rights on the item, and claims for U and D, as `checked_lookup` does for a path; an admin with admin on passes, as by path. The open file keeps the path it was found at. A wrong index found here is rebuilt there and then, and the kernel says "Index: rebuilt, N items (it was wrong)". Writing by id gives `GS_ERR_BAD_CALL` until 4c. Changed: `gs_api.h`, `access.c`, `process.h`, `syscall.c` (patch `build/index-bit4/bit4.patch`, with what follows, made in a copy, since addo and others are changing these files; merged at the end of bit 4).

Tested in QEMU (a throwaway disk, text mode over serial; `build/index-bit4/`: `idtest.c`, a test command not for the tree, `s3.py`, `s4.py`, logs): alice reads her file by id; still after it's moved into another folder and renamed; a folder by id lists (1 item); the drive itself by id (5 items); the resource fork (0 bytes); writing by id refused; a made-up id: Not found. bob: alice's file, which everyone may read but in her private home, refused by id as by path; a public file read by id. alice (admin, admin off): bob's private file refused, "Not allowed (try addo)"; with `addo`, read. Deleted: Not found. An index broken on purpose on the Mac (`breakix.c`): GS/OS rebuilt it at the open, found the folder, and `mkvol index` was clean after.

Decided for 4c (7 Dec 2026): **every save follows the file's id** (A), whether it was opened by path or by id. Moved while open: saved in its new home, checked there. Deleted: refused (the app is told, and can offer to save somewhere else). A file new when the save began still goes to the path it was given. Chosen over only files opened by id following (a moved file got a second copy at its old place; a deleted one was quietly made again).

**Bit 4c done (7 Dec 2026), merged 7 Dec 01:45: saving follows the id.** At the end of a save (`close_file`), a file that was there when the save began is found again with `checked_find_id`: R on every folder above it where it is now, U, claims; and not locked (new: a file locked while being saved is now refused, as one locked before is). Its path is updated, so the type is worked out from its current name. `GS_OPEN_BY_ID` with `GS_OPEN_WRITE`: only a file that's there (`GS_ERR_NOT_FOUND` otherwise; an id can't make one). Changed: `syscall.c`, `gs_api.h` (in `build/index-bit4/bit4.patch`).

Tested in QEMU (`s6.py`, `qemu-4c.log`; each save started, then changed from a second shell before it finished): by path, moved: saved in its new folder, nothing at the old place; deleted: Not found, not made again; locked: Locked, old file kept; moved into a folder then made unreadable: Not allowed; claimed by another program: In use; by id, moved and renamed: saved at the new name; by id, deleted: Not found; by id, the system's Read Me: refused at the open; a new file by path: saved. `mkvol index` clean.

Decided for 4d (7 Dec 2026, Paul's own answer): **ids in the CLI through a flag on `cat`, `-i`** ("i for file Id"), which goes with the others: `cat -i`, `cat -vi`, `cat -iv`. Nothing else in the CLI takes or shows an id; programs use them behind the scenes.

**4d, `cat -i`, done (7 Dec 2026), merged 7 Dec 01:45.** `catalog.c`: option letters now go together in any order (`-vi`, `-iva`, `-va`); an argument with any other letter is still a folder name, as before (`cat -x`: "-x: Not found"). `cat -i`: the id as a grey column after the type. `cat -vi`: a `cat -v` row is already 80 columns, so the id goes on a grey line of its own under each row, lined up with the name. Its `help` line now ends "-i for file ids". Without `-i`, the output is byte for byte the same as before, colour and icon codes included (8 listings compared in QEMU against the old `cat`, built alongside as `catold`: `s8.py`). Screenshot on GS/OS's own screen: `build/index-bit4/cat-ids.png`. Known, older than this: on an 80-column screen, `cat -v`'s "locked" tag wraps to the next line.

**Bit 4 merged (7 Dec 2026, 01:45), not committed.** Merged against a fresh copy of Paul's folder (after commit 832249e, which already held 4a): the jumplinks session's changes to `catalog.c` (a link's target after its row) and `syscall.c` (`GS_CALL_REAL_PATH`) merged by hand; `cat -i` keeps a link's target after the id. Patch as merged: `build/index-bit4/merge.patch`. The merged tree, built, passed every QEMU script again (`s3`, `s5`, `s6`, `s8`, each `mkvol index` clean; `cat` without `-i` byte for byte the same as the folder's own); the 27 Toolbox text runs byte for byte the same, no checker errors. `idtest` and the Mac tests stay in `build/index-bit4/`.

Decided (7 Dec 2026, Paul, A): **a JumpLink opened by its id opens what it points to**, as its path does, so no app has to know about links. Chosen over opening the link itself (its target path as text), which every app would have had to spot and follow. **Built and merged (7 Dec 2026, 01:55), not committed:** in `sys_open`, an id that turns out to be a JumpLink's (R on the link checked, as `expand_links` does) becomes an ordinary open of the path it holds, links inside it followed by `expand_links`; everything after (the checks, `gs_info_open`, saving) is the path's. Only `syscall.c` (`build/index-bit4/jumplink.patch`). Tested in QEMU (`j1.py`, `qemu-jumplink.log`): a link's id reads the real file and says it's opened the real file's path; a link to a folder lists it; a save by the link's id goes into the real file; bob's link to alice's file in her private home, Not allowed by id and by path; the file deleted, Not found by id and by path. The earlier scripts (`s3`, `s6`) the same as before; `mkvol index` clean. **Note for the JumpLinks session:** opening by id (`GS_OPEN_BY_ID`, `gs_open_id`) follows JumpLinks through your `expand_links`; if links change how they store their target, that open (`sys_open`, "A JumpLink's id") reads it the same way `expand_links` does.

**Paul's rule (7 Dec 2026): no app is a special case.** GS Edit, Scout and every other app use the same calls, through libgs and the Toolbox, in the same way. Nothing is built for one app alone.

**Bit 4a done (7 Dec 2026): `gsfs_find_id`.** Up from the id through the index to the root, noting each folder id and slot; then back down from the root, reading each entry at its slot and checking it has the id the index promised (and that each one above is a folder). Each folder above is shown to the caller's check, root first, as a path walk would; its answer only counts once the item itself is confirmed. Gives the node (the same as `gsfs_lookup`'s) and, if asked, the path. A wrong index (a wrong id at a slot, an empty slot, past a folder's end, a folder above with no record, a loop, more than `GSFS_IX_DEPTH` deep, not ending at the root) is rebuilt and the search tried once more; read only (the boot loader), it's `GSFS_ERR_BAD_VOLUME`. An id the index doesn't have is `GSFS_ERR_NOT_FOUND` (the index is trusted for that: checking would mean walking every folder). `mkvol id <image> <path>` prints an item's id, `mkvol find <image> <id>` its path. Changed: `gsfs.c`, `gsfs.h`, `mkvol.c`.

Tested: `build/index-bit4/findid_test.c` (under the address checker, a disk in memory): random adds, moves (folders too) and deletes, then every item found by id, its path, node and the folders shown checked against the walk and `gsfs_lookup`; up to 1,719 items, 22 folders deep, 5 seeds; a check refusing one folder refuses exactly the items under it; a made-up id, a path too long; the index broken 9 ways (each found right, after a rebuild); read only: refused; mounted again: the same. Two broken copies of `gsfs_find_id` (no id check; no rebuild) fail it. On a disk the Makefile made: the root, folders, a package and a file each found by their id; `mkvol index` clean.

### Bit 5, removing a person (7 Dec 2026)

Paul's rules are in "Removing a person: decisions" above. In four parts: 5a, finding everything one person owns (the index's owner records, checked against the folders); 5b, logging a person out at once; 5c, `user remove` doing the whole job (deleting what they own, insides first; run lists; asking the admin about locked or claimed items; what stays goes to the admin; the account last); 5d, docs, merging, the Toolbox checks.

Decided (7 Dec 2026): **the work happens in `user remove`, a program** (A), with small kernel calls (list what someone owns, delete, change owner, stop programs), so it can ask the admin as it goes and the kernel stays small; a System Settings page can reuse the same libgs code later. Chosen over one kernel call that removes a person (can't be left half done, but can't ask about locked or claimed items, and holds a lot of rules).

Decided (7 Dec 2026): **a person's things are opened like a folder** (A): `GS_OPEN_OWNED` (0x400) with `GS_OPEN_READ`, the person's id where the path goes, read with `GS_CALL_READ_FOLDER`. An admin with admin on, or the person themselves. No new call number. Chosen over a call of its own filling a list of ids.

**5a done (7 Dec 2026), not merged.** GSFS (in Paul's folder, as with 4a: `gsfs.c`, `gsfs.h`, `mkvol.c`): `gsfs_held_next(fs, kind, who, cursor, first, &node)` goes through the index's owner (or group) records in id order, each checked against the folders with `gsfs_find_id`; a record for an item that isn't there or isn't theirs means a rebuild, and the walk carries on from the same place. Safe to delete or change each item before asking for the next. `mkvol owned <image> <id or system>` and `mkvol grouped <image> <id or group>` list the paths. Kernel and libgs (`build/index-bit5/bit5.patch`, made in a copy): `FD_OWNED` open files (`process.h`), `open_owned` and the read in `sys_read_folder` (`syscall.c`), `gs_open_owned(&id)` (`gs.h`, `gs.c`). Found on the way: `user remove` needs each item's own path to delete it, but a JumpLink's id opens what it points to; so on an owned listing, `gs_info_open` gives **the item just read**, itself, even a JumpLink, and its path (no new flag).

Tested: `build/index-bit5/held_test.c` (under the address checker, a disk in memory): 4 seeds, 6 people, about 2,400 items with random owners and groups; each person's list (owner and group) exactly the folders' own; one person's things gone through while deleting their files and giving their folders away: then they own nothing; owner records broken two ways: rebuilt, still exact; read only: refused. A copy without the "is it theirs" check fails it. On a disk the Makefile made: bob 9, alice 11, the system 228, the disk's 248. 5b folded into 5c (7 Dec 2026): only one person is logged in at a time (one session, on the screen and serial), so the person being removed can't be; the only things still running as them can be "run as owner" programs they own, started by someone else. `user remove` stops those with the calls that exist (the task list, stop). No kernel change; a second session (a network login) would grow it here.

Decided (7 Dec 2026): **someone else's things inside the person's folders: the folder stays, given to the admin** (A), with the other person's things untouched inside; the admin is told which folders were kept and why. Chosen over moving the other things out into the admin's home (they'd move without their owner knowing) and over deleting them (not the removed person's to lose).

Decided (7 Dec 2026): **locked or claimed items: one question each, with an "all" choice** (A). Locked: "*Notes* is locked. Unlock and delete it, or keep it (it becomes yours)?": Delete, Keep, Delete all locked, Keep all locked. Claimed (never forced): "*Notes* is in use by GS Edit. Try again, or keep it (it becomes yours)?": Try again, Keep. Chosen over keeping them all without asking (a list at the end; a locked file then needs a second step) and over one question up front (something can be claimed after it was asked).

Decided (7 Dec 2026): **before it starts, a summary, then the person's name typed to go ahead** (A): "bob owns 19 items (1 KB), and is on 1 run list. ... Type bob to go ahead:". Anything else: "Nothing changed." Chosen over a plain yes or no (answered by habit) and over no check (one typo in a name costs someone everything).

**5c built (7 Dec 2026), not merged, one question open.** libgs `removal.h` and `removal.c` (for `user remove` now, System Settings later): `gs_removal_survey` (who, their items and size, the run lists naming them: every APP package on the drive, 10 folders deep) and `gs_removal_run`: stops anything running as them; takes them off each run list (while their name still means them); deletes what they own a pass at a time (a folder goes once what's in it has); locked and claimed items through the program's questions (`struct gs_removal_ui`); anything kept becomes the admin's, keeping its group; then folders still holding someone else's things; the account last. `user remove` (`user.c`) asks the questions and reports. Kernel: `gs_task_info.runs_as` (who a task acts as; for a "run as owner" program, its owner), so those can be found and stopped (`gs_api.h`, `syscall.c`). Patch: `build/index-bit5/bit5.patch` (with 5a's kernel part).

Tested in QEMU (`r1.py`, `r2.py`, `qemu-5c.log`): bob with 19 things: nested folders, a JumpLink, two locked files, a file outside his home (in a Common folder anyone may add to), a folder holding alice's file, a file claimed by `claimtest` in another shell, and a place on Solitaire's run list. A wrong name typed: nothing changed. Then: locked1 deleted (d), locked2 kept (k); the claimed one: try again (still in use), then kept; his file in Common deleted; `Shared` (with alice's file), `Documents` and his home kept, now alice's; off Solitaire's run list; 14 deleted, 5 kept. Then bob owns nothing (`mkvol owned`), the index clean, `user list` only alice. Not tested: stopping a "run as owner" program running as him. Known (the run-list rules, not new): taking the last person off a run list leaves it "owner and owner group only".

**Found:** a kept home keeps its name, `Users/bob`; a new person called bob then gets it as their home, owned by the admin and closed to them.

Decided (7 Dec 2026): **a kept home is renamed when its person is removed** (A), to "bob (removed 7 Dec 2026)" (then " 2", " 3"... if that's taken), so a new bob gets a fresh home and the admin can see where the kept things came from. **And a safety net:** `user add` refuses a name whose home folder is already there ("/Main Drive/Users/bob is in the way (it's alice's): move or rename it first"), before the account is saved; `account_make_home` (`accounts.c`) never takes over a folder someone else owns (`GS_ERR_EXISTS`), for every caller. Chosen over the safety net alone (the admin tidies by hand) and over giving the new person "bob 2" as a home.

**5c done (7 Dec 2026), not merged.** Tested in QEMU: the full removal again (`r1.py`): the same as above, and the kept home renamed "bob (removed 7 Dec 2026)"; then a new bob (`r2.py`, `r5.py`) gets a fresh home, logs in and works in it. On a disk with the old `Users/bob` left from before: `user add bob` refused, nothing added. A "run as owner" program bob owns (a copy of `claimtest`, set up with `mkvol`), started by alice in another shell and holding his note: stopped by the removal ("1 program stopped"), the note then deleted without a question (`r6.py`). Each time `mkvol owned` gives 0 for bob and `mkvol index` is clean. On a fresh copy of Paul's folder with the patch applied (it applies cleanly): the full removal again, the same; the 27 Toolbox text runs byte for byte the same, no checker errors (the test stand-ins needed `tbg_context_menu`, new from another session; added in a scratch copy only, `build/test-tools/host/gstub.c` not changed). Patch: `build/index-bit5/bit5.patch` (`gs_api.h`, `syscall.c`, `process.h`, `user.c`, `gs.h`, `gs.c`, `accounts.c`, new `removal.h`, `removal.c`). **Merged 7 Dec 2026 (~03:00), not committed**: the patch applied unchanged (none of its files had changed); the whole folder then built in a fresh copy and the full removal passed again (`mkvol owned` 0, index clean). README and design-notes updated.

In QEMU (`o1.py`, `qemu-5a.log`): bob lists his 10 things (his JumpLink as itself); bob can't list alice's; alice (admin off) "Not allowed (try addo)"; with `addo`, bob's 10. `mkvol index` clean.

## Scout at Desktop login

Login starts Scout as the signed-in person via the existing `open` launcher. The window server accepts one frameless desktop layer for that person, composites it below ordinary windows and routes exposed clicks to it. Scout uses Toolbox icon grids for Apps, Home, Common, personal Desktop entries and the startup drive. Its browser opens above those icons. See [scout-spec.md](scout-spec.md).

## Drag and drop: decisions (6 Dec 2026)

Needed first for Scout: dragging icons onto the Bin. Scout already has Move to Bin and Put Back in its File menu.

- **Question 58: the window server carries a drag** (Paul's choice A). The program hands over a picture and what's being dragged; the window server draws the picture above every window, following the pointer, and tells the window it's let go over what was dropped there. Works between any programs later (a file dropped on GS Edit), and needs no kernel change. Chosen over Scout drawing it alone (the picture hides behind other windows; no other program gets drops) and over building it in the Toolbox first (built twice).
- **Question 59: a drag holds files only, for now** (Paul's choice A). A list of files and folders, each with its path and file id. Covers the Bin, moving between folders and dropping a file on an app; the format leaves room for other kinds later. Chosen over files and text (more now, nothing needs it) and over any data typed by MIME (most code).
- **Question 60: the drag shows the icons, faded, with their names** (Paul's choice A), and a count when there are several. Roughly macOS; the icons are already drawn. Chosen over dotted outlines (IIgs and classic Mac; cheap but hard to see) and over one icon with a count (can't see which files).
- **Question 61: the target lights up** (Paul's choice A). While dragging, the window under the pointer is told where the pointer is; the program lights the folder or Bin underneath and says whether it would take the drop. If not, the pointer shows a "no" sign. As on macOS and the IIgs Finder. Chosen over no sign until the drop and over the window server outlining whole windows (can't tell the Bin from the rest of the desktop).
- **Question 62: the drive decides move or copy** (Paul's choice A). The same drive moves; another drive copies; the system key held flips it, and the pointer shows a + when it will copy. The Bin always moves. As on macOS and the IIgs Finder. Chosen over always moving (a drop on a USB stick takes the files off your drive) and over asking Move or Copy at every drop.

**How it works (plan; small calls, Paul to change any):**

- **Starting:** a press on an item that moves 4 points before letting go starts a drag. The program (through the Toolbox) posts `WINDOWSERVER_DRAG` naming its window and a share holding the picture (already faded, drawn by the program with Ink) and the list of files. Only while that press is still held; otherwise refused.
- **While dragging:** the window server draws the picture above every window, following the pointer. The window under the pointer gets `WS_DRAG_OVER` (where, and the keys held) as the pointer moves, and `WS_DRAG_LEFT` when the pointer leaves it. It answers with `WINDOWSERVER_DRAG_ANSWER`: no, move or copy, which sets the pointer's sign. Until it answers, the answer is no.
- **Letting go:** over a window that said move or copy, it gets `WS_DROP` and the share, given read-only. The program that started the drag gets `WS_DRAG_DONE` (dropped, or not). Esc, or letting go where nobody takes it, ends the drag with nothing moved, and the picture slides back.
- **Who does the work:** the program the files are dropped on does the move or copy itself, with its own rights. The window server never touches files. The Bin is on Scout's desktop layer, so dropping on it goes from Scout to Scout through the window server.
- **No kernel change:** messages, plus the shares that already exist.

**Built in three bits, each hand-tested:**

1. The window server: the picture, over, left, the answer and the pointer signs, drop, done and Esc. Tested with `windowtest` (drag a box from one window into another).
2. The Toolbox: picking several items in lists and icon grids (Paul's ask, 6 Dec 2026: highlight several and drag them together; how you pick them to be asked before this bit), `tb_start_drag`, `TB_EVENT_DRAG_OVER` and `TB_EVENT_DROP`, `tb_drag_answer`; lists and icon grids start a drag by themselves and light the row under the pointer.
3. Scout: drag to the Bin, into folders, windows and the desktop; the move and copy rules; the Bin lights up.

### Drag and drop, bit 1 built (6 Dec 2026): the window server carries a drag

Committed (6 Dec 2026). Changed: `windowserver.h`, `userland/system/windowserver.c`, libgs `userland/lib/windowserver.c`, `windowtest.c`. No kernel change.

- **The protocol** (`windowserver.h`, "Drag and drop"): `WINDOWSERVER_DRAG` (23) and `WINDOWSERVER_DRAG_ANSWER` (24); events `WS_DRAG_OVER` (13), `WS_DRAG_LEFT` (14), `WS_DROP` (15) and `WS_DRAG_DONE` (16); answers `WS_DRAG_NO`, `_MOVE`, `_COPY`. The share holds a head, the items (a file id and where its path is), the paths, then the picture (at most 1024 by 1024 dots, premultiplied, drawn already faded by the program). The list's room is fixed at 256 KB.
- **libgs:** `gs_drag_new`, `gs_drag_picture`, `gs_drag_add_file`, `gs_drag_free`, `gs_window_drag`, `gs_window_drag_answer`; for drops `gs_drop_open`, `gs_drop_file`, `gs_drop_close` (which checks the list again).
- **The window server:** a drag is taken only from the window whose press is still held, and one at a time. A share it's given is always opened and dropped, so a refused one isn't kept for ever. The picture is drawn over everything, the menu bar included. On a drop it copies the list (not the picture) into a share of its own and gives it to the target, since only a share's maker may give it. The starter gets `WS_DRAG_DONE`, then its `WS_BUTTON_UP`. Esc ends a drag; other keys are held back while one is on. A change in the keys held (the system key) asks the window under it again. Nobody took it: the picture slides back in 200 ms. A window closing mid-drag is handled either way round.
- **The pointer's signs:** a red badge with a bar (no) or a green one with a + (copy), below the arrow's right; plain for move.
- **A press on the desktop layer is now held** like one in a window (`captured`), so it gets moves and the button's letting go, and Scout can start drags from desktop icons in bit 3. The Toolbox ignores both for now.
- **`windowtest`:** each window has a chip (top right). Press it and move 4 points to drag it, as a pretend file. Windows 1 and 3 take it (a move, or a copy with the system key held) and light up while it's over them; Window 2 says no. Each shows what was dropped on it and how its own last drag ended.

Tested in QEMU on the Mac (hvf, a test disk, 2560 by 1440): chip 3 dragged over Window 1 (lit, the faded chip above it), let go: Window 1 "dropped (move, 1 item): /Pretend/Window 3 chip", Window 3 "my last drag: moved"; over Window 2: not lit, let go, the chip slid back, "nobody took it"; over the empty desktop, the same; Esc over Window 1: unlit, "nobody took it"; the system key held over Window 1: "dropped (copy...)", "copied". A double-click on Main Drive still opened Scout. Not seen: the pointer's signs (QEMU's screendump doesn't show the pointer), for Paul to check by hand.

Known: after Esc the press is still held, so the window it started in gets moves again until it's let go. The Toolbox starts only one drag a press (bit 2).

### Drag and drop, bit 2 built (6 Dec 2026): the Toolbox

Picking several: **Shift-click and the system key and a click** (Paul's answer, 6 Dec 2026: "just like in macOS, Linux and Windows"; Ctrl-Option where there's no system key). No box dragged on empty space for now.

Not yet hand-tested by Paul. The code went in with Paul's commit `18fb106`. Changed: `toolbox.h`, `tb_private.h`, `controls.c`, `window.c`, `event.c`, `graphics.c`, `graphics_draw.c`; one rule in `windowserver.c`; new `userland/apps/dragtest.c` (Apps/Drag Test, temporary) and its two `Makefile` lines. No kernel change.

- **Picking several** (`tb_list_pick_several`, `tb_list_picked`, `tb_list_pick`, `tb_list_picked_count`): a click picks one row; Shift-click picks the range from the last row clicked; the system key and a click picks or unpicks one; both keys add the range. Each gives `TB_EVENT_SELECT`. `tb_set_value` and the arrows pick just that row. A plain press on one of several picked keeps them all until it's let go (so they can be dragged); let go without moving, just that row is picked. A double-click on one of several keeps them all picked. Fewer rows (`tb_list_set_count`) picks just the value's row again. `tb_list_picked` works on every list: without several, it's the value's row. Text has no mouse, so it's unchanged.
- **Starting a drag** (`tb_list_drags`, `TB_EVENT_DRAG_START`, `tb_start_drag`): a press on a picked row or tile that moves 4 points gives `TB_EVENT_DRAG_START`, once a press. The program answers with `tb_start_drag(list, count, paths, ids)`. The Toolbox draws the picture: the picked rows or tiles that show, where they are in the window, in the picked look, faded to 70%, and a red count at the top right of the first one when there are several. It's kept to cells and to the 1024-dot limit around the pointer.
- **Taking a drop** (`TB_EVENT_DRAG_OVER`, `tb_drag_answer`, `TB_EVENT_DROP`): any window. The program is asked again only when the list row under the pointer (or the system key, `flip`) changes; the Toolbox first sets the window server's answer back to no, so a program that doesn't answer says no. `tb_drag_answer(how, row)` gives move, copy or no, and the row to light (a folder), or -1 to light none (the drop goes to the window). The lit row: a grey round rectangle with a blue ring (behind the icon in a grid). `TB_EVENT_DROP` has `how`, the list and row, and `tb_drag_count` and `tb_drag_file` give the files until the next event.
- **While dragging over its own windows** a program can already see the files (`tb_drag_count` during `TB_EVENT_DRAG_OVER`), so Scout can decide move or copy by drive. A drag from another program shows 0 files until the drop: the window server doesn't share the list before then.
- **`TB_EVENT_DRAG_DONE`** to the program that started it: `how` no, move or copy, and the list it came from.
- **The window server now holds a raising click** (`captured`) like any other press, so a drag can start from a window in the back, as on macOS. Only the Toolbox and `windowtest` read `WS_BUTTON_UP` and `WS_MOVED`, and both are fine with it.
- **`dragtest`** (Apps/Drag Test): Left, an icon grid on "drive A", and Right, a list on "drive B", of pretend files. Another drive copies; the same drive moves; the system key flips it. A folder lights up and takes the drop; back where they came from says no. Each window's info bar says what happened. Nothing on the disk changes. Removed after bit 3 (Paul, 6 Dec 2026): Scout does the same for real.

The 27 Toolbox text checks (`build/test-tools/host`, now with stubs for the new graphics calls) give the same bytes as before the change, with no checker errors.

Tested in QEMU (hvf, a test disk, 2560 by 1440): click, Shift-click and system-key-click picked 4 rows of the list; dragged into the grid: faded rows and a count of 4, "4 copied here", "my last drag: copied". In the grid, Shift-click then a drag onto Left folder: the folder lit, "moved away", the three gone. A plain click on one of 4 picked: 1 picked. Back onto its own window: "nobody took it". The system key held over the grid: "1 moved here". A tile dragged from the window in the back onto Right folder's row: the row lit, "1 copied into Right folder". Esc mid-drag: "nobody took it", the rows still picked. Scout still opens Main Drive and folders with a double-click. Not seen: the pointer's signs (as in bit 1).

### Drag and drop, bit 3 built (6 Dec 2026): Scout

Paul's answers (6 Dec 2026):

- **A name already there:** an alert, "Replace it?", with Replace and Stop (Stop the default). Stop ends the rest of the drop.
- **The system key, dropped back in their own folder:** a copy named "name copy", then "name copy 2", as on macOS.
- **The drive and the Apps, Home, Common and Documents icons stay put:** they can't be dragged, but take drops (into that folder). So Home can't go to the Bin.

Changed: `userland/apps/scout.c` only. No Toolbox or kernel change.

- **Dragged:** the browser's rows (Local Host and network files too, since bit 5) and the desktop's own items, with picking several on. Picked fixed icons are unpicked when a drag starts.
- **Taking drops:** a folder row (not an APP), the window's background (its folder; not in the Apps, Local Host or network views; Network and Local Host on the desktop take no drops), the desktop's background (the Desktop folder, made if missing), a desktop folder, the fixed icons, the drive (the top of the drive) and the Bin. The Bin's own window counts as the Bin.
- **Move or copy** (question 62): the same drive (a path's first part) moves, another copies, the system key flips it; the Bin always moves. No: a folder into itself or inside itself, a move into the folder it's already in, the Bin's own items into the Bin.
- **The Bin** uses Move to Bin's code (now `path_to_bin`), so Put Back works. Dragged out of the Bin, an item's Put Back note is deleted.
- **Copy** is Scout's own: both forks, and whole folders with everything in them (hidden items stay hidden; an APP folder stays one). Replace deletes the old one first, a folder with everything in it; not if the dropped item is inside it.
- **After a drop** Scout reads its browser and desktop again; also on `TB_EVENT_DRAG_DONE` when another program moved or copied Scout's files.

Tested in QEMU (hvf, a test disk, 2560 by 1440): a folder row dragged onto the Desktop row moved there; a row dragged to the Bin (lit while over it) moved, the Bin showed full, and Put Back put it back; two desktop files, picked with the system key and a click, dragged into a desktop folder (lit, a count of 2) moved; with the system key, a folder dropped on the desktop made "box copy" with its three files; a clash in Documents gave the alert, and Replace replaced it; Home dragged to the Bin and a folder dropped back on the desktop did nothing; an item dragged from the Bin's window to the desktop moved, its Put Back note gone. Not seen: the pointer's signs. Not tested: another drive (there's only one).

### Drag and drop, bit 4 built (6 Dec 2026): dropping files on apps

Paul's answers (6 Dec 2026):

- **Built before one GUI copy per person** (step 5, bit 5, not built yet): a drop on an app in Scout starts a new copy with the files, as `open APP FILES` does. Bit 5 will hand them to the running copy instead.
- **Which files an app opens:** an `opens` line in its package.info, GS/OS types: `opens = TXT, BAS`. Set in the Makefile with `mkvol setting`. Only GS Edit has one so far (its text types). Chosen over any file to any app and over MIME types.
- **No light, no sign** over an app that can't open the files: the "no" sign, as macOS.
- **Several files:** the app lights only if it opens every one; then all open in one copy.
- **A new answer, open** (`TB_DRAG_OPEN`, `WS_DRAG_OPEN`): the plain pointer, never a +; the system key doesn't flip it; nothing moves. Chosen over reusing move.

Changed: `windowserver.h`, `system/windowserver.c` (accepts the answer; plain pointer), `lib/windowserver.c` (`gs_drop.how`), `toolbox.h`, `toolbox/graphics.c`, `toolbox/window.c`, `apps/scout.c`, `apps/gsedit.c`, `Makefile`. No kernel change. The 27 text checks are the same byte for byte.

- **Scout:** an app row or desktop app icon takes a drop (`DROP_APP`) if its package.info lists every file's type (folders never). Another program's drag shows no files until the drop, so it lights then and is asked again at the drop. The drop starts the app with the paths (`gs_spawn_on_desktop`). `TB_EVENT_DRAG_DONE` with open doesn't reread the folders.
- **GS Edit:** its windows answer open to any drag (the files aren't known until the drop) and open each dropped file as File > Open would; a folder or a file that isn't text says so.
- **Not yet:** double-clicking a document in Scout still says "Opening documents will come in a later step" (it needs a way to pick the app for a type). *Done 7 Dec 2026: stage 7, bit 1.*

Tested in QEMU (hvf, a test disk): note.txt dragged from the desktop over GS Edit's row in Apps lit it, GS BASIC's didn't; dropped, GS Edit opened note.txt and the file stayed on the desktop. data.json dropped on GS Edit's window opened in a second window. pic.png over GS Edit's row didn't light, and dropping did nothing. Paul to check the pointer's signs by hand.

### Drag and drop, bit 5 built (8 Dec 2026): network and Local Host windows

Files can be dragged out of network and Local Host windows into GS/OS, and from GS/OS into network folders. Always a copy; files only for now. The details and Paul's answers are in docs/network-spec.md, "Drag and drop". Changed: `apps/scout.c`, `smb2port/gs_smb.c`. No kernel, window server or Toolbox change; the 27 text checks are the same byte for byte.

## GS/Term in windows (piece 4, step 7): decisions (6 Dec 2026)

- **Question 63: step 7 now, Paste later** (Paul's choice A). Built ahead of step 5's bits 2 to 5 and step 6. Edit's Paste is there, greyed, until the Scrap program exists. Chosen over building the Scrap first and over keeping the planned order.
- **Question 64: no GS/Term window at Desktop login** (Paul's answer). CLI mode is exactly as before (GS/Term on the whole screen). In Desktop mode you open GS Term from Apps when you want a shell. This replaces step 7's "Desktop mode opens one at login".
- **Question 65: the Apps item is `System/Utilities/GS Term`** (Paul's choice A), with Scout, Defrag and System Settings; it shows in Scout's Apps view. A name can't hold "/", so it's "GS Term".

### Built (6 Dec 2026); accepted by Paul (7 Dec 2026), with step 6

Changed: `kernel/core/console.c`, `common/include/gs_api.h`, libgs `gs.c`, `gs.h`, `keyboard.c`, `keyboard.h`, `userland/system/gsterm.c`, `login.c`, `windowserver.c` (one rule), the `Makefile` (the GS Term app), and new `userland/apps/terminal.c`. No new kernel call.

- **The kernel** (`console.c`, "Windows"): a shell console can have a window of its own. The three GS/Term calls take a console in the second argument's top half: `GS_CONSOLE_SET_SIZE` gives it its own size (and makes the caller its window), `GS_CONSOLE_MIRROR` reads everything printed on it, in front or not (a 32 KB copy each, starting with its record, started again from the record if it fills up), and `GS_CONSOLE_TYPE` types into it. Nothing on a windowed console waits for the front. A new size sends a full-screen program `GS_KEY_REDRAW`. libgs: `gs_console_window`, `gs_console_window_read`, `gs_console_type_into`.
- **One GS/Term per window** (`gsterm --window N`, run as the system by login). Its terminal code is unchanged; it draws into a picture of its own and copies what changed into the window's free picture. Letters in the Toolbox's cell, 8 by 16 points, 4 points of padding; opens at 80 by 24. Resizing goes by whole cells and keeps the text; GS Edit and GS BASIC inside lay themselves out again.
- **Keys** typed into the window go to its shell (libgs `gs_key_terminal`: the same codes the window server types in CLI mode). Ctrl-N does nothing in a window (one window per shell). Ctrl-E opens another shell, in a window.
- **Menus:** Shell (New Shell, Close Shell), Edit (Paste, greyed; *on from step 6, see "GS/Term as the person, and its Paste"*). Shortcuts: system key (Ctrl-Option on the Mac) and N, W, and M to zoom.
- **Closing:** the close box, Close Shell, or `exit` closes the window and its shell. `logout` in a window ends the session.
- **GS Term app** (`terminal.c`, alias `term`): asks login for another shell, as `newshell` does; login opens it in a window on the desktop (in CLI mode, an ordinary new shell).
- **Window server:** a second copy of the same program cascades instead of landing on the first one's remembered place (`name_has_window`).

Tested in QEMU (hvf, 2560 by 1440, fresh test disks): GS Term from Scout's Apps and `term` on the serial shell each open a window; typing, `catalog` with icons, `help`; resizing bigger and smaller, with GS Edit inside following; Ctrl-Option-N opens a second, cascaded window; GS BASIC counting in a back window keeps going and shows when it's uncovered; the close box and `exit` close windows and shells. CLI mode: full screen as before, Ctrl-E, GS Edit, Ctrl-N with the record played back.

Known: the window's inside is GS/Term's #1C1C24, the same as the desktop, so where it meets the desktop it has no edge. Each window plays its own GS BASIC sound (no "front only" yet). The GS Term app uses the default app icon. The window server's own copy of the key codes (`terminal_bytes`) could now use libgs's.

## Reopening windows (6 Dec 2026)

Paul's design: the Toolbox does it all, always up to date, so logout, shutdown, restart and the kernel don't need to do anything. Programs don't have to do anything either, beyond saying which file a window shows.

- **The list:** `Home/Settings/Reopen.ini`. Each running desktop Toolbox program has its own lines under a random tag: `Program <tag> = how it was started`, then `Program <tag> file <n> = ...` for each window shown that has a file, in the order made. Login adds `GS Term windows = <n>`.
- **Kept up to date by the Toolbox** (`userland/toolbox/reopen.c`): written when the program starts, and again whenever a window is shown, hidden, disposed or given a file, only if the list changed. Quitting (the person's Quit, or closing the last window) takes the lines out. Once the system asks it to quit, its lines are held as they are (Cancel lets them change again), so they stay for the next login. A crash or a pulled plug leaves them too.
- **`tb_window_file(w, path)`** (Paul's yes, 6 Dec 2026): the call already planned for step 5's file claims, built now for reopening; the step 5 session adds the claim to it. A window that shows no file may give a `--` word its program understands (Scout's Apps view: `--apps`). Claims should skip folders and `--` words.
- **Programs:** GS/Edit gives each document's path (on opening and Save As). Scout gives each folder window's folder, and `--apps` for the Apps view. Mac-folder windows aren't reopened. Scout opens the folders it's given when it starts.
- **GS/Term** isn't a Toolbox program, so login keeps the number of GS/Term windows in the list as they open and close, and opens that many new shells next time.
- **Login, at a desktop login:** reads the list, starts a fresh empty one owned by the person, starts Scout with its folders (`open Scout --desktop FOLDERS`), opens every other program as `open` would, then the GS/Term windows. In CLI mode the list is left for the next desktop login.
- **No new kernel calls.** The start-up code keeps `argc` and `argv` in `gs_argc` and `gs_argv`; libgs settings gained `gs_settings_name_at`.
- **Tested in QEMU** (a test disk): GS/Edit with a file, a GS/Term window, Scout's Main Drive and Apps windows, then QEMU quit outright: all four came back. Closing GS/Edit and a Scout window took them out of the list (GS/Edit ended, its memory freed). The Apps view came back as the Apps view.
- Known: windows come back in a different order front to back. A program stopped from the task menu comes back next time, like a crash.

## Scroll bars (7 Dec 2026)

Brought forward from piece 5 (Paul, 7 Dec 2026: "I am finding it limiting without them"), ahead of step 5 bit 5. The design was only "a slim pill over the content, no arrows" (design-notes, "Windows"). In three bits: 1, the wheel scrolls; 2, the pill shows where you are; 3, dragging the pill and clicking above or below it. Sideways later. Graphics only: text mode stays byte for byte the same.

- **Question 1: the Toolbox draws a pill on every list and text area that scrolls** (A), over the content. Every scrolling area gets one, dialogs too (the Open dialog has two lists), with no new messages to the window server. **This replaces the earlier plan** (Stage 6, "To ask in piece 4") of scroll bars as part of the frame, drawn by the window server. Chosen over one per window in the frame (a dialog's second list gets none; the program keeps telling the server where it's scrolled) and over both (two lots of code drawing the same thing).
- **Question 2: the wheel scrolls what's under the pointer, at the back too** (A), without bringing the window forward, as macOS does. Chosen over only the front window and over the window coming forward first.
- Settled without asking: 3 rows a wheel click (a row of icons at a time in Scout's icon view); the wheel does nothing over things that don't scroll.

### Scroll bars, bit 1 built (7 Dec 2026): the wheel scrolls

Paul accepted the scroll bars (7 Dec 2026, "perfect"). Changed: the window server (`windowserver.c`, `windowserver.h`) and the Toolbox (`graphics.c`, `event.c`, `window.c`, `controls.c`, `textedit.c`, `tb_private.h`). Patch, scripts and screenshots in `build/scroll-bit1/`.

- **The window server** (`desktop_wheel`): the wheel turning over a window's inside sends `WS_WHEEL` to that window (x, y where; `chars[0]` clicks across, `chars[1]` down), front or back, the desktop layer too. Not to a program's windows while it has a dialog up; the dialog itself gets it. It used to drop the wheel ("scrolling comes with scroll bars").
- **The Toolbox:** `WS_WHEEL` becomes `TBX_WHEEL`; the main loop and every dialog and alert loop (`tbe_modal_wait`) hand it to `tbw_wheel`, which finds the list or text area under the pointer: `tbc_list_wheel` or `tbt_wheel`. Programs see nothing: no new event.
- **Scrolled by hand stays put.** Lists used to scroll back to the highlight, and text areas to the cursor, at every paint. Now, once scrolled by the wheel, the view stays until the highlight or cursor moves, or the text changes (then it shows them, as before). A text area stops at the last row at the bottom; a list at its last item.

Tested in QEMU (1280 by 800, a Desktop-mode test disk; `build/scroll-bit1/`, `desk.py` drives it: serial for commands, VNC for the pointer and wheel): GS Edit with System/File Types (166 lines) scrolled down and up, and to the end, the last line at the bottom (`w1-down5.png`, `w3-bottom.png`); scrolled away from the cursor, a Down key brought it back (`x0`, `x1`); Scout's list of System/Commands down 3 rows and to the end, the highlight left out of sight (`x2`, `x3`); GS Edit at the back, under Scout, scrolled while Scout stayed in front (`x4`); the Open dialog's list of System scrolled to its end (`z1-system-down3.png`). Text unchanged: the 27 Toolbox text runs byte for byte the same, no checker errors. Merged into Paul's folder (none of the eight files had changed since the copy); it builds cleanly.

Known (bit 1): GS/Term windows don't scroll with the wheel (GS/Term isn't a Toolbox program; its scrollback is its own). A window with a painter of its own (a game) gets nothing from the wheel yet.

### Scroll bars, bit 2 built (7 Dec 2026): the pill

Paul accepted the scroll bars (7 Dec 2026, "perfect"). Changed: the Toolbox only (`controls.c`, `textedit.c`, `event.c`, `graphics_draw.c`, `text_draw.c`, `tb_private.h`). Patch, scripts and screenshots in `build/scroll-bit2/`.

Decided (7 Dec 2026, Paul):

- **Question 3: the pill shows while scrolling, then fades** (B), as macOS does by default. Chosen over always showing whenever there's more (simplest, always a hint) and over showing while the pointer is over the area.
- **Question 4: it also flashes when a list or text first appears, and whenever the view moves, by keys as well as the wheel** (A): opening a window, a new folder, Down past the bottom, Page Down. Chosen over the wheel only and over no flash on opening.
- Settled without asking (Paul may change them): it stays 1 second after the last move, then fades over 0.3 seconds; 6 points wide, round ended, 2 points in from the right edge, never shorter than 20 points; light grey (#c8c8d4) at about 60%.

How it works:

- **When:** each list and text area remembers what it last showed (its top row, and its content and size: a list's count, a text area's rows and width) and when that changed (`tbc_pill_alpha`, `controls.c`). For a second after a change, or after it's first painted or given new text (`tb_text_set`), the pill shows; then it fades. Nothing needs to tell it the view moved: the paint notices, so keys, the wheel, Find and anything else all count.
- **Where:** `tbc_pill_draw` works out where the shown part sits in the whole (rows for a list, rows of icons in an icon grid, wrapped rows for text) and asks the back end to draw it: `scroll_pill` in the graphics back end; nothing in text, so text is drawn exactly as before. A text area counts its wrapped rows only while the pill shows, and keeps the count until the text, the width or the top changes.
- **The fade:** the event loops (the main one, and every dialog and alert loop through `tbe_modal_wait`) wait no longer than the next pill frame (`tbc_pill_wait`), then ask for a paint (`tbc_pill_tick`), about 30 a second while it fades. Windows whose drawing didn't change aren't redrawn, as before.
- The little "more above" and "more below" arrows on lists stay.

Tested in QEMU (1280 by 800, `build/scroll-bit2/`): GS Edit opening System/File Types: the pill flashed at the top right and was gone 2 seconds later (`open-flash.png`); the wheel: the pill showed, then faded (`p2-wheel.png`, `p3-gone.png`); Page Down: the pill showed (`p4-pagedown.png`); Scout's list, the wheel: the pill beside the arrows (`p5-scout-wheel.png`); the Open dialog going into System: the pill flashed (`p7-system-flash.png`). Text unchanged: the 27 Toolbox text runs byte for byte the same, no checker errors. Merged into Paul's folder (none of the six files had changed since the copy; another session's Oceanus work in progress alongside); it builds cleanly.

Known: on a highlighted list row the pill sits over the row's right end. A very long text (megabytes) is counted again on each move while the pill shows; fine for now, to measure if it's ever slow.

### Scroll bars, bit 3 built (7 Dec 2026): grabbing the pill

Paul accepted the scroll bars (7 Dec 2026, "perfect"). Changed: the window server (`windowserver.c`, `windowserver.h`, libgs `windowserver.c`) and the Toolbox (new `pill.c`; `controls.c`, `textedit.c`, `event.c`, `graphics.c`, `graphics_draw.c`, `text_draw.c`, `window.c`, `tb_private.h`). Patch, script and screenshots in `build/scroll-bit3/`.

Decided (7 Dec 2026, Paul):

- **Question 5: the pill appears when the pointer comes near the right edge** of a list or text area, and stays while it's there (A), as on macOS. Chosen over a press working on the hidden pill and over grabbing it only while it shows.
- **Paul's twist: hold the system key** (Command, or Ctrl-Option) and the pills grow and glow in your colour (the one in System Settings, as the windows' glow), so they're easy to find.
- **Question 6: it shows every pill in the window under the pointer** (A), for as long as the key is held. Chosen over only the pill near the pointer and over both.
- **Question 7: a click above or below the pill moves a page** that way (A), keeping a line in sight; holding the button keeps paging until the pill reaches the pointer, as the IIgs and classic Mac OS did. Chosen over jumping to the spot and over a page or, with Option, a jump.
- Settled without asking: the strip that takes a press is the right-most 12 points; the glowing pill is 10 points wide; paging repeats after 0.4 seconds, then every 0.08. A press on the strip of a list or text with nothing to scroll goes to the list or text as before.

How it works:

- **Scroll strips** (`windowserver.h`): the Toolbox tells the window server where each window's strips are (`WINDOWSERVER_SCROLL_STRIPS`, as text areas are for the I-beam; `gs_window_scroll_strips`). The window under the pointer hears `WS_HOVER` when the pointer comes over one (code: which, from 1) or leaves (0), not while a press is held.
- **The system key:** the window under the pointer hears `WS_SYSTEM_KEY` (1) while the system key or Ctrl-Alt is held, and (0) when it's let go or the pointer moves to another window.
- **The Toolbox** (`pill.c`): hover keeps that pill showing; the system key keeps every pill in the window showing, bigger and glowing (`tbs_glow_colour` reads `colour =` from the person's System Settings). A press on a strip (`tbs_input`, in the main loop and every dialog's) drags the pill or pages, through `tbc_list_top_line` and `tbt_top_row`, so the view stays where it's put, as with the wheel. Where the pill is, in points, is worked out in one place (`tbc_pill_place`), for drawing and for the mouse alike. The back end's `scroll_pill` now takes points and the glow colour.

Tested in QEMU (1280 by 800, `build/scroll-bit3/r1.py`): GS Edit with System/File Types: the pointer over the right edge, the pill still showing 2.5 seconds later (`r0`); dragging it down (`r1`, the view following); a click above it, a page up (`r2`); holding below it, paging to the end (`r3`); the pointer moved away, faded (`r4`); the system key held: the pill bigger and glowing blue, alice's colour (`r5`), and back to normal after (`r6`). Scout's list: the pill on hover, dragged to the end (`r8`); the system key over Scout: its pill glowing, GS Edit's behind it not (`r9`). Text unchanged: the 27 Toolbox text runs byte for byte the same, no checker errors (`build/test-tools/host/stub.c` gained a stand-in for `gs_settings_colour`). Merged into Paul's folder; it builds cleanly.

Known: the pill shows and works in Toolbox windows only (GS/Term and painted windows have none). A click at the far right of a long list's row, in the strip, scrolls rather than picking the row. The colour is read when the system key goes down, so a change in System Settings shows the next time.

### Sideways scrolling: decisions (7 Dec 2026)

Paul found it while hand-testing step 5, bit 5: a Scout list view made narrower than its columns shows no sideways scroll bar. Sideways was never built ("Sideways later" above): Toolbox lists can't scroll across at all, in text or graphics, so the right-hand columns are cut off. Text areas with wrap off already slide across as the cursor moves (`left` in `textedit.c`), but have no pill.

- **Question 74: a list wider than its window slides sideways as a whole** (A), headings with it, with a pill along the bottom that works like the up-and-down one. Chosen over keeping the Name column still while the rest slide (more work, and each list saying which column stays) and over no scrolling (the window kept wide enough, or columns hidden).
- **Question 75: lists and text areas both, lists first** (A). Bit 1: lists slide sideways (the wheel sideways, or Shift and the wheel). Bit 2: the pill along the bottom, for lists and text areas (which already slide). Bit 3: dragging it and clicking beside it. Chosen over lists only (GS Edit with wrap off left without a pill).
- **Question 76: a list slides a column at a time** (A): each step brings the next column to the left edge, so nothing is cut in half, as up and down moves a whole row. Text areas keep sliding by the character. Chosen over sliding smoothly by the cell (needs clipping added to the Toolbox's drawing first).

### Sideways scrolling, bit 1 built (7 Dec 2026): lists slide

Built and tested in a copy (`$TMPDIR/opencode/sw/work`, base beside it); **merged into Paul's folder 7 Dec (~13:25), not committed** (applied first to a fresh copy, which built cleanly and gave the same results; none of the five files had changed since the copy). Patch `build/sideways-bit1/bit1.patch` (against the folder as of 12:59), with the test scripts and screenshots. Changed: the Toolbox only (`controls.c`, `window.c`, `event.c`, `graphics.c`, `tb_private.h`).

- **A list's `left`:** the columns slid off the left edge. Rows and headings are painted from that column on; the icon only shows with the first column. The most it can be: none if everything fits, else the fewest columns that let the rest fit, the last column counting as wide as its longest words (heading included). Checked each time the list is painted, so widening the window brings the columns back.
- **The wheel across** (`tbw_wheel` now takes across and down) slides the list under the pointer a column a click. **Shift and the wheel** turns down into across (the window server already sends what's held with the wheel). No window server or kernel change: the kernel and the window server already pass the wheel across.
- **Clicking a heading** finds the column under the pointer with the slide counted. **Renaming in place** slides back to the Name column first.
- Text areas aren't changed yet (bit 2: their pill; they already slide with the cursor).

Found: **QEMU's virtio tablet never sends the wheel across** (its source maps only up and down; left and right are dropped as "unmapped"), so in QEMU, a trackpad's sideways swipe or a mouse's tilt wheel does nothing. Shift and the wheel works; a real mouse on the Pi should send it. Bit 3's dragging and clicking beside the pill will work in QEMU too.

Tested in QEMU (Desktop mode, 1280 by 800, `s1.py`, `s2.py`): Scout's Commands folder made 480 points wide: Name, Type, Size and part of Modified show (`s2-narrow.png`); Shift and three wheel clicks slid Name, Type and Size off, leaving Modified to Access (`s5-shift-wheel.png`); clicking the Group heading then sorted by Group (`s5b-sort-group.png`); the wheel down still scrolls down; widened again, every column is back from Name (`s7-wide-again.png`). The 27 Toolbox text runs are byte for byte the same, all `rc=0`, no checker errors.

### Sideways scrolling, bit 2 built (7 Dec 2026): the pill along the bottom

**Merged into Paul's folder 7 Dec (~13:33), not committed** (applied first to a fresh copy, which built cleanly and gave the same pictures; none of the five files had changed since the copy). Patch `build/sideways-bit2/bit2.patch`, with `p1.py`, `p2.py` and screenshots. Changed: the Toolbox only (`controls.c`, `pill.c`, `textedit.c`, `graphics_draw.c`, `tb_private.h`).

- **What you see:** a list or a text area (wrap off) wider than it shows has a second pill, along the bottom, the same as the up-and-down one turned on its side: as long as the share that shows, placed by how far it has slid; it shows when the view slides and when the area first appears, stays a second, then fades; with the system key held it glows in your colour with the other one. It stops short of the bottom-right corner when there's an up-and-down pill too.
- **Lists** measure in cells: every column's width, the last as wide as its longest words. All the way across, the pill is at the right end.
- **Text areas** (wrap off) measure their longest line, counted with the rows only while a pill shows (as before), over the text and not the line numbers. Wrapped text has no pill along the bottom.
- **How:** each control keeps a second set of pill notes (`xpill_...`); `tbc_xpill_alpha` and `tbc_xpill_draw` (`controls.c`) share the show-stay-fade with the up-and-down pill; `tbc_xpill_place` (`pill.c`) places it; the drawing call's rounded ends now follow the pill's shorter side.
- Not yet: hovering, dragging or clicking beside it (bit 3), and the wheel across on text areas (they slide with the cursor; bit 3).

Tested in QEMU (Desktop mode, 1280 by 800): Scout narrowed, Shift and the wheel: the pill along the bottom shows (`p1-list-pill.png`), fades (`p2-list-faded.png`), sits at the right end when slid all the way (`p3-list-pill-end.png`), and glows with the up-and-down one under the system key (`p4-list-glow.png`). GS Edit with wrap off on `File Types`: the pill shows half the track (the longest line is about twice the window), glowing (`p7-text-glow.png`) and after End on a long line slid three characters (`p8-text-slid.png`). The 27 Toolbox text runs are byte for byte the same, all `rc=0`, no checker errors.

### Sideways scrolling, bit 3 built (7 Dec 2026): grabbing the pill along the bottom

**Merged into Paul's folder 7 Dec (~13:42), not committed** (applied first to a fresh copy, which built cleanly and gave the same pictures; none of the five files had changed since the copy). Patch `build/sideways-bit3/bit3.patch`, with `g1.py` and screenshots. Changed: the Toolbox only (`pill.c`, `controls.c`, `textedit.c`, `window.c`, `tb_private.h`). No window server change: the strips it watches for hover are just rectangles, and the bottom ones go in the same list.

- **As the up-and-down pill:** a strip 12 points high along the bottom of a list wider than it shows, or a text area with wrap off (stopping short of the right-hand strip, which keeps the corner). The pointer over it keeps the pill showing; press on the pill and drag; press beside it for a page left or right (held: page after page until the pill reaches the pointer).
- **Lists** go to the column nearest where the pill is dragged; a page moves at least one column (`tbc_list_left_cells`).
- **Text areas** slide by the character: dragging sets how far, a page is the width less one character, and the wheel across (or Shift and the wheel) slides 4 characters a click (`tbt_left_to`, `tbt_wheel_across`). The view stays put until the cursor moves or the text changes, as with the wheel down; a cursor slid out of sight isn't drawn (it used to be drawn pinned to the edge).
- The same code drives both pills (`pill.c`: one held state with which pill, and the track and pill along it).

Tested in QEMU (Desktop mode, 1280 by 800, `g1.py`): Scout narrowed: the pointer over the bottom strip shows the pill and keeps it (`g1-hover.png`); dragging it slid to Modified to Access (`g2-dragging.png`, `g3-dragged.png`); a press left of it went back to Name (`g4-page-left.png`), right of it to the end (`g5-page-right.png`). GS Edit (wrap off): Shift and three wheel clicks slid the text 12 characters, the pill showing and the cursor not drawn (`g6-text-shift-wheel.png`); the pointer over the bottom strip kept it showing (`g7-text-hover.png`). The 27 Toolbox text runs are byte for byte the same, all `rc=0`, no checker errors.

**Sideways scrolling is done** (bits 1 to 3). Paul accepted it (7 Dec 2026, ~13:45: "that seems to work").

## The setup assistant (7 Dec 2026)

Paul's choices, asked one at a time: it lives inside the login screen (A, not its own program or a Toolbox window); pages are the core five plus keyboard and the computer's name; that page names both the computer (a new system setting) and drive 0 (renamed in place; drive 0 is always the boot drive); the computer's settings go in `System/Settings/System Settings.ini`, like Home's. Details in design-notes ("First-time setup", "The computer's own settings", "Drive 0 can be renamed").

**Built (7 Dec 2026), tested in QEMU, not yet hand-tested by Paul or committed.**

- `userland/system/loginwindow/setup.c` (the pages) and `loginwindow/look.h` (pieces shared with `loginwindow.c`). The Makefile now links a system program's other parts from a folder of its own name (`SYSTEM_PARTS`).
- `login.c`: `apply_setup` (shared by the screen and serial), `first_time` (waits for the assistant's letters or Return on serial), the text questions gain the computer and drive names. After setup the login screen tells login it's showing again (`LOGIN_ON_SCREEN`), so login doesn't wait 15 seconds.
- `loginwindow.h`: `LOGIN_SETUP_COMPUTER`, `LOGIN_SETUP_PERSON`, `LOGIN_SETUP_DONE`, `LOGIN_SETUP_FAILED` and their structs.
- libgs: `gs_settings_open_system`, `gs_computer_name_ok`, `gs_drive_name_ok` (`settings.h`); `gs_keyboard_chosen`, `gs_keyboard_list` (`keyboard.h`); `account_set_picture` (`accounts.h`).
- Window server: the layout from the system setting at start; `WINDOWSERVER_KEYBOARD` switches it at once (system programs only).
- Kernel: renaming drive 0 through `GS_CALL_RENAME` (`sys_rename`), `process_drive_renamed`, `sched_each_process`. init starts services from `./System/...`.
- Makefile: `System/Settings` made on every disk, `CRUD- -RU-- -R---`.

Tested in QEMU (1920 by 1080 and 2560 by 1440, TCG):

- Every page, by keys: the welcome animation, the keyboard list and the try field, the name icon, passwords matching, the picture row and colours, the two start cards, the computer page with "Paul's Computer" suggested and drive 0 renamed to "Paul's Drive", the spinner, confetti and "Welcome, Paul!", Start to the login screen with Paul picked, logging in to the desktop: Scout shows "Paul's Drive".
- On the disk afterwards: `System/Settings/System Settings.ini` has the computer name and keyboard; `System/Names` has only `/Paul's Drive/...` paths; Paul's own settings have the chosen picture and start mode. After a restart, `prefix`, `catalog /` and `help` work on serial with the new name.
- Refusals: "shutdown" as a name, a password under 4 characters, passwords that don't match.
- Return on serial during the assistant: the login screen goes and the text questions run there; afterwards the login screen shows the new person.
- No screen at all: the text questions, then logging in.
- Paul's folder as it stood at 00:25 on 7 Dec (with other sessions' work in progress) built and ran the whole thing.

Not tested: a non-admin renaming drive 0 (the kernel refuses with `GS_ERR_DENIED`); a layout with dead keys typed into the assistant; the assistant on Paul's Mac.

Known:

- The welcome page comes first and the keyboard second (Paul's list had the keyboard first). Swapping them is one line.
- A cursor isn't movable inside a field: typing and Backspace work at the end only.
- Renaming drive 0 after setup isn't offered: paths programs kept themselves (Windows.ini, reopen lists) would still name the old drive.
- The text setup on serial doesn't ask for a keyboard.

## The window glow (7 Dec 2026)

Paul's choice: windows had no edge against the desktop, so each now has a soft glow under it, like LEDs under something, in the person's own colour (`colour` in their System Settings). Very subtle (Paul's note, 7 Dec 2026: the first try, 14 points wide, looked fuzzy): four faint layers spreading 6 points, dropped 2 points so a touch more shows below; windows behind glow at a third of the front one's strength. `draw_glow`, `window_area` and `read_glow_colour` in `windowserver.c`; damage now covers the glow. A colour changed in System Settings shows the next time a window comes to the front. Tested in QEMU: Scout and GS Edit overlapping, purple (`build/glow/window-glow.png`). Not hand-tested or committed.

## Right-click menus (7 Dec 2026)

Built and tested in QEMU, not committed. Paul asked for a menu that looks like a real menu, not a button, and for New Folder without a dialog.

- **The window server draws them.** A right click inside a window goes to the program as `WS_BUTTON_DOWN` with code 2. The program answers with `WINDOWSERVER_CONTEXT_MENU` (`struct ws_context_menu`: names split by `|`, `-` a separator, a bit per greyed item). The window server opens it at the click, drawn and worked by the same code as the bar's menus (`open_menu` is `CONTEXT_MENU`): same panel, highlight and keys. It flips left or up to stay on screen. A click away only closes it. Press, drag onto an item and let go chooses it, as on the Mac. The choice comes back as `WS_MENU` with code `WS_CONTEXT_MENU`. Only the window told of the last right click may open one.
- **Toolbox:** `tb_context_menu(click, "Open|-|Get Info|!Empty Bin")`, where `!` greys an item. The answer is `TB_EVENT_CONTEXT_CHOICE`. In text, it's the old drop-down list.
- **Scout's menus.** The item under the pointer is picked first. An item: Open, Get Info, Rename, Make JumpLink, Send to Bin (in the Bin: Open, Get Info, Put Back). Empty space: New Folder, Get Info (the folder). The Bin: Open, Empty Bin (greyed when empty). Apps, Home and the drives: Open.
- **New Folder and Rename happen in place**, from the right-click menu and the File menu alike. New Folder makes "untitled folder" (or "untitled folder 2", and so on) at once, with its name selected in a field over the label. Return or a click away keeps the name; Esc keeps the old one. Toolbox: `tb_list_rename(list, row)`, then `TB_EVENT_RENAME` (`how` 1 kept, 0 Esc) and `tb_list_renamed`. The old Rename and New Folder dialog is gone.
- **Open:** the new folder goes in the next free place in the grid, not where you clicked. The desktop has no free placement yet.

## Stages

Paul's steer: start with the startup screen, then drop to text mode and log in through the shell as now. Then build up from there.

The build plan's steps 16 to 22 still all happen, but in a new order, because the graphical login now comes before windows. The step numbers are kept in brackets.

1. **Startup screen and our font** (16): the virtio-gpu driver in the hardware layer, the screen interface, Ink, our font (inspired by the IIgs Shaston font), and the startup screen with the badge, "GS/OS 64" in our own lettering and the progress bar. Then the text login on serial, exactly as now. QEMU gets a window; screenshots taken in the cloud workspace with QEMU's `screendump`. The font was brought into this stage (Paul's choice), so the startup screen is complete from the start.
2. **The boot chime** (21, brought forward): a sound driver in the hardware layer (QEMU's virtio sound device) and an original chime. **Done 5 Dec 2026** (above).
3. **Keyboard and mouse** (17): QEMU's virtio input devices, in the hardware layer. **Done 5 Dec 2026** (above).
4. **Graphical login** (20, brought forward): round coloured user icons, a password box, Shut Down and Restart. **Done 5 Dec 2026** (above): Shut Down and Restart moved to the badge menu (Paul's choice).
5. **CLI on the screen** (new): text mode drawn on the GS/OS screen in our font, so CLI mode works with a screen and no serial line. The serial line keeps working too.
   *Changed 7 Dec 2026: GS/Term runs as the person; the mirror and size calls are for the terminal login names, and it draws into a picture the window server shows (see "GS/Term as the person, and its Paste").*
   **Built early (5 Dec 2026), as GS/Term** (`userland/system/gsterm.c`, `System/gsterm`). Paul chose to build it before stage 3, with keys still coming over the serial line. Since stage 3 the window server lends it the screen and types the keyboard's keys into the consoles (stage 3, above). Login starts it after every login when a screen is there (Desktop mode too, until the desktop exists: stage 4). It ends by itself when the last shell closes, leaving the screen black.
   - **How it gets the text:** the kernel copies every byte sent to the serial screen into a 16 KB mirror (`GS_CONSOLE_MIRROR`, 12, system only, in `console.c`). The first call starts the copy and redraws the front console. If the copy fills up, the rest is dropped and the front console is redrawn once GS/Term catches up. A copy of the serial output was chosen over reading each console's record, because full-screen programs and the task menu aren't recorded.
   - **Size:** `GS_CONSOLE_SET_SIZE` (13, system only) makes `GS_CONSOLE_SIZE` answer with GS/Term's grid without asking the serial terminal. Both stop when GS/Term ends.
   - **Look:** Ada.64 Mono at 26 points (a 16 by 32 dot cell), so 120 by 33 at 1080p, centred, on the startup screen's #1C1C24 with #DCDCDC text. The cursor is U+F814, flashing every 250 ms and steady while text arrives.
   - **Escape codes:** only the ones GS/OS programs send: SGR (16, 256 and 24-bit colours, bold, underline, reverse), cursor moves, J, K, L, M, P, @, X, S, T, scrolling regions, ?7, ?25, ?1049, and ESC 7 and 8. Others are skipped.
   - **Speed:** each letter is drawn once with Ink, the first time it's needed, and kept as coverage. Only changed rows are sent to the screen.
   - **Tested in QEMU:** the welcome and shell, GS/Edit full-screen at 120 by 33, the task menu, and logout to black.
6. **Windows** (18): title bars, auto-hide, scroll bars, and the Toolbox's graphics back end. **Done 7 Dec 2026**, apart from auto-hide, which Paul put off to the last round of clean-up.
7. **Finder, menus, Bin and disk icons** (19). Mostly built already as Scout; the three small bits left were built 7 Dec 2026 (see "Stage 7: what's left" below). **Done 7 Dec 2026**, accepted by Paul, committed in f6f4de8.
8. **Control Panel, Task Manager and alerts** (20).
9. **The alert beep** (21).
10. **Packages** (22): mostly done already (APP folders with `package.info`).

## Stage 7: what's left (7 Dec 2026)

Checked against Scout (scout-spec; design-notes, "Scout, folders and Bin"). Already done: desktop icons, the startup drive, Network and Local Host (both always on the desktop from 8 Dec 2026; network-spec, "Scout's Network view"), the Bin (full icon, Move to Bin, Put Back, Empty Bin), a window per folder, icon and list views, sorting, New Folder, Get Info, Rename in place, right-click menus, drag and drop, dropping on apps, JumpLinks.

**Question 92: how much of stage 7 to do** (Paul's choice A): three small bits, then stage 7 is closed.

1. **Open documents with the right app**, by the `opens =` line in each app's package.info. Today Scout tries GS Edit by name, which breaks "no app is a special case".
2. **The menus as in design-notes, where cheap:** Restart and Shut Down in Special, System in Jump, Duplicate in File, Show Hidden Files in View.
3. **An Edit menu** with Select All (Cut, Copy and Paste of files maybe later).

**Question 93: which app opens a document** (Paul's choice A): the first app whose `opens` line lists the type, looking in Home/Apps, then /Apps, then System/Utilities, so your own wins; in each folder by name (any capitals), hidden packages passed over. None: "No app opens WAV files." Chosen over a default app per type in System/File Types (B) and asking which app when several could (C); either can go on top later.

**Bit 1 built (7 Dec 2026), committed in f6f4de8:** libgs `gs_app_for_type` and `gs_app_opens_type` (`names.h`, `names.c`); Scout opens a double-clicked document with that app through `gs_spawn_on_desktop` (a running copy is handed the file, as with a drop), and its drop check uses `gs_app_opens_type` too. GS Edit is no longer named in Scout. Text Scout gives the same "Start Scout with open scout" note for a document as for an app. Changed: `apps/scout.c`, `lib/names.c`, `include/names.h`. No kernel or Toolbox change. Tested in QEMU (a throwaway disk, `build/stage7-bit1/`): note.txt on the desktop opened in GS Edit; a WAV said "No app opens WAV files." Not tested: two apps opening the same type (only GS Edit has an `opens` line).

**Question 94: Show Hidden Files** (Paul's choice A): one switch for every Scout window and the desktop, ticked in View and kept in Scout.ini (`show hidden = yes`). Chosen over one per folder window (B) and one never saved (C).

**Question 95: `cat`'s letter for hidden files** (Paul's choice A): `-h`, in place of `-a` (nothing used `-a`). Goes with the others: `cat -vh`, `cat -hi`.

**Bit 2 built (7 Dec 2026), committed in f6f4de8:**

- **File > Duplicate** (the system key and D), and Duplicate in an item's right-click menu: a copy beside it named "name copy", then "name copy 2", as a copy dropped in its own folder; the copy is picked. Not in the Bin, the Apps view or Local Host. One item, as Move to Bin.
- **Jump > System** opens `/Main Drive/System`.
- **View > Show Hidden Files** (question 94). Hidden items look like any other for now.
- **Special > Restart and Shut Down** (on the desktop only). New window server message `WINDOWSERVER_END_SESSION` (41, `struct ws_end_session`, `WS_END_LOG_OUT`, `_RESTART`, `_SHUT_DOWN`) and libgs `gs_end_session(how)`: any program of the desktop's person may ask; not while locked. The window server tells login, as for its badge menu, so programs are asked to quit first. Needed because only system programs may post to login.
- **Restart and Shut Down ask "Are you sure?"** (Paul, 8 Dec 2026). On the desktop, from the badge menu or Special: login no longer acts on `LOGIN_RESTART` or `LOGIN_SHUT_DOWN` in a session. It starts `System/endsession` (a Toolbox program, as the person, on the desktop), which asks with a Caution alert, Cancel the default. Yes sends `WS_END_RESTART_SURE` or `WS_END_SHUT_DOWN_SURE`; the window server posts `LOGIN_RESTART_SURE` (15) or `LOGIN_SHUT_DOWN_SURE` (16), and login goes ahead as before (programs asked to quit). One asker at a time. The `restart` and `shutdown` commands ask Y first, before anything is asked to quit; `-f` still asks nothing. The login screen's own Restart and Shut Down still don't ask: nobody is logged in.
- **`cat -h`** (question 95). `help`'s line for cat changes to match; other output is the same.
- Changed: `apps/scout.c`, `include/windowserver.h`, `lib/windowserver.c`, `system/windowserver.c`, `commands/catalog.c`. No kernel or Toolbox change.
- Tested in QEMU (a throwaway disk, `build/stage7-bit2/`): Duplicate on the desktop made "note.txt copy", picked; the four menus look right; Show Hidden Files ticked, Home/Settings showed Names and Scout.ini, and Scout.ini says `show hidden = yes`; Jump > System opened System; Special > Restart restarted GS/OS. `cat -h Home/Settings` shows the hidden two, `cat` doesn't.

**Question 96: Scout's Edit menu** (Paul's choice B): Select All working, with Undo, Cut, Copy and Paste shown greyed until files can be copied and pasted. Chosen over Select All alone (A) and real Copy and Paste of files through the Scrap now (C).

**Bit 3 built (7 Dec 2026), committed in f6f4de8:** Edit after File, on the desktop only (text Scout picks one row at a time, so its bar is unchanged). Select All (the system key and A) picks every row of the front window, or every item from the Desktop folder (not Apps, Home, Common, Documents, the drive or the Bin). Greyed while renaming in place, so the system key and A (and X, C, V, Z) reach the name's field as before. Changed: `apps/scout.c` only. Tested in QEMU (`build/stage7-bit3/`): three desktop files and a Home window's five rows all picked; the menu as above.

**Stage 7 is done** (bits 1 to 3): accepted by Paul after his hand test, committed in f6f4de8 (7 Dec 2026).

**Later** (not stage 7): Find; Eject and more disks (GS/OS sees one drive today); telling the drive's kind for its icon; folder colours (by what's inside, and picked by the person, with colour in Get Info); recent folders in Jump; Undo in Scout.

## Stage 8: Control Panel, Task Manager and alerts (7 Dec 2026)

Checked against design-notes ("System menu", "Task Manager", "Control Panel", "Alerts"). Done: the three alerts (Note, Caution, Stop; the default ring; Return and Esc; text boxes in CLI); System Settings with five panels; the Ctrl-T task menu in text. Partly: the badge menu (Log Out, Restart, Shut Down; not About, Control Panel, System Info, Running, Task Manager, Switch to CLI); the Control Panel (one app, five panels; designed as nine small panel programs). Not done: a Task Manager window on the desktop, About GS/OS 64, System Info, the Stop alert log. The alert beep is stage 9.

**Paul's steer (7 Dec 2026):** a new folder, Control Panel, in Apps, holding Defrag, System Settings, Log View and Task Manager. (Question 97, where to start, was set aside for this.)

**Question 98: where the Control Panel folder lives** (Paul's choice A): `System/Utilities/Control Panel`, shown as a folder in Scout's Apps view (which already shows folders inside the app places, like Games). The tools stay system-owned and protected. Scout and GS Term stay in `System/Utilities`. Chosen over a real `/Apps/Control Panel` (B: an admin could bin or replace them) and over a folder that only Scout shows (C).

**Question 99: typing their names** (Paul's choice A): the name list also reads `System/Utilities/Control Panel` (that folder only), so `defrag` and `settings` still work at a prompt, with Tab and `help`. Chosen over not typeable (B) and over every folder inside every app place (C, which would undo the 6 Dec choice for `/Apps/Games`).

**Question 100: the folder's icon** (Paul's choice A): a new `Folder Control Panel`, the System blue with three sliders, as on a mixing desk (`tools/icons.py`). Chosen over the System folder's gear (B) and the plain folder (C).

**The plan (stage 8, Paul to change any):** 1, the folder; 2, Task Manager, a window on the desktop; 3, Log View and the Stop alert log; 4, the badge menu as designed.

**Found while planning bit 2:** Ctrl-T no longer worked on the desktop. The task menu (`System/taskmenu`, started by login, waiting for Ctrl-T) pops up over the shared text screen, which only CLI mode's full-screen GS/Term shows; since GS/Term moved into windows (piece 4, step 7) each window shows only its own shell, so the menu opened unseen. Confirmed in QEMU (`build/stage8-bit2/f1-*.png`).

**Question 101: Task Manager on the desktop** (Paul's answer): a window of its own. On the desktop it opens with the system key and T (Ctrl-Option-T on a Mac, Command-T); Ctrl-T stays the terminal's key (a GS Term window, CLI mode, the serial line).

**Bit 2 built (7 Dec 2026), merged, not committed:**

- **One program, two faces:** `taskmenu.c` is also packaged as `System/Utilities/Control Panel/Task Manager` (short name `taskmanager`). Opened on the desktop it's an ordinary window titled Task Manager, with the same tabs and keys; Esc or its close box ends it. One copy: opening it again brings it forward.
- **Login** starts the waiting `System/taskmenu` with `--desktop` in a Desktop session, `--wait` otherwise. Woken by Ctrl-T in a Desktop session, it opens the Task Manager window (`gs_spawn_on_desktop`) instead of popping up. Without either (Task Manager opened, or `taskmanager` typed) it shows once and ends.
- **The window server** types Ctrl-T (the task menu's key) for the system key and T, closing any open menu first. Ctrl-T in a GS Term window already reached the task menu.
- **Log Viewer** (another session's, `docs/system-log-spec.md`) moved into Control Panel too, as Paul asked, keeping its id.
- CLI mode and the serial line unchanged: Ctrl-T still pops up "GS/OS 64 Tasks" as before.
- **Fixed 7 Dec 2026:** in a Desktop session, Ctrl-T on the serial line opened the Task Manager window on the screen, so nothing showed on serial. `GS_CALL_WAIT_HOTKEY` now answers where the key came from (`GS_HOTKEY_SERIAL` or `GS_HOTKEY_SCREEN`), and `taskmenu --desktop` pops up the text menu for a serial one.
- Changed: `system/taskmenu.c`, `system/login.c`, `system/windowserver.c`, `Makefile`. No kernel change.
- Tested in QEMU (`build/stage8-bit2/`): Ctrl-T in a GS Term window opened Task Manager; the system key and T opened it over Scout, and again didn't start a second copy; Esc closed it; Control Panel holds Defrag, System Settings, Task Manager and Log Viewer; on a CLI-mode disk Ctrl-T over serial popped up the old menu.
- **Question 102: the Shells tab** (Paul, 7 Dec 2026: "do the right thing"): no difference between the modes. Found: GS/Term isn't a Toolbox program; it draws with Ink and talks to the window server itself, which is why it doesn't always follow the rules other windows do (Paul had seen this), and CLI mode's GS/Term borrows the whole screen rather than being a window. The fix at the root: GS/Term becomes a Toolbox program (a painter window, `tb_set_painter`, as the games use), and CLI mode becomes one GS/Term window filling the screen. Then the Shells tab means the same in both modes. To be planned in bits, one question at a time (from question 103).
- **Question 103: how CLI mode looks** (Paul's choice B): as today. Each shell is a window filling the whole screen, with no frame and no menu bar; Ctrl-N flips between them; the system key and Space brings the bar up over it. The window server gains a full-screen kind of window (games could use it too). Chosen over a stripped-down desktop with the bar and a zoomed framed window (A) and one framed window holding every shell (C).
- **Question 104: other programs in CLI mode** (Paul's choice A): yes. CLI mode is the desktop without Scout (no desktop icons, no Bin): `open gsedit notes.txt`, Task Manager (Ctrl-T) and alerts open as ordinary windows over the full-screen shell; "This needs the desktop." goes. Chosen over terminal only (B) and system windows only (C).
- **Question 105: Ctrl-N** (Paul's rule, 7 Dec 2026): **Ctrl keys are the terminal's and work as on the serial line; the system key (Ctrl-Option on a Mac) is the GUI's.** Nothing a Ctrl key does in a terminal changes. Ctrl-N goes to the next shell and Ctrl-E opens one, as on serial; Ctrl-T is the task menu's key. With a window per shell, "the next shell" comes forward as its window (in CLI mode that looks just like today's flip, every window filling the screen); today a GS Term window on the desktop ignores Ctrl-N, which this puts right.
- **Known:** the Shells tab's Return and N act on the text consoles, so on the desktop they don't bring a GS Term window forward or open one. (Fixed by bit 4, question 116.) Task Manager has the standard App icon (no icon of its own yet). Design-notes' Task Manager (sortable columns, coloured states, Switch To and Stop buttons, memory per task) isn't built.
- **Fixed 8 Dec 2026:** the Tasks tab shows each program's CPU, memory and GPU, with a Kernel row on top (its own tasks' CPU, and the memory no program holds). The kernel counts a program's memory (code, data, stack, its blocks) and its GPU time (`gs_task_info.memory`, `.gpu_us`). Everyone now sees the system's tasks (the window server, the Music Store) as well as their own; others' programs are still for admins only, and stopping is checked as before. The Toolbox, Ink and Foundry are libraries built into each program, not tasks, so they have no rows.
- **Changed 8 Dec 2026 (Paul: a terminal is CLI, so it's always the text version):** Ctrl-T in a GS/Term window on the desktop pops up the text task menu inside that window. The kernel says it came from a shell's window (`GS_HOTKEY_TERMINAL`); taskmenu opens the Task Manager window only for `GS_HOTKEY_SCREEN` (the system key and T). Ctrl-E and Ctrl-N in GS/Term are as before.
- **Changed 8 Dec 2026 (Paul: GS/Term works like the serial line and CLI mode, several shells in one window):** in a GS/Term window on the desktop, Ctrl-E opens a new shell in that same window and Ctrl-N shows the window's next shell; the title names the shell on view ("Shell 3"). GS/Term remembers the window a Ctrl-E came from, and the next shell login hands it within 5 seconds opens there. New Shell (the system key and N), the Shells tab and `newshell` open a new window. Close Shell (the system key and W) closes the shell on view; the window shows another. The close box closes all the window's shells, with a Caution alert first if there are several ("Close 3 shells?"), a default Paul may change. CLI mode is unchanged (a full-screen window per shell, Ctrl-N brings the next forward).
- **Changed 8 Dec 2026 (Paul: CLI mode is terminal mode, so everything in it is text):** in CLI mode Ctrl-T (and the system key and T) pops up the text task menu inside the shell, not the Task Manager window. Login starts `taskmenu --wait` in CLI mode, `--desktop` only in a Desktop session. This replaces question 113's answer A. Fixed with it: the pop-up's drawing went only to the serial line, so in a GS/Term window it was invisible but still took the keys. The kernel now copies it into the front shell's window too (GS/Term's second screen), and the pop-up gets that window's size.
- **Question 106: where to start** (Paul's choice B, 7 Dec 2026): GS/Term on the Toolbox first, on the desktop, then the full-screen windows. The bits: 1, GS/Term on the Toolbox (a painter window plus a Toolbox terminal window kind: keys as terminal bytes, every Ctrl key the shell's, Ctrl-Space included, only the system key for shortcuts and menus; Ctrl-N brings the next shell forward); 2, the window server's full-screen windows (no frame, over the menu bar, the system key and Space brings the bar up; other windows above it; a Toolbox call, for games too); 3, CLI mode on the window server (a session without Scout, each shell a full-screen GS/Term window in today's look: Ada.64 Mono at 26 points, the same rows and columns); 4, the Shells tab; 5, clean-up (picture lending, `WINDOWSERVER_PASTE`, `GS_CONSOLE_MIRROR`, `gs_picture_pastes`, the named terminal task, the window server's `terminal_bytes`, the note, docs). Chosen over the full-screen windows first (A): bit 1 alone gave Paul nothing to hand-test.
- **Found while planning (to ask when needed):** in CLI mode, Ctrl-T on screen would open the Task Manager window (question 104) while the serial line must still pop up the text menu; console 0's lines (red system lines, "Logged out.") show on screen today only because GS/Term mirrors the front console; a session without Scout would bring the screen saver and its lock to CLI mode; and whether GS/Term is one program with a window per shell or a copy per shell (question 107).
- **Question 107: one GS/Term per person, with a window per shell** (Paul's choice A, 7 Dec 2026). Paul: in the CLI, even through GS/Term, all the text things work, several shells included, as in a Unix terminal or macOS's Terminal; Ctrl is only the CLI's, Ctrl-Option (or Command) the GUI's. So one GS/Term holds every shell of the person's (as GS Edit holds every document): Ctrl-N, Ctrl-E and New Shell are its own; login hands the running GS/Term each new shell, as `open` hands over files (one GUI copy per person, question 71). If GS/Term ends or crashes, the shells keep running, login starts it again, and their windows come back. Chosen over a copy per shell, as now (B: a special case, and Ctrl-N would need the window server to raise another program's window) and over keeping B for now (C).

**Bit 1 built (7 Dec 2026): GS/Term on the Toolbox, on the desktop.** Merged into Paul's folder (~20:55), not committed, waiting for Paul's hand test. Patch, test scripts and screenshots in `build/gsterm-tb/` (`bit1.patch`, `bit1-tests.tgz`). Built and tested in the cloud workspace (QEMU 8.2, TCG, 1280 by 800), then applied to a fresh copy of the folder (other sessions had changed `console.c`, `gs_api.h`, `gs.h`, `toolbox.h`, `graphics.c`, `tb_private.h` meanwhile), built and spot-tested again, then written to the folder; every file matches the tested copy.

- **The Toolbox** (any program can use these): `TB_WINDOW_TERMINAL`, a terminal window: every key but the system key's shortcuts comes as `TB_EVENT_TYPED`, the bytes a terminal sends (`gs_key_terminal`), so Ctrl keys (Ctrl-Space too) never reach the menus. `tb_redraw_part` and `tb_painting_part`: a painter that draws every dot of its window has only the part that changed drawn and shown (each of the two pictures keeps its own out-of-date part); `tb_painting_part` also says which window is being painted, so one painter serves several. `TB_EVENT_LETTER`: a letter from a system program the Toolbox doesn't know, in the app's letterbox. Changed: `toolbox.h`, `tb_private.h`, `graphics.c`, `event.c`, `window.c`.
- **GS/Term** (`gsterm.c`, "In windows"): one per person, a window per shell. The terminal code is unchanged; each shell keeps its own copy of the terminal's state (`struct term`, listed once in `TERM_STATE`), swapped in while it's worked on. Menus Shell (New Shell, Close Shell) and Edit (Paste), with the system key's N, W and V; the Toolbox's Window menu lists the shells and zooms (the system key and M). Ctrl-N brings the next shell's window forward. The letter cache keys letters by their drawn size, so windows of different sizes don't mix them. CLI mode's whole-screen path is untouched.
- **Login**: starts GS/Term once with `--window N...` and hands it each shell after that (`GSTERM_SHOW`, new `gsterm.h`; libgs `gs_app_box_name_for`); retries a letter until its letterbox is open; if GS/Term ends with shells open, starts it again (it stops trying after three quick ends).
- **Kernel**: `GS_CONSOLE_CLOSE` is allowed for the person's program holding the console's window, so closing a window closes its shell. No new call.
- **Tested** (`build/gsterm-tb/bit1-tests.tgz`): `term` opens a window; `catalog` with icons; Ctrl-W and Ctrl-Space at a prompt go to the shell (the window stays, no menu bar); GS Edit inside, with its own Ctrl-S and Ctrl-Q; Ctrl-E opens Shell 3; Ctrl-N brings Shell 2 forward; the system key and N opens Shell 4; the system key and M zooms it to the screen and back; Ctrl-T opens Task Manager; the system key and W closes the front shell; the close box closes its shell; `exit` closes the window and, with none left, GS/Term ends; reopening at login brings the windows back. CLI mode: as before (full screen, Ctrl-E, Ctrl-N with the record played back). The 27 Toolbox text runs: every one `rc=0`, nothing on stderr, byte for byte the same as before the change.
- **Test tools:** the Toolbox text runs need `build/test-tools/host/gstub.c`'s new stand-ins (`tbg_typed`, `tbg_next_letter`; added), `stub.c`'s `gs_log_warning` (added), and `build-mac.sh` now leaves out the GPU session's new `toolbox/gpu.c` (it needs Foundry). Old copies kept as `*.before-gsterm-tb` and `build-mac.sh.bak`. Note: QEMU's `sendkey` plays queued keys out at about 0.3 seconds each, so wait that long a key before a screenshot (`desk.py` in the tests now does).
- **Not tested:** on the Mac (hvf, 2560 by 1440); Paste in a window (the code is the old one, moved); resizing with the grip (zoom was tested, which goes the same way); GS/Term crashing and coming back.
- **Known:** each GS Term window's place is the window server's, so a new one cascades; the GS Term app still has the default icon. Next: bit 2, the window server's full-screen windows.

**Bit 2, full-screen windows: decisions.**

- **Question 108: where a full-screen window sits** (Paul's choice A, 7 Dec 2026): an ordinary window with no frame, covering the screen and the menu bar. It stacks like any other: brought forward (a click, Ctrl-N, the Window menu) it covers the rest; another window brought forward sits over it, with its menu bar. In CLI mode `open gsedit` opens over the shell; Ctrl-N to the next shell covers it, and the Window menu or Task Manager brings it back. Games the same. Chosen over always at the back, like a backdrop (B: a full-screen game would have windows floating over it) and always on top (C: GS Edit would open hidden behind the shell in CLI mode).
- **Question 109: how a window becomes full-screen** (Paul's answer, 7 Dec 2026): A, a flag when it's made (CLI mode's shells start full-screen) or switched later with a Toolbox call; switching back puts it where it was, at the size it was, as zoom does. **Plus Paul's addition: a third box in the title bar that makes the window full-screen, with a new little icon of its own.** Chosen over only when made (B) and full-screen as a step of the zoom (C).
- **Question 110: which windows get the full-screen box** (Paul's choice A, 7 Dec 2026): every window that can zoom (the zoom box's rule, question 42): ordinary resizable windows; not dialogs, alerts, floating windows or `TB_WINDOW_FIXED_SIZE` ones. Programs do nothing: a Toolbox window fills the screen as it does when zoomed. Chosen over only windows whose program asks (B) and every window, fixed-size ones centred on black (C).
- **Question 111: leaving full-screen** (Paul's choice C, 7 Dec 2026): with the pointer resting at the top edge, the window's own title bar slides down over it; pressing its full-screen box takes the window back where it was, at the size it was (Paul: "you press the button and it takes you back"). Also, for the keyboard: Full Screen in the Window menu, ticked while on, with the system key and Return (Ctrl-Option-Return on a Mac; F would clash with Find); the system key and Space still brings the menu bar up over it. Chosen over keys and the Window menu only (A) and the menu bar sliding down instead (B).
- **Question 112: the full-screen box's icon** (Paul's choice A, 7 Dec 2026): a box filled to its edges, zoom's big brother (zoom has a small box in its corner), in the rainbow's blue, just left of the zoom box: close, full-screen and zoom are red, blue and green. While full-screen, the box in the slid-down title bar shows its inner box smaller, as a hint that it takes the window back (Paul, 11 Dec 2026: a theme's optional `restore` piece; Soft and Keys have one). Chosen over four corners pointing out (B) and a little screen with its bar (C).

**Bit 2 built (7 Dec 2026): full-screen windows.** Merged into Paul's folder (~21:35), not committed, waiting for Paul's hand test. Patch, tests and screenshots in `build/gsterm-tb/` (`bit2.patch`, `bit2-tests.tgz`). Built and tested in the cloud workspace on your folder plus bit 1, then applied to a fresh copy (another session had changed `toolbox.h` meanwhile), built and spot-tested, then written to the folder; every file matches the tested copy.

- **Window server** (`windowserver.c`): a window's `full_screen`, with its place and size before. Full-screen: at 0, 0, the whole screen, no title, info or key bar, no glow, square corners, no grip; dots past the program's picture (the screen isn't whole steps) take its edge's colour. While one is in front the bar is hidden and its area belongs to the window; the system key and Space opens the bar over it, and closing the menu hides it again. The blue box (question 112) sits left of the zoom box, the right pinstripes ending before it; it switches at once, as the zoom box does. Within 4 points of the top, the title bar comes down after 250 ms, or immediately on a quick upward push within 12 points of the top; it also arms if the pointer is already there on entering full screen. It slides over the content in 200 ms, easing out, without overshoot; the menu bar stays hidden. The bar stays while the pointer is on it or within 8 points below it; after 200 ms further away it slides up in 140 ms, easing in. A front-window change or opening a menu removes it at once. It re-arms after the pointer leaves and returns to the top. The bar spans the screen, with close and the blue box (smaller inner box), no zoom. The system key and Return switches the front window. Zoom, the grip and dragging do nothing while full-screen; Windows.ini keeps the size before. Both the CPU and the GPU drawing paths draw it (the GPU path not tested: the cloud QEMU has no 3D).
- **Messages:** `WINDOWSERVER_FULL_SCREEN` (42, `struct ws_full_screen`, libgs `gs_window_full_screen`); the program gets `WS_RESIZED` and `WS_FULL_SCREEN` (21, code 1 on, 0 off).
- **Toolbox:** `TB_WINDOW_FULL_SCREEN` (starts full-screen, asked for once its rules are sent), `tb_set_full_screen` (desktop only, like the others), `tb_window_full_screen`; the Window menu has Zoom then Full Screen, ticked while on, with Zoom greyed.
- **Title-bar repair (7 Dec 2026):** built in a separate copy. QEMU at 1280 by 800 on a throwaway disk showed the title bar down, held in the grace area, and gone after moving away; captures and Toolbox comparisons are in `build/full-screen-peek-codex/`. With the pointer already at the top, the title bar appeared on entering full screen; the system key and Return switched full screen both ways. The 27 Toolbox text runs matched the base byte for byte, with no errors. A follow-up check used the Mac’s 3D QEMU; see the title-bar follow-up below.
- **Title-bar follow-up:** a fast upward push now starts the slide within 12 points of the top, so it does not depend on an exact edge event from the emulator. The first animation redraw waits for movement instead of spending a GPU frame drawing the unchanged position. The GPU keeps a pre-drawn title strip and moves it on the GPU; the CPU path still draws it normally. On 3D QEMU, a synthetic push to 8 points from the top opened the bar and captures showed intermediate slide positions. The Mac’s actual pointer and the perceived smoothness still need Paul’s hand test.
- **Tested** (`bit2-tests.tgz`): a GS Term window's blue box; the shell full-screen with `catalog`; the system key and Space opening the bar over it; the title bar sliding down at the top edge and back up; Task Manager (Ctrl-T) opening over the full-screen shell with its bar; the slid-down blue box taking it back; the system key and Return both ways; Full Screen from the Window menu, ticked, with Zoom greyed. The 27 Toolbox text runs: all `rc=0`, nothing on stderr, byte for byte the same (`gstub.c` has a stand-in for `tbg_full_screen`).
- **Not tested:** the GPU path; the Mac (hvf, 2560 by 1440); `TB_WINDOW_FULL_SCREEN` at creation (bit 3 uses it); a full-screen game. Next: bit 3, CLI mode on the window server.

**Bit 3: decisions.**

- **Question 113: Ctrl-T in CLI mode on the screen** (Paul's choice A, 7 Dec 2026): the Task Manager window, over the full-screen shell, as on the desktop (question 104); Ctrl-T on the serial line still pops up the text menu, so taskmenu must know where the key came from. Chosen over the text pop-up inside the shell's window, as today (B).
- **Question 114: the screen saver in CLI mode** (Paul's choice A, 7 Dec 2026): the same as the desktop: it starts after the person's idle time and waking it asks for the password; shells and programs carry on underneath. Chosen over no saver, as today (B) and a saver with no lock (C).
- **Question 115: the system's own lines in CLI mode** (Paul's choice A, 7 Dec 2026): console 0's lines (red errors, "Logged out.") go to the system log only (Log Viewer), as on the desktop; the serial line still shows them. A person's program never reads the system's console (question 89). Chosen over Note alerts for the important ones (B, possible later) and a read-only System window (C).

**Bit 3 built (7 Dec 2026): CLI mode on the window server.** Merged into Paul's folder (~22:00), not committed, waiting for Paul's hand test (`build/gsterm-tb/bit3.patch`, `bit3-tests.tgz`).

- **Login:** with a screen, both modes are a session on the window server (`WINDOWSERVER_DESKTOP`, so the screen saver and its lock come to CLI mode, question 114). CLI mode starts no Scout and reopens nothing; every shell, the first one too, gets a GS/Term window, GS/Term started with `--cli`. Task Manager is `taskmenu --desktop` in both: Ctrl-T on the screen opens its window, Ctrl-T on the serial line pops up the text menu (taskmenu already tells them apart, `GS_HOTKEY_SCREEN` and `GS_HOTKEY_SERIAL`). If GS/Term can't run (three quick ends), the serial line talks again. Login no longer names a terminal (`name_terminal` gone).
- **GS/Term `--cli`:** its windows start full-screen (`TB_WINDOW_FULL_SCREEN`) and are laid out as CLI mode always was: Ada.64 Mono at 26 points, as many cells as fit, in the middle, so programs see the same rows and columns. Everything else is the windows' code: Ctrl-N brings the next shell's window forward (no record played back: each window keeps its own), Ctrl-E opens one, Paste is the system key and V (Edit > Paste). Taken out of full-screen by its title bar's blue box, a CLI shell keeps the CLI look in a framed window.
- **Tested** (QEMU, a CLI-mode disk at 1280 by 800): the look after login as before; `catalog`; Ctrl-E (Shell 2, full-screen) and Ctrl-N back with its text kept; Ctrl-T on the screen opening Task Manager over the shell; `open gsedit notes.txt` opening GS Edit over it, the system key and Q quitting it; `logout` back to the login screen; Ctrl-T over serial popping up "GS/OS 64 Tasks" with the screen untouched. Desktop mode as before (`term`, Ctrl-E).
- **Not tested:** the Mac (hvf, 2560 by 1440: the rows and columns should match today's); the screen saver in CLI mode (it's the desktop's, unchanged); GS BASIC's pictures and 40 columns in a full-screen window (the same code as in a desktop GS Term window).
- **Known:** for a moment at login the desktop picture shows before the first shell's window covers it; a CLI shell window is a framed window for a frame before it goes full-screen. The old screen-borrowing CLI GS/Term (`gsterm` with no arguments, `WINDOWSERVER_SHOW_PICTURE` and the rest) is unused now: bit 5 takes it out. Next: bit 4, the Shells tab.
- **Paul's note (7 Dec 2026): Ctrl never works the GUI.** "This is why I have always wanted a separation between Ctrl and Ctrl-Option/Command": the desktop's Toolbox still quit System Settings on Ctrl-Q. **Fixed, merged into Paul's folder (~21:45), not committed** (`build/gsterm-tb/ctrl.patch`): on the desktop a plain Ctrl key goes to the program as an ordinary key (`TBX_PLAIN_CTRL`; TB_EVENT_KEY, its control code), passing by the menus and the controls, so menu shortcuts, Cut, Copy and Paste in fields and so on need the system key (Ctrl-Option or Command on a Mac); Ctrl-Space no longer opens the bar there (the system key and Space does). In text (a terminal) nothing changes. Key bars on the desktop draw each "^" as the tiny badge, as menus show shortcuts (`badged_words` in the window server), so a program's "^S Save" reads as the system key and S there and as Ctrl-S in text. Tested in QEMU: Ctrl-Q and Ctrl-Space do nothing in System Settings and GS Edit on the desktop; the system key and Q quits (GS Edit asks to save); the key bar shows badges. The 27 Toolbox text runs: the same byte for byte. Changed: `toolbox/graphics.c`, `event.c`, `tb_private.h`, `system/windowserver.c`.

**Bit 4: the Shells tab.**

- **Question 116: how Return on the Shells tab brings a shell forward** (Paul, 7 Dec 2026: "I just don't want it to be the odd one out"): the way every app's window comes forward, `open`'s hand-over. A shell is opened in GS/Term as a file is in GS Edit, by its words: "open GS/Term for shell 3" is `--shell=3`. Login and the Shells tab both use it; GS/Term's own letter (`GSTERM_SHOW`, `TB_EVENT_LETTER`) goes. Chosen over Task Manager posting GS/Term's own letter (B: GS/Term stays a special case) and over GS/Term following the kernel's front console (the handover's plan: it misses Return on the shell already in front when GS Edit covers it). Why it was different: in bit 1 the hand-over could only carry files, so login kept its older private letter.

**Bit 4 built (7 Dec 2026): the Shells tab.** Merged into Paul's folder (~22:35), not committed, waiting for Paul's hand test (`build/gsterm-tb/bit4.patch`, `bit4-tests.tgz`). Built and tested in the cloud workspace, then applied to a fresh copy (the GPU session had changed `toolbox.h`, `tb_private.h`, `event.c`, `graphics.c` and `windowserver.c` meanwhile), built and tested again, then written to the folder; every file matches the tested copy.

- **The hand-over carries words** (libgs `handover.c`, `gs.h`): words starting with `-` go first, in a letter of their own (`GS_HANDOVER_WORDS`); the Toolbox gives each as `TB_EVENT_OPTION` (the word in `path`), before any files. Apps that don't know a word ignore it, so `open gsedit -x notes.txt` behaves as before. New `gs_hand_to_running(path, argc, argv)`: hands argv to the copy already running, or `GS_ERR_NOT_FOUND`; `gs_spawn_on_desktop` now uses it.
- **GS/Term:** takes `--shell=N` from argv or the hand-over (`gsterm.h`, `GSTERM_SHELL`): opens that shell's window, or brings it forward and switches the kernel's front console, so the serial line and Ctrl-T follow.
- **Login:** starts GS/Term with `--window --shell=N...` (`--cli` in CLI mode) and hands it each new shell with `gs_hand_over`. N on the Shells tab already worked this way (login opens the shell and hands it over).
- **Task Manager:** Return on the Shells tab hands the running GS/Term `--shell=N`, the same in both modes; with no GS/Term (no screen) the console comes to the front, as before.
- **Found and fixed: news from before an asking.** When Task Manager closed, the window server's "Shell 3 is in front now" could reach GS/Term just after it had asked for Shell 2, and the Toolbox followed the older news, so Shell 3 stayed in front (seen in QEMU, about one time in two). Any app bringing a window forward as another program's window closed could hit it. The Toolbox now keeps the window it asked for until the answer comes, and doesn't follow the window server's own news for another window meanwhile (it asks again, once). For that, the window server now answers every asking: when the window is already in front, and when a dialog is up (the dialog comes forward instead, as for a click). Changed: `toolbox/graphics.c`, `system/windowserver.c`.
- **Tested** (QEMU, 1280 by 800): on the desktop, Shells 2 and 3 in windows, the system key and T, Shells tab, Shell 2, Return: Shell 2's window in front. CLI mode: Shell 2 (full-screen) covered by GS Edit, the system key and T, Return on Shell 2 (already the kernel's front): it came forward over GS Edit; then Ctrl-T in it and Return on Shell 1: Shell 1 in front. The 27 Toolbox text runs: all `rc=0`, nothing on stderr, byte for byte the same (`gstub.c`: `tbg_next_open` now gives an int, `tbg_next_letter` gone, and a stand-in for the GPU session's new `tbgpu_frame`; old copy `gstub.c.before-shells-tab`).
- **Not tested:** the Mac (hvf, 2560 by 1440); Return from Ctrl-T's text menu on the serial line in a session with a screen (the code is the same: it now also brings the window forward on the screen); a refused asking with a dialog up.
- Note: over GS Edit in CLI mode, Ctrl-T is GS Edit's key (Paul's rule: Ctrl is the terminal's), so Task Manager there is the system key and T.

**Bit 5: clean-up.**

- **Question 117: "This needs the desktop."** (Paul, 7 Dec 2026): the serial line becomes a safe mode, chosen by holding the system key and Esc (Ctrl-Option-Esc, Command-Esc) while GS/OS starts, and isn't needed in normal running. The note stays for text, where it can still show: that's safe mode, and a computer with no screen. It can't show on the screen any more, where everything is the desktop. Safe mode is a piece of its own, planned after this clean-up (Paul's choice), one question at a time.

**Bit 5 built (7 Dec 2026): clean-up.** Merged into Paul's folder (~22:50), not committed, waiting for Paul's hand test (`build/gsterm-tb/bit5.patch`, `bit5-tests.tgz`). Built and tested on a fresh copy of the folder; every file written matches the tested copy. About 400 lines gone.

- **GS/Term:** the old CLI path (with no arguments it borrowed the whole screen as a picture) is gone; `gsterm` is only the windows now (`--window`, or `--cli` for full-screen), started by login. Its header says what it is today.
- **Window server:** lending the screen as a picture (`WINDOWSERVER_SHOW_PICTURE`, `_PICTURE_SHOW`, `_PICTURE_SHOWN`, `WINDOWSERVER_PASTE`, `WINDOWSERVER_TERMINAL`) and typing keys into the front console (`WINDOWSERVER_TYPE_KEYS`, `terminal_bytes`, `type_into_console`: the Toolbox's `gs_key_terminal` does that now) are gone. Lending the screen stays for the login screen and the screen savers, which take keys and clicks as letters; `gs_borrow_screen` lost its `how` and the message its `how` and `share`. Numbers 37 to 40 are marked as not to be used again.
- **libgs:** `gs_borrow_picture`, `gs_show_picture`, `gs_picture_pastes` and `gs_console_mirror` (the screen's copy) gone.
- **Kernel** (`console.c`): the screen's copy (`GS_CONSOLE_MIRROR` without a console: now `GS_ERR_BAD_CALL`) and `GS_CONSOLE_TERMINAL` (18, marked not to be used again) gone; each window's own copy is unchanged. `GS_CONSOLE_TYPE` into the front console and `GS_CONSOLE_SET_SIZE` for the screen are now the system's only.
- **Tested** (QEMU, 1280 by 800): the login screen at start; CLI mode (the look, `catalog`, Ctrl-E, `help`, Ctrl-N, Ctrl-T over serial popping up "GS/OS 64 Tasks", `logout` back to the login screen); the desktop (`term`, Ctrl-E, Task Manager's Shells tab, Return). The Toolbox wasn't changed, so the 27 text runs weren't run again.
- **Not tested:** the screen saver (it borrows the screen the same way as the login screen, which was tested); the Mac.

**Bit 1 built (7 Dec 2026), merged, not committed:** `System/Utilities/Control Panel` (made by the Makefile; older disks have Defrag and System Settings moved into it with `mkvol move`, keeping their ids); the name lists, Tab, `help` and `gs_app_for_type` read it as part of `System/Utilities` (`gs_names_where.control_panel`; mkvol's System/Names too); the icon, in `System/Icons` and picked by `gs_item_icon`. Changed: `Makefile`, `tools/icons.py`, `tools/mkvol.c`, `disk/icons/standard.txt` and the new `folder-control-panel.svg`, `lib/icons.c`, `lib/names.c`, `include/names.h`, `commands/help.c`. No kernel change. Tested (`build/stage8-bit1/`): a fresh disk and an older one updated (Defrag kept its id; `mkvol index` clean); Scout's Apps view shows Control Panel, as a list and as icons; inside it, Defrag and System Settings; `help` lists both; `open settings` opened System Settings.

## Safe mode (7 Dec 2026)

Planned one question at a time (question 117: hold the system key and Esc, Ctrl-Option-Esc or Command-Esc, while GS/OS starts, and it starts on the serial line, in text).

- **Question 118: where the held keys are seen** (Paul's choice A, 7 Dec 2026: "the kernel, as that is the first thing that kicks off"): the kernel. Until a program opens the input, it watches the keys coming in; the system key and Esc down together set a safe mode flag, which init asks for before starting login and the window server. Seen anywhere in start-up, from the keyboard driver starting. Chosen over the window server checking its first events (B: late, after the startup screen) and over the startup screen opening the input itself (C: only one program owns the input). Checked in QEMU (7 Dec 2026): keys held before the guest starts aren't seen (virtio-input only reports changes); keys pressed once the kernel's "Keyboard and pointer" line is out are, with Command or Ctrl-Option. Found then: with no program owning the input, the kernel drops events rather than queueing them, and init starts `System/Startup` about 35 ms after the heartbeat starts, far too soon to ask (question 122).
- **Question 122: when start-up decides** (Paul's choice B, 7 Dec 2026): late, at the startup screen's fade. The keys can go down any time while the startup screen, the bar and the chime are on. `System/Startup`, login and the window server start after the fade (in safe mode, only login); the bar counts what comes before it. Chosen over a short wait early on (A: every start slower, a short window) and over starting things as now and stopping the Startup items if safe mode is seen (C: they'd run briefly).

**Bits 1 and 2 built (7 Dec 2026).** Merged into Paul's folder (~23:35), not committed, waiting for Paul's hand test (`build/safemode/safe.patch`, `tests.tgz`, `safe-mode-note.png`). Built and tested in the cloud workspace; the folder's files matched the base before merging, and every file written matches the tested copy.

- **Kernel** (`input.c`): while nobody has the input open, it watches the keys it drops; the system key (either one), or Ctrl and Option together, down with Esc means safe mode. New `GS_INPUT_SAFE_MODE` (5), system only: the first asking decides, and opening the input decides too, so later presses never count. When safe mode is decided it prints "!! Safe mode: the system key and Esc were held" (to serial and the log). libgs `gs_safe_mode()`.
- **bootscreen** asks just before its fade, which decides it. In safe mode, no fade: the line "Safe mode: GS/OS 64 is on the serial line." under the bar, the cursor left on, and the screen left as it is.
- **init:** only the name list counts on the bar now; once bootscreen ends it asks, then starts `System/Startup`, login and the window server (in safe mode, only login). The login screen already waited for the fade, so start-up takes as long as before.
- **login:** in safe mode no login screen (the serial line stays loud with "User:"), first-time setup on serial, and a session is text only (no GS/Term windows, taskmenu `--wait`). Also skips the person's own `Startup` folder (question 123: A).
- **Tested** (QEMU, 1280 by 800, a Desktop-mode disk): Command-Esc and Ctrl-Option-Esc pressed during start-up and let go after a second: the note on screen, "Safe mode" on serial, login there, and `addo tasks` shows no tidy, logkeeper or window server. A normal start: the login screen as before; tidy, logkeeper and the window server running. Earlier: the system key alone isn't safe mode; keys held before the guest starts aren't seen. The Toolbox wasn't changed, so the 27 text runs weren't run.
- **Not tested:** the Mac (hvf, Cocoa's own handling of Command-Esc and Ctrl-Option-Esc), the chime with a sound card, a CLI-mode disk in safe mode.

- **Question 123: the person's own `Startup` folder** (Paul's choice A, 7 Dec 2026): skipped in safe mode too, as a Mac's safe mode skips login items: a broken item there could be why safe mode is needed. Chosen over starting them as normal (B).

**Bit 3 done (7 Dec 2026): docs.** README ("init", "Safe mode", Terminal), design-notes ("Start-up"), this section and the handover. Possible later: Restart in Safe Mode (question 121).
- **Question 119: the screen in safe mode** (Paul's choice A, 7 Dec 2026): the startup screen finishes, then shows a short line under the name ("Safe mode: GS/OS 64 is on the serial line."). The window server and the login screen don't start; the serial line stays loud, with the login there. Chosen over a black screen (B) and over starting the window server without the login screen (C: more running than safe mode should have).
- **Question 120: what else safe mode leaves out** (Paul's choice B, 7 Dec 2026): everything in `System/Startup` (today `tidy` and `logkeeper`, and anything added there later), as a Mac's safe mode skips extensions. musicshop still starts, so the chime plays. Known: without `logkeeper`, that start's log isn't kept in `System/Logs` (it's still in the kernel's ring). Chosen over leaving out only the screen side (A) and over leaving out musicshop too (C).
- **Question 121: other ways in** (Paul's choice A, 7 Dec 2026): only the keys for now. Possible later: Restart in Safe Mode in Special and `restart --safe` (a mark on the disk the kernel reads and clears). Chosen over that now (B) and over Esc typed on the serial line during start-up (C: a terminal's own Esc could start it by mistake).

**The plan** (7 Dec 2026): 1, the kernel spots the keys (watches the input queue until the window server opens it, says so in a start-up line, and answers a system-only question); 2, init and login act on it (no `System/Startup`, no window server, no login screen, the serial line loud) and the startup screen shows the note; 3, docs and the hand-test list.

## Still to decide

Asked one at a time, before the stage that needs them.

**Stage 1**
- None left. 1080p for now; choosing 720p becomes a Display panel setting later.

**Later stages**
- The CLI on screen: **the terminal emulator is settled: our own (GS/Term, stage 5, built 5 Dec 2026).** Sharing the screen: settled 6 Dec 2026 (stage 6): CLI mode lends the whole screen to GS/Term as now; Desktop mode shows GS/Term in a window. It needed a terminal emulator (to understand the escape codes our programs send: colours, cursor moves, the size question). Options to weigh then: our own small one, the parsing part of cterm (github.com/uint23/cterm, ISC licence, a whole X11 app with BDF fonts only), or libvterm. Not needed for stage 1: the text login stays in the Mac's Terminal
- The Toolbox's graphics back end: how text cells become pixels
- **Screen size setting** (Paul, 8 Dec 2026; live resizing above stays parked). The computer's `screen size` in `System/Settings/System Settings.ini`: 1080p (1920 by 1080 dots), 2K (2560 by 1440) or 4K (3840 by 2160), for everyone. The kernel finds the display early (`screen_find`, the GPU needs it) and starts the screen once the disk is mounted (`screen_start`), at the setting's size, so QEMU's window follows GS/OS and a dragged window is never remembered. With no setting, the display's own size as before. **Always sharp:** dots per point come from the machine (`hal_config_text("dots-per-point")`, QEMU's fw_cfg `opt/gsos/dots-per-point`; the Makefile says 2 on a Mac, `make run DOTS=1` to try 1), so every size is drawn at Retina sharpness and the same physical size: a bigger screen has more room. With nothing said, 2 from 2560 by 1440 up, as before. On a Mac: 1080p is a 960 by 540 point window, 2K 1280 by 720, 4K 1920 by 1080. **Changing it:** `screensize [1080p | 2K | 4K]` (needs admin on: `addo screensize 2K`), or System Settings' Display panel, whose Save runs `addo screensize`, so the system's password box asks; it counts from the next restart. **Text Size and Pointer Size** (Paul, 8 Dec 2026; each person's own, in System Settings' Display panel, `text size` and `pointer size` in their `System Settings.ini`). Text Size is Normal, Large or Larger: 1, 1.25 or 1.5 times. Ink canvases have a `zoom` (`ink_dots(c)` is scale times zoom); the graphics Toolbox lays out in its own points as always (cells of 8 by 16) and draws them zoomed, so a cell is 8 by 16, 10 by 20 or 12 by 24 real points, whole and sharp at each. It changes between its own and real points only where it meets the window server (`TBX_CW`, `TBX_CH`, `tbx_real`, `own()` in graphics.c: window sizes, size steps, text areas, strips, events, the desktop layer, the drag picture). Programs' own painters get the zoomed canvas too (Scout's icons grow); games' GPU painters don't yet. Apps read it when they start. The window server scales its frame, bars, menus and their words (`wz`) at once on Save; the menu bar keeps its 24-point height (the Toolbox and Scout lay out round it). Pointer Size is Normal or Large (1.4 times, the most that fits the display's 64-dot pointer at 2 dots a point); the drag badges keep their size. Tested in QEMU (CPU drawing): System Settings and Scout's desktop at Normal, Large and Larger, and clicks at Large. **Known:** at Larger on a 2K screen (720 points tall) System Settings is taller than the screen, so its foot is cut off; Larger suits 4K.
- **The screen follows the window (Paul's choice, 5 Dec 2026: C, for later, around the windows stage).** When the QEMU window (or a monitor) changes size, GS/OS changes its own screen size to match, as a desktop app does, so nothing is ever stretched. Why: resizing QEMU's Mac window stretches the picture, and QEMU's own pointer layer isn't rescaled (a QEMU fault: it sizes the pointer only when it's sent; restarting GS/OS fixes it), and GS/Term shows odd things when stretched. Needs: the display telling GS/OS its new size (virtio-gpu's display event; checked on the Mac first), the screen changing size while programs run, and every program that draws coping with that. Chosen over leaving it as QEMU's bug and over only re-sending the pointer.

**Safe mode** (Paul, 7 Dec 2026, question 117): decided and built, see "Safe mode" above (questions 118 to 123): hold the system key and Esc (Ctrl-Option-Esc, Command-Esc) while GS/OS starts, and it starts on the serial line, in text. In normal running the serial line isn't needed.

## Not doing (for now)

- **3D graphics.** Parked; see above.
- The QEMU test of safe saving (in `testing.md`) stays open until Paul asks.

## Desktop pictures and screen savers (7 Dec 2026, built)

Two new settings, in System Settings' new **Desktop** panel. Design and messages: `windowserver.h`, "The desktop picture and the screen saver".

**Paul's choices:**
- **The window server draws the desktop picture**, once, into a copy the size of the screen ("cover": fills the screen, cropped to keep its shape). The desktop is drawn from that copy, so the 50 ms Ink takes to draw an SVG happens only when the picture or the screen size changes.
- **Each screen saver is its own small system program** in `System/Screen Savers`, started by the window server after the idle time. It borrows the screen like the login screen does.
- **Waking always asks for the password.** Login checks it (it stays the only password checker).
- **Idle time:** a drop-down of 1, 2, 5, 10, 15 or 30 minutes, or Never. **5 minutes** by default.

**Settings** (each person's `System Settings.ini`, names in `settings.h`):
- `desktop picture = Ribbon` (a name in `System/Pictures/Desktop`, or `None`)
- `screen saver = Tiny People` (a name in `System/Screen Savers`, or `None`)
- `screen saver after = 5` (minutes; 0 never)
- Ribbon and Tiny People are placeholder defaults until Paul picks.

**The pictures:** ten SVGs at 1920 by 1080 in `disk/backgrounds`, drawn by `tools/backgrounds.py` (Python's own library), named by their `aria-label`: Rainbow Sunset, Ribbon, Night Shift, Floppy Shower, Circuit Board, Ringed Planets, Desktop Quilt, Rolling Hills, Clockwork, Deep Sea. Only what Ink's SVG reader draws (no gradients, text or dashes). All ten checked with Ink's own reader on Linux under the address checker, and compared with cairosvg (mean difference at most 0.21 out of 255).

**The desktop layer is see-through now.** Scout's desktop layer used to be cleared to the dark grey. The Toolbox now clears it to nothing (`clear` in `graphics_draw.c`), and Ink's drawing on clear dots leaves them premultiplied, so the window server lays the layer over the picture (`draw_inside`). Icon names on the desktop get a see-through dark tag so they read over any picture.

**How a screen saver runs:**
1. The window server notes the time of every key, click and move. With a desktop session, nothing lent, no drag and no key held, it sleeps until the idle time is up, then starts `System/Screen Savers/<name>` with the person's name.
2. The saver borrows the screen with its letterbox `screensaver`; the pointer is hidden. The desktop is still on the screen, so savers play on top of it.
3. From then the desktop is **locked**. A key, click or a move of 12 points brings up the password box. Return posts `LOGIN_UNLOCK` to login, which answers `LOGIN_OK` or `LOGIN_WRONG` (after a second, as on serial) to the saver, and on a right one posts `WINDOWSERVER_UNLOCKED` to the window server.
4. If the saver ends while still locked (a crash, or stopped), the window server starts it again. After three quick ends in a row it gives up and unlocks, with a red line on the system console.
5. When the session ends, the window server posts `SCREENSAVER_STOP` and the saver ends.

New messages: `WINDOWSERVER_SETTINGS` (33, System Settings: read my settings again), `WINDOWSERVER_SAVER_NOW` (34, the Try It Now button), `WINDOWSERVER_UNLOCKED` (35, login only), `LOGIN_UNLOCK` (14).

**The saver kit** (`userland/savers/saver.c`, `saver.h`): borrowing the screen, a copy of the desktop (the base), 30 frames a second, the password box. Each saver gives `saver_start`, `saver_update` and `saver_draw`. Lasting changes go into the base; moving things are drawn on the screen each frame; only the areas touched are sent to the display. The Makefile builds each `.c` in `userland/savers` (but `saver.c`) with the kit, and puts it in `System/Screen Savers` under the name on its `name =` comment line.

**The four savers** (reworked the same night after Paul's notes: each must keep the whole screen changing, against burn-in):
- **Tiny People** (`tinypeople.c`): the desktop dims, and a cut-away house shows the crew who make GS/OS work. One turns the crank for the cogs, one pulls the switchboard levers, one stokes the boiler with bits, one paints the big screen, one pedals the power bike, one stacks files off the conveyor into the disk, and a runner carries letters up and down the ladder between the letterboxes. Rainbow smoke from the chimney. The whole house drifts slowly round the screen. The launch crew on the roof send rockets looping round the screen with rainbow trails; each blows a crater in the desktop, and after 28 the desktop is painted back in a sweep.
- **Munchers** (`munchers.c`): Solitaire's gorilla, wisp and alien eat the desktop a bite at a time, crumbs flying in its colours. When it's nearly gone they sit back, happy, and it grows back bite by bite.
- **Ratbags** (`ratbags_saver.c`; it was Rat Race): brick floors and ladders go up over the dimmed desktop. The Ratbags mouse chases cheese with the rats after it; it gnaws holes to trap them (and hops over its own), a trapped rat goes home when the hole knits back, and the cat strolls along a floor now and then. Anyone going back and forth without getting anywhere wanders off somewhere else for a bit (the mouse used to get stuck by a hole). One rat at a time gets loose all over the desktop, gnawing holes and running off with chunks of it to drop somewhere else, until the cat chases it off the screen. Every 80 seconds the house comes down and a new one goes up in a different shape. Uses the game's own sprites (`apps/ratbags/art.h`); the cat is new. The Makefile takes the old Rat Race off older disks.
- **Brickie** (`brickie.c`): a crew of four builders (each in their own hat and vest) put up a brick wall fast, each on a scaffold as it rises, in a new place and size each time, over the dimmed desktop. They cheer; then the monster (our own: purple, one horn, orange spikes) stomps in, roars and smashes lumps out of it, bricks flying, while the crew run for it. It stomps off and the crew patch the holes. Every third visit it knocks the whole wall down, and the next one goes up somewhere else.

**Tested** (cloud workspace, QEMU 8.2, a test disk logged in on the screen at 1920 by 1080):
- The picture behind Scout's icons, and changed in System Settings shows at once.
- Each of the four savers starting after 1 minute idle, running, and drawn over different pictures; the reworked three again for up to 2 minutes each (the house drifting and rockets cratering; Ratbags' loose rat, cat chase and a new house; Brickie's build, smashes, patching and a knock-down and new wall).
- Waking: the box comes up; a wrong password shakes it and says so; the right one returns to the desktop.
- Try It Now starts the saver at once; unlocking returns to the desktop with System Settings still open.
- Built and run on the tree merged with the other session's work in progress (context menus, text areas).

**Not tested yet:** on Paul's Mac (2560 by 1440, 2 dots a point, hvf); a saver crashing while locked (the restart and the three-tries rule); logging out or shutting down from serial while locked; Never; the speed of the savers on the Mac.

**Known:**
- The house, the wall and the rats' floors are sized from the screen; on a very small screen they may crowd.
- The Munchers' bites show black, whatever the picture.
- Try It Now is greyed out with Screen Saver set to None.

## Switching modes, About and the version (8 Dec 2026)

**Paul's choices:**
- **A `desktop` command** switches CLI mode to the desktop, with Scout. Chosen over a `scout` command and over `open scout` switching by itself (Scout stays a file browser).
- **The badge menu switches back:** About GS/OS 64, a line, Switch to CLI (Switch to Desktop in CLI mode), a line, Log Out, Restart, Shut Down. The window server's menus already drew lines, so the Toolbox needed nothing new.
- **The version is major.minor.build stage**, such as 0.2.103 alpha. Major, minor and the stage are set by hand in `VERSION` when something big lands (the desktop made it 0.1; networking and Tinker 0.2). The build is the number of commits, counted by the Makefile into `build/include/gs_version.h`.

**How it works:** `desktop` and the badge item go to the window server (`gs_end_session(WS_END_DESKTOP)`, or the badge menu itself), which tells login `LOGIN_SWITCH_DESKTOP` or `LOGIN_SWITCH_CLI`, only for the session's own person. Login ends the session as Log Out does (programs are asked to quit, and a Cancel keeps it going), then starts it again in the other mode without the password. Start In doesn't change. About GS/OS 64 is `System/about`, started by login as the person. Scout waves (`System/Pictures/Scout.svg`, the videos' wave without the raised arm, which About draws swinging from the shoulder, two seconds in every four) beside the name, a rainbow, the version, memory, disk, screen, time running and tasks; then "Written by Nibble", the copyright and the licence, and the code from elsewhere. Licences... (or L) opens `System/Licences.txt`, which the Makefile builds from `NOTICES.md`, `LICENSE.md` and the full Apache 2.0 and LGPL 2.1 texts. OK, Return or Esc closes it. Its buttons are drawn by About itself, as a painter's window shows no Toolbox controls.

**Tested** (QEMU, 2560 by 1440, a fresh disk in Desktop mode): the badge menu with its lines; About showing "Version 0.2.103 alpha" and 512 MB; Switch to CLI (Oceanus quit and the full-screen shell came up); in CLI mode the badge menu (Ctrl-Alt-Space, Left) shows Switch to Desktop; `desktop` back to the desktop, Scout's icons and Oceanus reopened.

**Known:** `desktop` typed in Desktop mode says "Switching to the desktop..." and nothing happens (the window server ignores it). Not tried on the GPU QEMU.

## Tuck replaces zoom (10 Dec 2026)

Paul's choices. The green box no longer zooms: since the switcher came in, it puts the window away there. So it was renamed and redrawn. Never "minimise".

- **Name:** Tuck. The Window menu item is **Tuck Away** (the system key and M, as Zoom had).
- **Symbol:** a box with a filled bar along its bottom, in every style but Retro. Retro keeps the classic box-in-box look: an outlined flat strip sharing the box's bottom edge. Today's built-in frame is Retro, so that is what's drawn now. See `docs/appearance/appearance-styles.md`; the theme piece is `tuck` (`docs/theme-format-spec.md`).
- **Code:** in the window server `zoom()` is `tuck()`, `PART_ZOOM` is `PART_TUCK`, and `minimized` and the `minimize_` fields are `tucked`, `tucking` and `tuck_`. `WINDOWSERVER_ZOOM` is `WINDOWSERVER_TUCK` (still 22), and libgs's `gs_window_zoom` is `gs_window_tuck`. The Toolbox's `tbg_zoom` is `tbg_tuck`.
- **Zoom's leftovers removed:** the window server's `zoomed` and `your_` size (nothing set them any more), `zoom_w` and `zoom_h` in `struct ws_size_rules`, and the Toolbox's `tb_set_zoom_size` (it did nothing; Circuit Stack's one call came out).
- **Tested** in QEMU (TCG, 1920 by 1080, a throwaway disk in Desktop mode): the new symbol in Scout's title bar; Window > Tuck Away with the system key and M; clicking the tuck box puts the window into the switcher; clicking its icon there brings it back. Built with no warnings. Not tested on Paul's Mac, at 2x, or the Text Sizes.
- **The switcher's name in the code** (Paul, 10 Dec 2026: "switcher, that is our name for it"): "dock" became "switcher" everywhere in `windowserver.c` (`switcher_reveal`, `switcher_groups`, `SWITCHER_MS` and the rest, 215 places). Built with no warnings; tucking and bringing back tested again in QEMU.

## Title bars from a theme (10 Dec 2026)

Paul's choices: the first title bar theme is **Soft** (a plain bar, rounded boxes with a coloured ring and a pale tint), with a **plain title** (no glow: the glow looked blurry) and **the person's colour glowing under the window**, as before. Title bars and the frame first; pointers from themes after.

- **The theme:** `disk/themes/soft-title-bar.svg`, on the disk as `System/Themes/Title Bars/Soft`. Pieces: `bar`, `close`, `full` and `tuck` (normal, `hover`, `pressed`, `back`), the `title` sample (normal and `back`) and `frame` (normal and `back`, the back one a third as strong). The glow spreads 6 points, dropped 2, as the built-in one did: the window server redraws only that far round a window.
- **Setting:** `title bar theme` in System Settings.ini, Soft unless set; None draws the built-in frame (Retro's look, as it was). System Settings > Appearance has a Title Bars drop-down (row 10, under Mode). Saving tells the window server, which reads the theme again; Light or Dark and the person's colour count too.
- **The window server** (`windowserver.c`, "The title bar theme"): `read_bar_theme` reads it with the settings; a theme missing `bar`, `close`, `full`, `tuck`, `frame` or the `title` sample is refused whole and the System Log says why. `draw_frame` draws the bar, title and boxes from it; `draw_glow` draws the `frame` piece kept as dots (`ink_keep_piece`, once a scale, front and back), stretched to the window. The boxes go in the built-in 14-point slots, so clicks land as before. Held boxes use `pressed`; windows at the back use `back` (or the normal piece faded). The GPU path draws the same way; its copies are redrawn when the theme changes (`chrome_key`). Alerts keep their own look.
- **Not yet:** `hover` (the window server doesn't track the pointer over the boxes yet); the title's glow (Ink doesn't hand over a text sample's filters); Keys, Retro and Bare as theme files; pointers.
- **Not yet tested in QEMU.**

## Pointers from a theme (10 Dec 2026)

Paul's choice: Soft's pointers (designs board H), **edged in the person's colour**, as the window glow is, not always blue.

- **The theme:** `disk/themes/soft-pointers.svg`, on the disk as `System/Themes/Pointers/Soft`: `arrow`, `text`, `hand`, `wait`, `wait-hand-long` and `wait-hand-short`, each with its hot spot (the hands: their pivots).
- **Setting:** `pointer theme`, Soft unless set; None draws the built-in black pointers. Appearance has a Pointers drop-down (row 12). Picking a title bar style moves the pointers to the set of the same name, if there is one.
- **The window server** (`windowserver.c`, "The pointer theme"): `read_pointer_theme` reads it with the settings; a missing piece or hot spot refuses the whole theme (System Log). `make_pointer` draws the piece for the job into the display's 64-dot pointer, with its hot spot; a Large pointer shrinks a little if it wouldn't fit (Soft's arrow at 2x). The drag signs still go on the arrow.
- **Not yet:** the wait pointer. Its pieces are in the theme, but nothing shows it yet, and when it should show isn't decided. The ring uses the person's colour until it's animated.
- **Not yet tested in QEMU.**

## The wait pointer, and hover on the title bar boxes (10 Dec 2026)

Built while Paul was away; **when the watch shows is Claude's choice, for Paul to check.**

- **When:** over any window whose program hasn't read its letters for 2 seconds, as on a Mac. The watch goes as soon as the program catches up. Only the windows of the busy program show it; elsewhere the pointer is as normal.
- **How the window server knows:** with a letter to a window, at most once a second, it adds `WS_PING`. libgs (`gs_window_events`) answers every one with `WINDOWSERVER_PONG` (45) and keeps it from the program, so every program answers without any change of its own. A ping unanswered for 2 seconds (`BUSY_MS`) makes the program busy. A program that's just quiet gets no letters, so no pings, and never counts as busy.
- **The watch** (`themed_wait`): the theme's `wait` piece with its two hands turned about their pivots: the long hand once a second, the short once in 12 seconds; the ring steps through the six rainbow colours every quarter second (the theme is opened six times, `--wait` a different colour each). Drawn every 80 ms while it shows. Without a pointer theme the arrow stays.
- **Hover:** the front window's close, full-screen and tuck boxes use the theme's `hover` piece under the pointer (not while a box is held, or while dragging). Back windows' boxes don't light up.
- **Not yet tested in QEMU.** Test: Controls Lab's "Busy 5 s" button stops it answering for 5 seconds.

**Next, paused (10 Dec 2026):** the Keys title bar and pointers are drawn and ready to build: `docs/appearance/keys-title-bar-plan.md`.
