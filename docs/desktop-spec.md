# GS/OS 64 Desktop: specification

5 Dec 2026 · Draft 1: Phase 4 planning started. Paul's decisions so far are in (the screen, sizes and colours, who draws, how GS/OS starts); the rest are asked one at a time before each stage is coded.

Phase 4 brings GS/OS 64 a screen, a mouse and the desktop. It's built bit by bit, and every stage ends with something to see working in QEMU, with a screenshot.

## The rules

1. **The CLI keeps working exactly as now.** Text Toolbox programs (the task menu, `tbdemo`, GS/Edit) still work in text.
2. **Hardware code stays in the hardware layer** (`kernel/hal/qemu-virt/`), so the Pi 400 can have its own later.
3. **Root causes, not workarounds.**
4. **Build bit by bit.** Each stage is small and ends in QEMU.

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
- The window server is a program, not part of the kernel. Its name is still to decide.

### How GS/OS 64 starts

- **Always the same startup screen**, in every mode: dark, the disk badge in the centre, "GS/OS 64" beneath, a slim progress bar filling in the rainbow colours, and the boot chime (the bong).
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

## Stages

Paul's steer: start with the startup screen, then drop to text mode and log in through the shell as now. Then build up from there.

The build plan's steps 16 to 22 still all happen, but in a new order, because the graphical login now comes before windows. The step numbers are kept in brackets.

1. **Startup screen** (16): the virtio-gpu driver in the hardware layer, the screen interface, the startup screen with its progress bar. Then the text login on serial, exactly as now. QEMU gets a window; screenshots taken in the cloud workspace with QEMU's `screendump`.
2. **Our font** (16): inspired by the IIgs Shaston font, so "GS/OS 64" on the startup screen is in our own lettering.
3. **The boot chime** (21, brought forward): a sound driver in the hardware layer (QEMU's virtio sound device, if it plays on Paul's Mac) and an original chime.
4. **Keyboard and mouse** (17): QEMU's virtio input devices, in the hardware layer.
5. **Graphical login** (20, brought forward): round coloured user icons, a password box, Shut Down and Restart.
6. **CLI on the screen** (new): text mode drawn on the GS/OS screen in our font, so CLI mode works with a screen and no serial line. The serial line keeps working too.
7. **Windows** (18): title bars, auto-hide, scroll bars, and the Toolbox's graphics back end.
8. **Finder, menus, Bin and disk icons** (19).
9. **Control Panel, Task Manager and alerts** (20).
10. **The alert beep** (21).
11. **Packages** (22): mostly done already (APP folders with `package.info`).

## Still to decide

Asked one at a time, before the stage that needs them.

**Stage 1**
- How the size is chosen when there's a choice (720p or 1080p): a setting, or what the monitor says it prefers
- Who shows the startup screen, and what the progress bar measures
- How QEMU runs on the Mac: a window for the screen, with the serial line still in Terminal

**Later stages**
- The font: fixed width or proportional, which sizes, and how it's drawn and stored
- The chime: how it's made
- The graphical login's details
- The CLI on screen: size, colours, and how it shares the screen with the desktop
- The Toolbox's graphics back end: how text cells become pixels

## Not doing (for now)

- **3D graphics.** Parked; see above.
- The QEMU test of safe saving (in `handover.md`) stays open until Paul asks.
