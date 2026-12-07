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
4. **3D fly-through.** Fly a drone through the colony and the mines in first person. It's the test bed for the Doom port.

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
