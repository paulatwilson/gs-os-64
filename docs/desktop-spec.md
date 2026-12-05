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
- **Who may post** (Paul's choice): each letterbox says, when it's opened: anyone, the same user and the system (the default), or the system only. The kernel refuses anything else. `windowserver` takes post from anyone; `bootscreen` from the system only, so only init moves its bar.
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
  - Sizes are in points, so any size works. Starting sizes, to tune once we see them: desktop text about 13 points, the startup screen's "GS/OS 64" about 28. The fixed-width face's size is set with the CLI on screen (stage 5).
  - The source lives in the repo and the `.ttf` is built on the Mac with **fontTools** (a standard Python library, MIT licence); font editors such as FontForge can open the result.
  - Fonts live in `System/Fonts`, so more can be added.
  - **Reading fonts: stb_truetype plus a font checker of our own** (Paul's choice). stb_truetype (v1.26, Sean Barrett) is a single-file C library, public domain (or MIT), widely used. We supply the C functions it needs (memory, maths) through its macros.
    - Its header warns: "NO SECURITY GUARANTEE -- DO NOT USE THIS ON UNTRUSTED FONT FILES"; it does no range checking of the offsets in a file. With TrueType, fonts can come from anywhere, so this matters.
    - So **every font is checked before stb_truetype sees it**: the checker walks the file's tables and outlines and confirms every offset and length stays inside the file. A font that fails is refused, with a message, and the program carries on with the system font.
    - The plan is for stb_truetype to read each letter's outline (`stbtt_GetGlyphShape`) and Ink to fill it, so there's one way of filling smooth shapes. If Ink's letters look worse than stb_truetype's own filler, we'll look again.
    - No hinting (the extra instructions some fonts carry for tiny sizes); our own font won't need it.
    - Chosen over our own reader (around 1,000 lines) and over stb_truetype unchecked with admin-only fonts (one bad font could crash the window server).

### How GS/OS 64 starts

- **Always the same startup screen**, in every mode: dark, the disk badge in the centre, "GS/OS 64" beneath, a slim progress bar filling in the rainbow colours, and the boot chime (the bong).
- **Who shows it: `System/bootscreen`** (SYS, Paul's choice of name), the first thing init starts. It draws the badge, the name and the bar, and plays the chime. The bar moves as init works through its list: the start-up items, the name list, then login being ready. The kernel and the boot loader do no drawing.
  - Chosen over the kernel (drawing code in the kernel) and the boot loader (a second copy of the GPU driver, and its bar could only measure loading the kernel).
  - The screen is black for a moment before init starts; in QEMU, under a second.
- **The sequence** (Paul's design, like macOS):
  1. The logo comes up: the dark screen, the badge and "GS/OS 64".
  2. About a second later, the bong.
  3. The rainbow bar fills with real progress as GS/OS loads what it needs (start-up items, the name list, login ready). With little to load it's quick; it slows naturally as startup grows. No made-up minimum time.
  4. When loading is done, the screen fades to black. If the bong is still ringing, the fade waits for it to end, so the sound is never cut short.
  5. Then the login.
- **A fade** dims the whole picture a step at a time, about 30 steps over half a second.
- **In stage 1**, before the graphical login exists, the screen stays black after the fade and the text login is on serial, as now. Before sound exists (stage 2), the bong's place is simply skipped.
- **Then the login.** Graphical, once it's built.
- **After login, the user's mode decides:** CLI drops to text mode; Desktop goes on into the GUI.
- **CLI mode on a screen** draws its text on the GS/OS screen, in our font. This is a small terminal of our own. The Pi needs it anyway, since it has no Terminal window.

### Text login stays on the serial line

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

## Stages

Paul's steer: start with the startup screen, then drop to text mode and log in through the shell as now. Then build up from there.

The build plan's steps 16 to 22 still all happen, but in a new order, because the graphical login now comes before windows. The step numbers are kept in brackets.

1. **Startup screen and our font** (16): the virtio-gpu driver in the hardware layer, the screen interface, Ink, our font (inspired by the IIgs Shaston font), and the startup screen with the badge, "GS/OS 64" in our own lettering and the progress bar. Then the text login on serial, exactly as now. QEMU gets a window; screenshots taken in the cloud workspace with QEMU's `screendump`. The font was brought into this stage (Paul's choice), so the startup screen is complete from the start.
2. **The boot chime** (21, brought forward): a sound driver in the hardware layer (QEMU's virtio sound device, if it plays on Paul's Mac) and an original chime.
3. **Keyboard and mouse** (17): QEMU's virtio input devices, in the hardware layer.
4. **Graphical login** (20, brought forward): round coloured user icons, a password box, Shut Down and Restart.
5. **CLI on the screen** (new): text mode drawn on the GS/OS screen in our font, so CLI mode works with a screen and no serial line. The serial line keeps working too.
6. **Windows** (18): title bars, auto-hide, scroll bars, and the Toolbox's graphics back end.
7. **Finder, menus, Bin and disk icons** (19).
8. **Control Panel, Task Manager and alerts** (20).
9. **The alert beep** (21).
10. **Packages** (22): mostly done already (APP folders with `package.info`).

## Still to decide

Asked one at a time, before the stage that needs them.

**Stage 1**
- None left. 1080p for now; choosing 720p becomes a Display panel setting later.

**Later stages**
- The chime: how it's made
- The graphical login's details
- The CLI on screen: size, colours, and how it shares the screen with the desktop. It needs a terminal emulator (to understand the escape codes our programs send: colours, cursor moves, the size question). Options to weigh then: our own small one, the parsing part of cterm (github.com/uint23/cterm, ISC licence, a whole X11 app with BDF fonts only), or libvterm. Not needed for stage 1: the text login stays in the Mac's Terminal
- The Toolbox's graphics back end: how text cells become pixels

## Not doing (for now)

- **3D graphics.** Parked; see above.
- The QEMU test of safe saving (in `handover.md`) stays open until Paul asks.
