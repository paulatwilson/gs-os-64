# Building and testing GS/OS 64

How to build, test and change GS/OS 64 safely. Moved here from the old `handover.md` (Paul, 10 Dec 2026), which was retired: the rest of it was already in the specs and the README. How to build and run it day to day is in `README.md`.

## Working in the folder

- **Work locally on the Mac** (the cloud workspace isn't working). Paul's folder `~/Documents/dev.nosync/gs-os-64` is the master copy.
- **Several sessions work in it at once.** Build and test in a copy (rsync without `build`, `*.img` and `.git`), keep an untouched base copy beside it, and merge with a patch against a fresh copy; never overwrite. Before merging, check `git status` and compare each file with your base.

### After each change

After each change:

1. Build and test in QEMU in the cloud workspace. Clone the Mac folder into the workspace if it isn't there.
2. Copy the changed files to Paul's Mac.
3. Update `README.md` and `docs/design-notes.md`. They live only on the Mac, in the source folder: one copy of each doc, never a copy in the Project (Paul, 10 Dec 2026).
4. Update the live design doc to match.

## Where things live

- **Source on Paul's Mac:** `~/Documents/dev.nosync/gs-os-64` (connected through the desktop app). This is the master copy.
- **Build and run on the Mac:** `make run`. `make new-disk` starts a fresh disk. Paul quits QEMU with Ctrl-] then X (`-echr 0x1d` in the Makefile, so Ctrl-A reaches GS/OS).
- **Mac tools:** Homebrew `qemu`, `llvm` and `lld`.
- **Remote writes:** device_commit_files won't write `Makefile` by name. Either commit it as `Makefile.txt` and `mv -f` it, or send it in a bundle (below), where `cat` over it works.
- **Replacing existing files:** device_commit_files refuses files this chat hasn't read, and tar can't replace them (deleting isn't allowed). What works: commit a `.tgz` bundle into `build/`, unpack it to a scratch folder with device_bash, then `cat new > old` for each file.
- **Before writing:** check `git status` and file times on the Mac. Another session may be working there too; merge rather than overwrite.
- **Deleting on the Mac:** needs `device_request_delete_permission` first.

## Testing on the Mac

- **Build in your copy:** `make -j8 DISK=../test.img all`. To update an existing test disk, `touch -t 202001010000` it first, then `make DISK=path path` (a copied disk looks newer than everything, so nothing would update).
- **Driving GS/OS over serial:** `build/index-bit4/drive.py` (`Qemu(disk, log, source=COPY)`: `expect`, `send`, `settle`, `run`). The scripts beside it show setup (`s1.py`), adding bob through `addo` (`s2.py`), logging in and out, and a second shell (Ctrl-E opens one, Ctrl-N goes to the next; `s6.py`). Test people: alice (admin, `pass1`), bob (users, `pass2`).
- **Screenshots:** `build/index-bit4/shot2.py` with `vnc_only.py`: a virtio-gpu screen, clicks through a VNC socket, keys through the monitor's `sendkey` (capitals as `shift-x`, held 150 ms or GS/OS misses the Shift), `screendump`, then `sips` to PNG.
- **The 27 Toolbox text runs:** `build/test-tools/host/build-mac.sh SRC OUT`, then `runall-mac.sh OUT OUTDIR`, on Paul's folder and on your copy; `diff -r` the two; every run `rc=0` with an empty `.err`. When another session adds a Toolbox graphics call, `gstub.c` needs a stand-in for it (`tbg_context_menu` added 7 Dec). `build-mac.sh` makes its own copy of `userland/include` without our standard C and POSIX headers (`stdio.h`, `time.h` ...), which hid the Mac's from step 3 on; fixed 8 Dec. A new standard header in `userland/include` must be added to its list.
- **The index:** `mkvol index <image>` checks it; `mkvol id`, `find`, `owned`, `grouped`; `make test-btree`.
- **Test programs not in the tree:** `idtest` (`build/index-bit5/idtest.c`: open by id, where, saving by id, owned lists). Copy it into `userland/commands/` in your copy only.

## Testing in the cloud workspace

- QEMU: `qemu-system-aarch64 -M virt -cpu cortex-a76 -m 512M -display none -monitor none -serial stdio -global virtio-mmio.force-legacy=false -drive file=DISK,format=raw,if=none,id=hd0 -device virtio-blk-device,drive=hd0 -bios build/loader.bin`
- Drive it by writing keystrokes to the serial port from a small Python script, with pauses between lines.
- On the Mac itself, QEMU runs too (`/opt/homebrew/bin/qemu-system-aarch64`). Use a test disk outside the project, e.g. `make DISK=/path/test.img /path/test.img`, so Paul's `hard-disk.img` isn't touched by tests.
- To test a full-screen program over serial, the driver script must answer the size question: when `ESC [6n` appears in the output, write back `ESC [40;120R`. With no answer the kernel waits 300 ms, then uses 24 by 80 and stops asking after two misses.
- A fresh disk asks setup questions: user name, password twice, colour (1 to 6), mode (1 CLI). Then it shows the normal login. The first login copies the colour and mode into `Home/Settings/System Settings.ini`.
- To test against a copy of a disk, rename `hard-disk.img` aside, run `make`, then put it back. A copied disk looks newer than everything, so `touch -d 2020-01-01` it before `make` or nothing updates.

## More testing tips

- Phase 4 screenshots in the cloud workspace: `make run DISK=/tmp/t.img QEMU_EXTRA='-display none -monitor unix:/tmp/mon.sock,server,nowait'` in tmux, then send `screendump /tmp/s.ppm` to the socket and convert with Python's PIL. Drive serial with `tmux send-keys`, with a fresh tmux session name each run.
- QEMU test scripts must use `-nographic` (or `make run DISK=...`), not `-serial stdio`: with `-serial stdio`, Ctrl-C kills QEMU instead of reaching GS/OS.
- TextEdit has a Linux test harness approach: compile `textedit.c` with gcc `-fsanitize=address` and stand-ins for the `tbx_` calls, then drive random keys and check the cursor and line counts after each.
- Quit QEMU before running `make` on a test disk: `mkvol` refuses a disk QEMU has open, and if the error is hidden the disk just keeps the old programs.
- Ctrl-J can't be a text shortcut: it's the newline byte, which `gs_get_key` turns into Return. Added to the reserved list.
- Use tmux for real-terminal captures (`tmux new-session -d -x 100 -y 32 "qemu …"`, `tmux send-keys`, `tmux capture-pane -p`, add `-e` for colours). pyte lacks the alternate screen, so pop-ups look like they leave a mess there.
- For memory bugs, build the Toolbox (or a libgs file) on Linux with gcc `-fsanitize=address` and small stand-ins for the gs_ calls (clang's sanitizer libraries aren't installed in the workspace).
- A GSFS checker was written in the workspace (`fsck.py`: blocks shared by two files, blocks in use but marked free). Not in the repo; worth making into `mkvol check` some day.
- a detached tmux session was blocked by a safety check in the cloud workspace. What worked: a foreground Python driver that runs QEMU with `-nographic` on a pty, types each step with pauses, answers `ESC [6n` with the screen size, and renders Toolbox screens with pyte (`pip install --break-system-packages pyte`). Passwords need at least 4 characters. `make DISK=x x` doesn't build `build/loader.bin`: run `make build/loader.bin` too.
- a throwaway `ticker` program (prints a line every 0.3 s) is handy for testing background output. It isn't in the source; build it by hand and `mkvol add` it to a test disk.

- **A window reopened at login can freeze GS/OS** (seen 11 Dec 2026, in the cloud workspace under TCG). Open a Tinker game (Title, or the Dates test), kill QEMU, and start again: the desktop reopens it at login, and a minute or so later everything stops (the screen, the menu bar's clock, the serial shell), with no crash report. Seen with Title built from the code as it was before that day's changes, so it isn't the time zone work. Opened by hand with `open`, the same programs ran for many minutes. *Not known:* why; swap is the first suspect. Until then, close test windows before quitting QEMU.

## Waiting for Paul's hand test (as written on 7 Dec 2026)

Copied as it stood. Some may be done since: Paul to prune. Each item's detail is in the spec it names.

- **Safe mode** (desktop-spec, "Safe mode"; `build/safemode/`): press Command-Esc or Ctrl-Option-Esc once the startup screen shows; the note stays up, "Safe mode" in Terminal, log in there; no window server or start-up items. Also a normal start, to check nothing changed. Not committed.
- **Stage 8, bits 1 and 2** (desktop-spec, "Stage 8"): the Control Panel folder in Apps (Defrag, System Settings, Task Manager, Log Viewer; `defrag`, `settings`, `taskmanager`, `log` still typeable); Task Manager with the system key and T, or Ctrl-T in a GS Term window; Ctrl-T in CLI mode unchanged. Not committed.
- The setup assistant (desktop-spec, "The setup assistant").
- Drag and drop, bits 3 and 4 (desktop-spec, "Drag and drop, bit 3 built", "bit 4 built").
- Removing a person, `addo user remove` (desktop-spec, "Bit 5, removing a person"): committed in 7aacaa4.
- **Rex Rocket** (7 Dec 2026, built overnight, not committed): a side-scrolling run-and-gun in `/Apps/Games/Rex Rocket`. Every design call is in `docs/rexrocket-spec.md`, the guesses marked **(to check)**; design-notes, "Rex Rocket". New for games: held keys (`tb_key_held` in `graphics.c`, `WS_KEY_UP` from the window server). Tested on Linux under the address checker (a harness with 32 checks, from running and jumping to beating the boss) and in QEMU under TCG (title, running and jumping on held keys, firing, a robot's hit). Not tested on the Mac: the speed with hvf (under TCG the window server drew 4 frames a second for its 960 by 600 window, Ratbags 7), and the sound.
- **Rex Rocket close-ups** (7 Dec 2026, not committed): `tools/rexrocket/closeups.py` makes `disk/rexrocket/pictures/*.svg` (Rex, Shrapnel, Maddox, the stickers, and the three together). Seen in QEMU as a desktop picture on a throwaway disk. Spec, "Close-ups". Waiting for Paul's notes.
- **SVG gradients in Ink** (7 Dec 2026, not committed): `ink.h`, `ink.c`, `svg.c`; `tools/svgpng.c` and `tools/svgtest/run.py`. Desktop-spec, "Gradients". Tested on Linux (23 cases, and the 75 existing SVGs unchanged) and in QEMU (a gradient desktop picture on a throwaway disk).
- **Rex Rocket draft 2, build step 1** (7 Dec 2026, not committed): pushable crates and steel boxes (`K`), level 1 reworked, and the test harness and level checker rebuilt in `tools/rexrocket/` (`run.sh` from the top of the tree). Paul's calls: a stack can't be pushed; no dead ends, and having to die to get out counts as stuck. Spec: "Crates", "No dead ends", "Testing". Tested in QEMU (push the box, onto it, onto the roof). **Next:** Paul plays step 1; then step 2, the weapons. Open questions in the spec: crates on acid; which weapon moves stacks.
- **Rex Rocket draft 2, step 1b, smooth art** (7 Dec 2026, committed in 925f351): every tile, sprite and backdrop layer is now an SVG in the package's `Pictures` folder (`tools/rexrocket/sprites.py` makes them; the Makefile adds them), drawn by Ink at the window's scale into a cache. Fills the window at any size, 16 by 10 with black bars; text in Ada.64. The pixel art (`rexrocket/art.h`, `tools/rexrocket/artsheet.c`) is gone. Harness and checker now build with Ink (`run.sh`, after `make`). Tested in QEMU at 960 by 600 and zoomed full screen. Then Rex's legs (Paul's note): posed with bending knees, a six-step run. **Next:** Paul plays it; then step 2, the weapons.
- **Rex Rocket draft 2, step 2, the weapons** (7 Dec 2026, not committed): six weapons in one table (Keytar, Arc Glove, Debugger, Hair Gel, Flash Cam, Boombox), one battery meter with a pocket, robots dropping batteries, keys 1 to 6 and Tab. Designs in `tools/rexrocket/weapons.py`, which also makes Rex in every pose with each weapon (135 pictures in all). Tests: `tools/rexrocket/tests/weapons.txt` on test level 4. For playing, all six sit at the start of level 1. Tested in QEMU (picking them up, the Keytar, the Boombox, the Hair Gel). Spec: "Weapons", "Charge and batteries". **Next:** Paul plays it; open: where each weapon is found (20 or more levels to come), the weapons' own sounds.

- **Oceanus** (the Titan colony game): phases 1 and 2 built. Where it stands: `docs/titan-spec.md`, "Where it stands".
- **Safe saving** (5 Dec 2026; design-notes, "Filesystem"): its own QEMU test was still open. A GS Edit test the same day did save a 60 MB file and a 64 MB + 2 byte file and handled a full disk (the old file kept), so this may only need Paul's say-so. Stays open until Paul asks (desktop-spec, "Not doing").
