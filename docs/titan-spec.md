# Oceanus: game spec

7 Dec 2026 · Draft 1, for Paul's review

A colony builder set on Saturn's moon Titan, in the spirit of SimCity, and our own game. You land with a few people and a pile of crates, then grow the colony for as long as you like. There's no end and no win screen. The game is about managing resources: turning Titan's air, ice and lakes into everything people need, then reaching out to other moons for what Titan lacks.

- **The design pack:** `docs/designs/oceanus.html`. Open it in a browser. It has the load screen, a playable mock-up of the game screen, the random map maker, the terrain tiles, the buildings, the colours and the icon. Online: https://claude.ai/artifact/TLLUsZcLuXebKCpDkeLedF
- **The icon:** `docs/designs/oceanus-icon.svg`. It goes in the package as `/Apps/Games/Oceanus/Icon`.

The science is real where we can make it real. Where the game bends it, this spec says **game licence**.

## The story

Shown on the load screen and at the start of a new game.

> **2187.** Fusion power works, but it needs helium-3. Earth has almost none, and the Moon's supply is nearly mined out. Saturn's air holds more helium-3 than humanity could ever use, but Saturn is too far from Earth to mine without a base nearby.
>
> Titan is the only place out there where people could live. Its thick air blocks radiation, and you can walk outside with just a warm suit and an air mask, with no pressure suit. Its ice gives water, and its seas hold fuel.
>
> The ship **Oceanus** spent six years crossing to Saturn. It carries twelve colonists, a hold full of crates, and one job: build a home that can feed itself, then reach up and mine Saturn's sky. Earth's lights depend on it.

The game opens with the Oceanus landing: twelve colonists and its crates of parts. The ship's hull becomes the colony's first building.

## Paul's decisions

| Question | Decision |
| --- | --- |
| Name | Oceanus, after the ship that lands the first colonists. Oceanus was the Titan of the great ocean |
| Goal | None. Keep growing the colony |
| Time | Real time, with pause and speed controls, as in SimCity |
| View | Top-down tiles |
| Later | A 3D fly-through of colonies and mines, as the test bed for Doom |
| Focus | Resource management, built on real Titan science |
| Map | Made at random for each new game. The game in progress can always be saved |

## Titan: the facts the game uses

| Fact | Value | What it means in play |
| --- | --- | --- |
| Surface temperature | -179 °C (94 K), almost the same everywhere | Heat is the biggest drain on power. Every building leaks heat |
| Air | 1.5 times Earth's pressure. About 95% nitrogen, 5% methane, no oxygen | Domes don't have to hold much pressure, so breaches leak slowly. Nitrogen is free. Oxygen has to be made |
| Gravity | 0.14 g | Building is cheap, and launching to orbit is cheap |
| Thick air + low gravity | | Flying is easy. Drones and airships do the hauling |
| Ground | Water ice, as hard as rock | Water is everywhere: dig it and melt it |
| Lakes | Liquid methane and ethane, in the north (Kraken Mare, Ligeia Mare) | Fuel and chemical stock. Boats can work them |
| Dunes | Dark dunes of organic grains near the equator | Carbon stock for plastics and parts |
| Haze | Orange tholins fall from the sky | A slow, free trickle of carbon |
| Sunlight | About 1% of Earth's | Solar panels are useless. Greenhouses need grow-lights |
| Day | 16 Earth days (8 light, 8 dark) | A slow light/dark cycle on the map. Barely matters, since the sun is so weak |
| Year | 29.5 Earth years, so each season lasts about 7 years | Methane rain storms come with the equinox seasons |
| Distance to Earth | Messages take about 80 minutes; ships take years | Earth can help, but slowly and at great cost |

**The twist:** on Earth, fuel is rare and oxygen is free. On Titan it's the other way round. Methane lies in lakes, but burning it needs oxygen, and oxygen has to be split out of water using power. So oxygen is the colony's real fuel.

## Resources

| Resource | Where it comes from | What uses it |
| --- | --- | --- |
| Power | Reactors, methane burners, wind | Almost everything, heating most of all |
| Heat | Waste heat from power and industry, plus heaters | Keeping people and machines alive |
| Ice | Ice mines (anywhere on bedrock) | Water |
| Water | Ice melters | People, greenhouses, splitters |
| Oxygen | Water splitters | Breathing, burning methane |
| Hydrogen | Water splitters | Ammonia, rocket fuel |
| Nitrogen | Air pumps (free, from the air) | Ammonia, filling domes |
| Methane | Air scrubbers, lake pumps | Burning, plastics, rocket fuel |
| Ethane | Lake pumps | Plastics |
| Carbon | Dune harvesters, haze collectors | Plastics, building parts |
| Ammonia | Ammonia plant | Fertiliser, cooling |
| Fertiliser | Fertiliser plant | Greenhouses |
| Food | Greenhouses, algae tanks | People |
| Plastics | Plastics plant | Building parts, habitats |
| Metal | Other moons only, or Earth | Machines, reactors, ships |
| Parts | Workshops (plastics + carbon + metal) | Every building |
| Rocket fuel | Fuel plant (methane + oxygen, or hydrogen + oxygen) | Ships to other moons |
| Reactor fuel | Earth only | Reactors |
| Helium-3 | Scoop ships dipping into Saturn's air | Export to Earth: the colony's main income, and the reason it exists |

Every resource is stored, and stores have a limit, so you need tanks, silos and sheds.

## The production chains

```
Ice ──► Melter ──► Water ──► Splitter ──► Oxygen ──┬─► People (air)
                     │                              └─► Methane burner ──► Power + CO₂ + Water
                     │
                     ├──► People, Greenhouses       Hydrogen ──┐
                     │                                         ▼
Air ──► Air pump ──► Nitrogen ───────────────────────► Ammonia plant ──► Ammonia ──► Fertiliser ──► Greenhouses ──► Food
  │
  └─► Scrubber ──► Methane ──┬─► Fuel plant (+ Oxygen) ──► Rocket fuel
Lakes ──► Pump ──► Methane ──┘
              └──► Ethane ──► Cracker ──► Ethylene ──► Plastics plant ──► Plastics ─┐
Dunes, Haze ──► Carbon ─────────────────────────────────────────────────────────────┼─► Workshop ──► Parts
Other moons ──► Metal ──────────────────────────────────────────────────────────────┘
```

- Burning methane makes CO₂ and water. Greenhouses take the CO₂ in, so they sit well next to burners.
- Waste heat from reactors and factories can be piped to habitats. Placing heavy industry next to homes saves heating power, but it hurts morale.

## People

Each person needs air, water, food, heat and a bed. Beyond those come:

- **Jobs.** Every building needs workers to run.
- **Morale.** It comes from space (not cramped), windows, a park dome, a clinic, a bar, and news from home. Low morale slows work, and very low morale stops it.
- **Health.** Clinics treat sickness and injuries.
- **Skills.** Some buildings need trained people: reactors need engineers, and greenhouses need botanists. A school trains them slowly.

The population grows two ways: babies (slow, and only with high morale), and settlers sent from Earth. Earth sends more settlers when the colony's rating is good.

## Buildings

| Group | Buildings |
| --- | --- |
| Living | Habitat dome, bunkhouse, park dome, clinic, school, bar |
| Life support | Ice mine, melter, splitter, air pump, scrubber, heater |
| Power | Fission reactor, methane burner, wind turbine (weak but free), battery bank, heat pipe |
| Food | Greenhouse, algae tank, fertiliser plant |
| Industry | Lake pump, cracker, plastics plant, ammonia plant, dune harvester, haze collector, workshop |
| Storage | Tank (liquids), silo (solids), shed (parts) |
| Transport | Road, tunnel (heated, for people), pipeline, drone pad, airship dock, boat jetty |
| Space | Landing pad, fuel plant, launch pad, orbital depot (built from Hyperion) |

- Buildings connect through **pipes** (liquids and gases), **power lines**, and **tunnels** (people). A building without a link doesn't work.
- Every building needs parts to build. Early on, parts come only from the crates you land with.
- **Heat melts ice.** A warm building set straight on ice slowly sinks. Building it on an insulated pad first stops this. (It's real: the ice is like rock, but heat will soften it.)

## Other moons

Titan has almost no metal near the surface. That's why the colony has to reach out. Each moon is a small outpost on a **system map**: you build a launch pad and fuel plant, send a lander, then set up a few buildings there. Cargo ships run on routes you set, each with a real travel time.

| Moon | What's there | Role in the game |
| --- | --- | --- |
| Hyperion | A spongy, tumbling ice moon with very weak gravity | The fuel depot. It's cheap to land on and launch from, so you can refuel ships there |
| Enceladus | Geysers of clean water, salts and some hydrogen | Salts for the fertiliser and the workshops. Pure water for the clinic |
| The rings | Almost pure water ice | Tugs gather ice in bulk for the orbital depot |
| Iapetus | One side is coated in dark, carbon-rich dust | Lots of carbon |
| Phoebe | A dark, captured moon of rock and ice | **Metal.** Game licence: we don't know how much metal Phoebe has, but rock is our best bet |
| Rhea, Dione, Tethys | Ice moons with old, cratered faces | Ice, and some rock (and so a little metal) in craters |
| Saturn | Hydrogen and helium air, with helium-3 in it. No surface | The big aim. Scoop ships dip into the upper air, fill up, and climb back to the orbital depot. Needs a lot of rocket fuel and metal |
| Earth | Everything, very slowly | Reactor fuel, rare parts, and settlers. Ships take years of game time, and you pay in exports |

**Trade with Earth.** You export helium-3 above all, plus what's rare on Earth and cheap on Titan (heavy hydrocarbons, tholin chemicals, ring ice for science). Earth's rating of the colony rises with every helium-3 shipment, and so does the flow of settlers. You import reactor fuel and rare parts.

## Dangers

- **Dome breach.** A slow leak: nitrogen in, heat out. Repair crews fix it. If no one does, the people move out.
- **Methane storms.** These come in the equinox seasons. They flood low ground and ground the drones.
- **Dune storms.** They bury harvesters, roads and pads in the dune fields.
- **Cold.** If power fails, heat goes, and machines and people begin to fail within days.
- **Ice quakes.** Rare, and they crack pipes and tunnels.
- **Late ship.** An Earth ship arrives late, or doesn't arrive at all.
- **Accidents.** Methane plus oxygen can explode. Keep fuel plants and splitters away from homes.

None of these ends the game. The colony can shrink, but it can always rebuild.

## Time

- Pause, slow, normal and fast. Space pauses, and 1 to 3 set the speed.
- At normal speed, one Titan day (16 Earth days) takes about 2 minutes, so a season passes in about 6 hours of play.
- The date shows as the Earth date plus the Titan season.

## The screen

```
 Game  Build  Moons  Reports  Speed                          menu bar
 ┌──────────────────────────────────────────────┬─────────┐
 │                                              │ Build   │
 │                                              │ ▣ Living│
 │            map (scrolling tiles)             │ ▣ Life  │
 │                                              │ ▣ Power │
 │                                              │ ▣ Food  │
 │                                              │ ▣ Ind.  │
 │                                              │ ▣ Store │
 │                                              │ ▣ Move  │
 │                                              │ ▣ Space │
 ├──────────────────────────────────────────────┴─────────┤
 │ ⚡ +12  O₂ 84%  H₂O 3.1k  Food 9d  Pop 46  ❚❚ ▶ ▶▶ ▶▶▶  │  status bar
 └────────────────────────────────────────────────────────┘
```

- **Map:** 16 by 16 point tiles, drawn at 2× in whole steps, as in Ratbags. The Titan map is 128 by 128 tiles. Drag or use the arrow keys to scroll.
- **Build panel:** pick a group, then a building, then click to place it. Right-click removes it.
- **Status bar:** power balance, oxygen, water, days of food left, population, and the speed buttons.
- **Overlays** (from the Reports menu): power, heat, pipes, morale, and danger.
- **Reports:** a window for each resource, with charts of the last few seasons.

**The map is made at random** for each new game, from a seed number. The seed goes in the save file. Lakes go to the north, dunes to the equator, and ice everywhere else, as on the real Titan.

**Terrain tiles:** ice bedrock, dune sand, lake (methane), shore, crater, mountain (can't build), and old river channel (good for pipes).

## Sound

Through Music Shop only (`docs/music-shop-spec.md`), as Solitaire and Ratbags do. Quiet, slow, cold ambient music, plus short sounds for building, alarms and ship arrivals.

## Letters and art

Our own pixel letters and our own art only (see the own-fonts rule). No font files.

## Saving

The game saves the whole colony to one file, and loads it again. Autosave at the start of each Titan season. Saves live in `Home/Settings/Oceanus/`, one file per colony (Paul's choice).

## Phases

1. **Titan only.** Map, terrain, buildings, pipes and power, the core chains (ice, water, oxygen, power, food), people, time controls, saving.
2. **Industry.** Plastics, ammonia, parts, storage limits, dangers, reports and overlays.
3. **Space.** Launch pad, the system map, Hyperion, then the other moons, cargo routes, trade with Earth, and helium-3 scooping at Saturn.
4. **3D fly-through.** Fly a drone through the colony and the mines in first person. It's the test bed for the Doom port. Started 8 Dec 2026 (GPU step 6, `docs/gpu-spec.md`, "Build record"): with the GPU, F (or View > Fly Through) flies a drone over the map's ground in 3D, in plain colours with Titan's orange haze, past the colony's buildings (simple shapes in the 2D art's colours). At night the colony's lamps and windows glow and light what's round them. The drone can fly down any ice mine's shaft into the mines: a chamber at the foot of each shaft, gently winding tunnels joining every mine, rough ice walls with steel ribs and lamps, rails, and ice carts rolling to and fro. With no GPU it isn't offered.

## Still to decide

- Starting kit: how many crates, and what's in them (twelve colonists is set by the story).

## Phase 1 built (7 December 2026)

The program is `userland/apps/oceanus.c`, with its parts in `userland/apps/oceanus/` (`art.h`, `world.h`, `score.h`, `audio.h`). It is on the disk as `Apps/Games/Oceanus`. It uses the Toolbox for the window, menus and dialogs, Ink for drawing, and Music Shop for the music and sounds.

What works:

- a title screen with the story, then a new colony on a random 128 × 128 map (the same seed gives the same map as the design pack);
- thirteen buildings and tunnels, placed by clicking or dragging, and removed with a right-click (half the parts come back);
- power, air, water, ice, methane, food and parts, people arriving and dying, day and night;
- pause and three speeds, the whole-map view (Tab), and our own music (M);
- saving and opening colonies in `Home/Settings/Oceanus/`, with an autosave each Titan day and on quitting. The last colony carries on at the next start.

Simplified for now:

- tunnels carry people, pipes and power all at once, and every building must link back to the hull by tunnel;
- there are no seasons, dangers, overlays or reports yet. Those come in phase 2.

Toolbox addition: windows with a painter now get `TB_EVENT_MOUSE` (down, moved, up) with `x` and `y` in points, for clicks that no control uses. Right-clicks (`TB_EVENT_CONTEXT`) now carry `x` and `y` too.

Known niggles:

- Return does nothing in the Open Colony list (the list takes the key). Clicking Open works.
- Typing `open oceanus` doesn't find the game, as with the other games in `Apps/Games`.

## Phase 2 built (7 December 2026)

Industry, in the same files. Paul approved these numbers (per second, normal speed):

- **Splitter** now also gives H2 0.1.
- **Pyrolyser:** methane 0.4 into carbon 0.2 and H2 0.2. Power -3, 20 parts.
- **Harvester:** carbon 0.3, on dune sand only. Power -2, 15 parts. Stops in storms.
- **Plastics plant:** methane 0.6 into plastic 0.2 (via ethylene). Power -4, 30 parts.
- **Ammonia plant:** H2 0.3 (with free nitrogen) into ammonia 0.2. Power -5, 30 parts.
- **Greenhouses** use ammonia 0.05 as fertiliser when there is some, for 50% more food.
- **Workshop:** plastic 0.2 and carbon 0.1 into parts 0.1. Power -3, 40 parts.

Storage: the hull keeps 400 of everything. Tanks add 300 of air, water, methane, H2 and ammonia; silos (8 parts) 300 of ice, carbon and food; sheds (8 parts) 200 of plastic and parts. A full store wastes what's made, but nothing kept is lost.

Seasons (game licence: 4 Titan days each, about 8 minutes): spring, summer, autumn, winter. Winter heating costs 25% more power. At the equinoxes (spring and autumn) methane storms blow on about half the days: turbines make double, harvesters stop. An autosave at each new season, and still each day.

Dangers:

- **Cold:** short of power for 20 seconds, and a working building freezes every 5 seconds until it isn't. People die twice as fast as when starving.
- **Leaks:** about every 3 days a habitat (loses air) or a tank (loses methane) springs a leak.
- **Blasts:** a splitter, plastics or ammonia plant within 2 tiles of a burner blows up about once in 10 minutes. A colonist dies if a home is within 3 tiles.
- Click a frozen or leaking building to mend it for 5 parts.

Waste heat: reactors, burners and industry warm the ground within 3 tiles; a habitat with enough heat uses half the power.

Morale (0 to 100): each home has its own morale, 80 less 12 for each industry building within 2 tiles (never below 20). The colony's morale starts from the homes' average; crowding, shortages, cold and storms lower it; greenhouses raise it. Below 40 settlers come at half speed, below 20 not at all.

Screen: the build panel has a tab for each group (Living, Life, Power, Food, Industry, Storage, Move). With nothing chosen it shows each store and how full it is. The top bar shows the season and storms. **Reports** menu: the Colony Report window (R), charts of every resource, people, morale and power over the last 4 seasons, and the overlays (O): power, heat, pipes, morale, danger. The map zooms 1x to 3x (+ and -, the View menu, or the buttons in its corner), and the window resizes and zooms.

Saving: format `OCEANUS2` (10 resources, morale, the cold, the history, each building's frozen and leaking flags). `OCEANUS1` saves still open.

Tested in QEMU: an old save opening, building industry, cold and freezing, a storm, the power and morale overlays, the report, a season change and its autosave, reopening an `OCEANUS2` save, mending. Also a blast and a leak (from test saves made on the Mac): a leaking habitat shows a blinking pink mark, and a click mends it for 5 parts. The danger overlay, on a crowded test colony, shows each burner's reach in red, burners orange and the broken habitat pink.

Tested on the Mac: a simulation test (`build/oceanus-tests/sim/sim.c`) runs `world.h` with address and undefined-behaviour checks. It covers blasts, leaks, the parts chain, ammonia, harvesters, storms, seasons, cold, morale and saving. The harvester and ammonia plant are only tested there so far, not seen on screen.

Known: a leak's puff of gas is very faint; the blinking mark is what shows it. The desktop reopens Oceanus at login if it was open, and a test disk could gather two copies; two copies of the same colony would each save over the other.

## The code

Moved here from the old `oceanus-handover.md` (10 Dec 2026), so Oceanus has one doc. The design pack is `docs/designs/oceanus.html`.

- **Code:** `userland/apps/oceanus.c` (screen, input, menus, report window, main loop) and `userland/apps/oceanus/`:
  - `art.h`: drawing into the canvas's dots (`fill`, `words`), our pixel letters, the terrain kinds.
  - `smooth.h`: every building and tunnel drawn by Ink, kept as a picture at the current size; moving parts drawn live; lamp glows (`sm_glow`).
  - `ground.h`: the ground, worked out a dot at a time from the map (soft edges, wandering shores, lit mountains, sunk channels) and kept a tile at a time at the current size.
  - `world.h`: map maker, building kinds (`kinds[]`), build panel tabs, the simulation (`step`), dangers, morale, history, saving.
  - `score.h` and `audio.h`: our own music and sound effects, through Music Shop.
- **On the disk:** `Apps/Games/Oceanus`. Open it on the desktop with `open "/Main Drive/Apps/Games/Oceanus"`.
- **Saves:** `Home/Settings/Oceanus/<name>.colony`. Format `OCEANUS2`; `OCEANUS1` still loads. Kind and resource numbers are saved, so only add new ones at the end of their enums.

## Rules for working on it (Paul's)

- Toolbox for windows, menus and dialogs; Ink for drawing; Music Shop for sound.
- Our own fonts and art only. British English, no em dashes.
- Keep the kernel small: do it in userland.
- Other sessions edit the Toolbox (`window.c`, `event.c`, `tb_private.h`, `toolbox.h`). Keep changes there small and add-only, and tell Paul. Oceanus has needed no Toolbox change since phase 1.
- Test in QEMU on a throwaway disk, with screenshots. Never use `hard-disk.img`: it's Paul's own disk with his account, and he may be running it.
- Don't commit unless Paul asks.
- Paul has dyslexia: very short replies, one question at a time. Before each new piece, suggest the plan or numbers in a short list for him to approve.

## Where it stands (7 to 8 Dec 2026)

- Phase 1 (Titan's life support) and phase 2 (industry, storage, seasons, dangers, overlays, the colony report) are built. Window zoom and map zoom (1x to 3x) came just before phase 2.
- Some of this was committed by someone else in cc9034d; the rest isn't committed yet.
- **Seen in QEMU:** a blast, a leak and mending it, and the danger overlay on a crowded colony. Screenshots in `build/oceanus-shots/`.
- **Mac only:** the harvester and ammonia plant are tested in the simulation test, not yet seen on screen.
- **Morale** now starts from each home's own morale (`homes_mood` in `world.h`).
- **Smooth art (7 Dec 2026):** every building is now drawn by Ink in `oceanus/smooth.h` (curves, shading, soft shadows), kept as a picture for the current size and copied each frame. Moving parts (blades, flames, glows, leaks, frost) are drawn live. The old pixel sprites are gone from `art.h`. Tested in QEMU at 1x and 3x; CPU 1 to 2%. Sample sheets: `build/oceanus-art/`.
- **Drawn by the GPU (GPU step 4, 7 Dec 2026):** with a GPU, `paint_gpu` draws the same picture as `paint`: the ground a scrolling layer (tiles drawn ahead in spare time), buildings and moving parts kept pictures, glows and night GPU fills, panels straight onto the frame through Ink's GPU engine (GPU step 7, 8 Dec 2026; the whole map still a layer); frames as fast as the screen takes them. How it was built: `docs/gpu-spec.md`, "Build record"; how to write a game this way: `docs/gpu-spec.md`, "Games on the GPU".
- **Night and placing (7 Dec 2026):** checked in QEMU at 1x and 3x. Lamp glows used to spill over the top bar and status bar and were three hard rings; now one soft glow each, clipped to the map. Shots: `night-1x.png`, `night-3x-placing.png`, `placing-1x.png`.
- **Smooth ground (7 Dec 2026):** `ground.h` replaces the old pixel terrain picture (`terr`, `paint_tile` and the terrain palette are gone; `map_made` counts maps so the ground knows to start again). Each tile is drawn once at the current dots a point and kept (about 1.5 times the view's tiles); scrolling draws only new tiles, a new zoom draws them all (about 0.07 s on the Mac). Nothing saved changes. Sample sheet `build/oceanus-art/ground.png` (Paul approved); shots `ground-1x-day.png`, `ground-2x-night.png`. Mac check: `build/oceanus-art/cache-test.c` (scrolls and zooms with address checks).
- **Crisper ground and pads (7 Dec 2026):** Paul found the ground too soft under the buildings. It now has fine grain, pebbles lit from the top left, sharp dune crests and tighter edges. Each building stands on a level pad baked into the ground tiles (`gd_pads`): cut into sand and shore (shadowed step top left, lit bottom right), built up in craters and channels. When a building is added or removed, only the tiles round it are redrawn. Sheet: `build/oceanus-art/pads.png` (before on the left, after on the right). Shot: `pads-1x.png`.
- **Leak puff:** now drawn smooth and much easier to see.
- **Two copies at once:** the desktop reopens apps at login, and a test disk gathered two copies of Oceanus. The OS's "one copy per person" (desktop-spec, step 5 bit 5) fixes this once it's merged. Nothing to do in Oceanus.
- **The fly-through (phase 4, started 8 Dec 2026):** `oceanus/fly.h`. With the GPU, F or View > Fly Through shows the map's ground in 3D where the map view was; W/S/A/D or the arrows fly, E and Q climb and sink, dragging with the mouse looks round, F or Esc goes back. The colony's buildings stand on level pads, made from simple shapes in the 2D art's colours (`oceanus/fly_shapes.h`); the drone can't fly through them. Round the colony the ground is finer, with crisp pads and soft shadows under and beside each building. The mountains slope instead of standing as cliffs (3D only). At night lamps and windows glow and light the ground and walls round them. Fly down an ice mine's open shaft (Q over its middle) into the mines (`oceanus/fly_mines.h`): one network of winding tunnels joins every mine, with rails and ice carts; E back up the shaft to get out. Hooks in `oceanus.c` are marked "fly-through". How it's built and tested: `docs/gpu-spec.md`, "Build record", "Step 6".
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
