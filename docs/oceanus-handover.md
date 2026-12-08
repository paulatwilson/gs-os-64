# Oceanus: handover

7 Dec 2026. For the next session working on Oceanus, the colony game set on Titan.

## Start here

- **Read first:** `docs/titan-spec.md` (the design, then "Phase 1 built" and "Phase 2 built" at the end) and `docs/designs/oceanus.html` (the design pack: art, palette, first numbers).
- **Code:** `userland/apps/oceanus.c` (screen, input, menus, report window, main loop) and `userland/apps/oceanus/`:
  - `art.h`: drawing into the canvas's dots (`fill`, `words`), our pixel letters, the terrain kinds.
  - `smooth.h`: every building and tunnel drawn by Ink, kept as a picture at the current size; moving parts drawn live; lamp glows (`sm_glow`).
  - `ground.h`: the ground, worked out a dot at a time from the map (soft edges, wandering shores, lit mountains, sunk channels) and kept a tile at a time at the current size.
  - `world.h`: map maker, building kinds (`kinds[]`), build panel tabs, the simulation (`step`), dangers, morale, history, saving.
  - `score.h` and `audio.h`: our own music and sound effects, through Music Shop.
- **On the disk:** `Apps/Games/Oceanus`. Open it on the desktop with `open "/Main Drive/Apps/Games/Oceanus"`.
- **Saves:** `Home/Settings/Oceanus/<name>.colony`. Format `OCEANUS2`; `OCEANUS1` still loads. Kind and resource numbers are saved, so only add new ones at the end of their enums.

## Rules (Paul's)

- Toolbox for windows, menus and dialogs; Ink for drawing; Music Shop for sound.
- Our own fonts and art only. British English, no em dashes.
- Keep the kernel small: do it in userland.
- Other sessions edit the Toolbox (`window.c`, `event.c`, `tb_private.h`, `toolbox.h`). Keep changes there small and add-only, and tell Paul. Oceanus has needed no Toolbox change since phase 1.
- Test in QEMU on a throwaway disk, with screenshots. Never use `hard-disk.img`: it's Paul's own disk with his account, and he may be running it.
- Don't commit unless Paul asks.
- Paul has dyslexia: very short replies, one question at a time. Before each new piece, suggest the plan or numbers in a short list for him to approve.

## Where it stands

- Phase 1 (Titan's life support) and phase 2 (industry, storage, seasons, dangers, overlays, the colony report) are built. Window zoom and map zoom (1x to 3x) came just before phase 2.
- Some of this was committed by someone else in cc9034d; the rest isn't committed yet.
- **Seen in QEMU:** a blast, a leak and mending it, and the danger overlay on a crowded colony. Screenshots in `build/oceanus-shots/`.
- **Mac only:** the harvester and ammonia plant are tested in the simulation test, not yet seen on screen.
- **Morale** now starts from each home's own morale (`homes_mood` in `world.h`).
- **Smooth art (7 Dec 2026):** every building is now drawn by Ink in `oceanus/smooth.h` (curves, shading, soft shadows), kept as a picture for the current size and copied each frame. Moving parts (blades, flames, glows, leaks, frost) are drawn live. The old pixel sprites are gone from `art.h`. Tested in QEMU at 1x and 3x; CPU 1 to 2%. Sample sheets: `build/oceanus-art/`.
- **Drawn by the GPU (GPU step 4, 7 Dec 2026):** with a GPU, `paint_gpu` draws the same picture as `paint`: the ground a scrolling layer (tiles drawn ahead in spare time), buildings and moving parts kept pictures, glows and night GPU fills, panels straight onto the frame through Ink's GPU engine (GPU step 7, 8 Dec 2026; the whole map still a layer); frames as fast as the screen takes them. How it was built: `docs/gpu-handover.md`; how to write a game this way: `docs/gpu-spec.md`, "Games on the GPU".
- **Night and placing (7 Dec 2026):** checked in QEMU at 1x and 3x. Lamp glows used to spill over the top bar and status bar and were three hard rings; now one soft glow each, clipped to the map. Shots: `night-1x.png`, `night-3x-placing.png`, `placing-1x.png`.
- **Smooth ground (7 Dec 2026):** `ground.h` replaces the old pixel terrain picture (`terr`, `paint_tile` and the terrain palette are gone; `map_made` counts maps so the ground knows to start again). Each tile is drawn once at the current dots a point and kept (about 1.5 times the view's tiles); scrolling draws only new tiles, a new zoom draws them all (about 0.07 s on the Mac). Nothing saved changes. Sample sheet `build/oceanus-art/ground.png` (Paul approved); shots `ground-1x-day.png`, `ground-2x-night.png`. Mac check: `build/oceanus-art/cache-test.c` (scrolls and zooms with address checks).
- **Crisper ground and pads (7 Dec 2026):** Paul found the ground too soft under the buildings. It now has fine grain, pebbles lit from the top left, sharp dune crests and tighter edges. Each building stands on a level pad baked into the ground tiles (`gd_pads`): cut into sand and shore (shadowed step top left, lit bottom right), built up in craters and channels. When a building is added or removed, only the tiles round it are redrawn. Sheet: `build/oceanus-art/pads.png` (before on the left, after on the right). Shot: `pads-1x.png`.
- **Leak puff:** now drawn smooth and much easier to see.
- **Two copies at once:** the desktop reopens apps at login, and a test disk gathered two copies of Oceanus. The OS's "one copy per person" (desktop-spec, step 5 bit 5) fixes this once it's merged. Nothing to do in Oceanus.
- **The fly-through (phase 4, started 8 Dec 2026):** `oceanus/fly.h`. With the GPU, F or View > Fly Through shows the map's ground in 3D where the map view was; W/S/A/D or the arrows fly, E and Q climb and sink, dragging with the mouse looks round, F or Esc goes back. The colony's buildings stand on level pads, made from simple shapes in the 2D art's colours (`oceanus/fly_shapes.h`); the drone can't fly through them. Round the colony the ground is finer, with crisp pads and soft shadows under and beside each building. The mountains slope instead of standing as cliffs (3D only). At night lamps and windows glow and light the ground and walls round them. Fly down an ice mine's open shaft (Q over its middle) into the mines (`oceanus/fly_mines.h`): one network of winding tunnels joins every mine, with rails and ice carts; E back up the shaft to get out. Hooks in `oceanus.c` are marked "fly-through". How it's built and tested: `docs/gpu-handover.md`, "Step 6".
- **Mouse wheel:** it can't zoom the map. The Toolbox doesn't pass wheel turns to programs (`TBX_WHEEL` stops in `event.c`). It would need a small add-only Toolbox event. Ask Paul first.

## What's next (for Paul to choose)

1. **Finish phase 2 off:** balance the numbers after Paul plays; a starting-kit decision (titan-spec, "Still to decide").
2. **More of the spec's Titan:** air pumps and nitrogen, the cracker (ethane), haze collectors, roads and pipelines as separate links, jobs, skills, clinic, school, park dome, babies.
3. **Phase 3, Space:** launch pad, fuel plant, the system map, Hyperion first, then other moons, cargo routes, Earth trade, helium-3 at Saturn. Metal comes only from other moons, so this is where metal enters.
4. **Phase 4:** the 3D fly-through, the Doom test bed (see memory: Titan Colony comes before Doom).

## Testing

Scripts in `build/oceanus-tests/` (build is not in git):

- `run.py`: starts QEMU on `t.img` at 2560 by 1440 with a VNC socket (clicks), a monitor socket (`sendkey`, `screendump`) and the serial line. `boot.py` copies a ready disk to `t.img`, logs in on the screen as alice / pass1, and opens Oceanus. `example-mend.py` is a full test.
- **Make a fresh disk:** `make DISK=<path>/t.img <path>/t.img` from Paul's folder, then `setup.py` (setup on serial: alice, pass1, Desktop mode). Keep a copy as `t-ready.img`. To put a new Oceanus on a test disk: `build/tools/mkvol app <img> Apps/Games/Oceanus build/programs/oceanus oceanus oceanus "A colony on Titan"`.
- **Screenshots lag:** a screendump often shows the frame before the last input. Take two shots a second or so apart and use the second.
- **Coordinates:** after clicking the zoom box (screen dots 1322, 118), a game point (x, y) is at dots `((160 + x * 1.5) * 2, (84 + y * 1.5) * 2)`.
- **Desktop reopens Oceanus** at login if a test disk had it open. Quit the extras first (`EXTRA = 2` in a script sends Ctrl-Q twice), or windows stack and clicks go to the wrong copy.
- **Test saves:** `sim/craft.c` (crowded colony: burners by splitters, a leaking habitat) and `sim/leak.c` (one linked, leaking habitat) build on the Mac like `sim.c`, and change `First Light.colony` in the home set in `sim/stub.h`. Put the save on a disk that already has Oceanus set to open it (`last colony` in `Users/alice/Settings/Oceanus.ini`): `mkvol delete` the old save, then `mkvol add <img> <save> "Users/alice/Settings/Oceanus/First Light.colony"`. `leak.py` and `danger.py` are the matching QEMU tests.
- **Simulation test:** `clang -std=gnu11 -fsanitize=address,undefined -g sim/sim.c -o sim/sim -lm`, then run it.
- **Keys:** O steps the overlays one at a time; leave about a second between presses and take a shot after each.
- `stack.py` cuts the same box out of several screenshots and stacks them, to compare.
- No PIL on the Mac: `sips` makes the PNGs.
