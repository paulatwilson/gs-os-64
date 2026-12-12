# GS/Bridge

Designed and built 12 Dec 2026. Status: step 1 (the clipboard, text) written and builds with no warnings. The device tree fix is tested. The clipboard round trip still needs testing on the Mac (it needs the Mac helper and a QEMU with the second port).

## Why

Copy and paste worked inside GS/OS (System/Scrap) but not with the Mac:

- `make paste` faked keypresses into QEMU. One way only, slow, and characters the keyboard layout can't type were lost.
- Nothing went from GS/OS to the Mac.
- The host channel (the second serial port and `tools/host-exchange`) was only used by Scout, admin only, one program at a time. The Scrap runs as the person, so it couldn't get in.

## Paul's choices

1. **The clipboards swap on copy and paste** (Paul's choice A, 12 Dec 2026). A copy in GS/OS goes to the Mac. A paste first asks the Mac if it copied something newer. No traffic otherwise. Chosen over checking every second (always busy) and over the Mac pushing changes (new kernel interrupt work).
2. **One host service owns the channel** (Paul's choice A, 12 Dec 2026). Every program that wants the host asks it, so there are no special cases. Chosen over the kernel letting any program take a turn (kernel must know which requests non-admins may make) and over a second serial line just for the clipboard (duplicated plumbing).
3. **It's called GS/Bridge** (Paul's choice, 12 Dec 2026). On the disk: `System/Startup/bridge`. Letterbox: `bridge`.
4. **Text now, pictures later** (Paul's choice A, 12 Dec 2026). Plain UTF-8 text both ways. Pictures come when a GS/OS program copies them.

5. **The kernel finds the host channel in the device tree** (Paul's choice A, 12 Dec 2026), not at a fixed address. Found while building: the kernel read a fixed address (`UART1_BASE`) to see if the second serial port was there, and on a QEMU without it (8.2, for one) that read stopped GS/OS. GS/Bridge looks at start-up, so it would have stopped at boot. Chosen over catching the fault during the check (keeps the fixed address) and over leaving it until the Pi port. Needed for the Pi anyway.
   - `kernel/lib/fdt.c`: a small reader that walks the tree in place. Shared by the loader and the kernel.
   - The loader passes on what it was started with (x0); the kernel checks it's a tree in RAM, otherwise looks where QEMU leaves one (the start of RAM).
   - The host channel is a PL011 (`arm,pl011`) that isn't the console (`/chosen` `stdout-path`).
   - Start-up shows "Device tree" in the list.
   - Tested on QEMU 8.2 (no second port): boots, GS/Bridge ends quietly.
   - Still fixed in `board.h`, for later: the console, interrupt controller, clock, virtio and RAM size.

## How it fits together

```
 app (GS Edit, Beagle...)    Cut, Copy, Paste
   |  libgs scrap.c
 System/Scrap (as the person)            userland/system/scrapserver.c
   |  letterbox "bridge": CLIP_PUT, CLIP_GET
 GS/Bridge (as the system)               userland/system/bridge.c
   |  libgs host_exchange.c: CLIPPUT, CLIPGET
   |  GS_CALL_EXCHANGE: the second serial port
 kernel
   |
 tools/host-exchange (on the Mac)        NSPasteboard
```

- **Copy:** the Scrap keeps its copy as before, then hands the TXT kind to GS/Bridge (no answer waited for). GS/Bridge sets the Mac clipboard and remembers the Mac's change count.
- **Paste, or a look (greying Paste):** the Scrap asks GS/Bridge, waiting up to 0.6 s. GS/Bridge asks the Mac for text only if its change count moved. If it did, that text becomes the Scrap. Newest copy wins, wherever it was made.
- **The Mac copied something that isn't text** (a picture): the Scrap is emptied, as on the Mac.
- **No GS/Bridge, or no answer in time:** the Scrap is as it was. Copy and paste inside GS/OS never depend on the Mac.
- Mac line endings (CR LF, CR) become LF.

## Mac helper requests

Added to `tools/host-exchange.m` (now linked with AppKit):

- `CLIPGET <since>` answers `OK <n>`, then `<count>\n`, then the text if the count isn't `<since>`.
- `CLIPPUT <n>` answers `OK`; then n bytes of text; then `OK <n>` and `<count>`.

`tools/exchange.py` doesn't know them yet and answers `ERR`, which GS/Bridge treats as "no Mac clipboard".

## Not done yet

- **Scout and the `exchange` command still open the channel themselves**, taking turns with GS/Bridge one request at a time. Moving them onto GS/Bridge is next; then the kernel's `GS_EXCHANGE_ALLOW` can go.
- `make paste` can go once this is tested.
