# Jetmobile: game spec

9 Dec 2026 · **Draft 1**, from Paul's original Apple II game and his notes. Nothing built yet.

Paul's choice, 10 Dec 2026: the game is called **Jetmobile** (it was called Jetcar until then).

A remake of **Jetmobile**, a game Paul wrote as a boy on his Apple II. You're a milkman with a jet-powered milk float. Load up, race down the road, dodge the traffic, then get the bottles to each doorstep on foot, Frogger-style.

Marked **(to check)**: guesses Paul may want to change. Marked **(Paul writes)**: placeholder lines for Paul's own.

## What we keep from the original

- **"My name is Dave. What's your's?"** Dave the dairy boss asks your name at the start, and uses it. Typo and all, as a nod. **(to check)**
- **The orders board:** each house wants a random number of bottles.
- **Loading the Jetmobile:** you choose how many bottles to take. That's the big decision.
- **Driving:** down the road, dodging traffic.
- **The doorstep run:** cross the road on foot with the bottles, and come back.
- **Heavy bottles:** every bottle you carry makes you slower.
- **Muck on the road:** slip, and a bottle drops and smashes. Go back for another.
- **Press S** still moves the Jetmobile, as a hidden nod. **(to check)**

## Tone

Paul, 9 Dec 2026: slightly irreverent, a bit ghetto and thug-ish. The milkman has attitude: shades, a gold chain, his cap on backwards. His line: *"I'm gettin' the milk delivered, bitches!"* **(Paul writes: more lines in this spirit)**

### Colin's lines (Paul writes)

Paul, 9 Dec 2026: milk puns, with a "dork", a "dingus" or a "beearch" thrown in. Placeholders:

- *"You just got pasteurised, dingus!"* (in the fight mock-up)
- *"Skim this, dork!"*
- *"Whey too slow, beearch!"*
- *"Udderly destroyed, dingus."*
- *"I'm the cream. You're the curdle, dork."*
- *"Semi-skimmed? Semi-skilled, beearch."*
- *"You've gone off, dork. Check your date."*
- *"Churn, baby, churn!"*

## The story

The town is **Cascadeville** (Paul, 9 Dec 2026).

Shown on the title screen. **(Paul writes)**

> Sleepy Cascadeville is still in bed. The cows have been up since four. The milk must get through.
>
> And there's only one milkman fast enough. He drives a milk float with a jet engine bolted on the back.

## A round

Each level is one morning's **milk round**. The sun rises as you play: finish before the town wakes up at 7 o'clock.

1. **The dairy.** Dave shows the orders board. You load crates onto the Jetmobile.
2. **The road.** Drive to each house in turn, dodging traffic.
3. **The doorstep.** Stop by the house. Grab bottles off the float and cross on foot.
4. **Back to the float**, and on to the next house.
5. **Back to the dairy** when you run out, or when the round is done.

### Loading: the big decision

- Mock-up: `docs/designs/jetmobile-dairy.png` (9 Dec 2026). The Cascadeville Dairy loading bay at dawn: Dave reads the orders off his clipboard, Colin carries a crate to the Jetmobile, the round chalked on a board, a 1950s MILK! IT'S ATOMIC! poster, and Hyper Dairy peeking round the door. Along the bottom, the riveted panel: the round on a green screen, the crates to load (◀ 3 ▶ = 12 PINTS), a LOAD dial, what too few and too many mean, and SPACE: HIT THE ROAD. **(to check)**

- Too few bottles: you must drive back to the dairy for more. That costs time.
- Too many: the Jetmobile is heavier. Slower to boost, longer to stop, and a crash smashes more.
- The orders board shows the total wanted. Some houses add to their order with a note on the step. **(to check)**

### Driving

- Mock-up: `docs/designs/jetmobile-driving.png` (9 Dec 2026). The same isometric street as the doorstep, so the two join up: the Jetmobile on full boost in the near lane with a flame down the road, Colin at the wheel, a car alongside, a green NO.12 sign by the gate and a dashed box on the road to stop in. The dashboard swaps LOAD for SPEED, JET HEAT is nearly full, and the screen says NEXT: NO.12, 60 YDS. **(to check)**

- A road three lanes wide, scrolling sideways (like the original's road). **(to check: or top-down)**
- **Traffic:** cars, a bus, tractors, a learner driver, a paper boy on a bike, cows crossing.
- **Jet boost:** a burst of speed with flames. It heats the engine; overheat and it splutters for a few seconds.
- **Crash:** you spin, lose time, and some bottles smash.
- A house sign appears ahead. Stop in the lay-by beside it. Overshoot, and you reverse (slowly, beeping).

### The doorstep run

The heart of the game. One screen: the float at the bottom, the house at the top, the road between.

- **A tilted 3/4 view** (Paul's choice, 9 Dec 2026): isometric, so the house fronts, cars and the milkman show their sides as well as their tops. The road runs corner to corner.

- **Take bottles off the float:** up to 6 at once. Each one makes you slower. **(to check: the numbers)**
- **Cross the road**, Frogger-style. Lanes of traffic, each its own speed.
- **The garden path:** hazards before the door.
- **Put the bottles on the step.** The house's number counts down.
- **Come back to the float** to finish the house.

So: carry lots and be slow, or carry few and make more trips. The same choice as loading, in small.

### Hazards on foot

Paul, 9 Dec 2026: the town fights back.

| Hazard | Does |
|---|---|
| Cars, vans, bikes | Knock you down: drop everything, start from the float |
| Muck | **Hidden**: you can't see it. You only find it when you slip, and drop a bottle |
| Dogs | Wake up and come after you. If one catches you, you drop a bottle |
| Cats | Scratch you if you get close. You flinch and drop a bottle |
| Birds | Swoop down at you from the rooftops and lamp posts |
| Kids | Throw things at you from gardens and windows |
| Garden gnome | Just in the way. Always the same smug face |

**(to check: what each costs, and which are in level 1)**

- **Character sheet** (9 Dec 2026, Paul away: "just go with it"): `docs/designs/jetmobile-hazards-sheet.png`, drawn by `tools/jetmobile/hazards.py`. Two poses each: the dog (asleep, chasing), the cat (smug on a post, scratching), the crow (pecking a bottle's foil top, swooping), the kid (taking aim with a catapult, lobbing an egg), the gnome (fishing, innocent; then turned to watch you, with a NO MILK THANKS sign). **(to check)**

## Hyper Dairy, the rival

The worst thing that can happen on your round.

- **Hyper Dairy** is a rival milkman. He tries to steal your customers.
- Now and then he turns up at a house on your round. **(to check: how often)**
- If he does, you have a **street fighter style fight** on the pavement.
- **Milk-themed moves** (Paul's choice, 9 Dec 2026): a crate swing, a bottle spin, and a gold top special. Silly but fierce. **(to check: the full move list)**
- Win, and you keep the customer. Lose, and he takes them. **(to check)**
- **His look** (Paul, 9 Dec 2026: "Great"): `docs/designs/jetmobile-hyper-sheet.png`, drawn by `tools/jetmobile/hyper.py`. Colin's opposite: taller, big shoulders on little legs, a spray tan, a huge quiff, a cleft chin and a glowing neon visor. A purple jumpsuit with a neon zip, a lightning badge and HD on his belt. A chrome milk tank on his back, with a hose to the **Hyper Spray** on his hip. Expressions: sneer, laughing ("MILK BOY!"), furious, pasteurised. Poses: arms folded, and the Hyper Spray.
- **(Paul writes: his lines)**
- Mock-up: `docs/designs/jetmobile-fight.png` (9 Dec 2026). Side-on like the arcade fighters, on the pavement outside the house, with the street watching: the customer at the window with a mug, the kid on the fence with popcorn, the cat, the dog barking, a crow on the lamp. Both floats parked either side. The HUD is riveted metal like the doorstep dashboard (Paul, 9 Dec 2026: keep the green phosphor and the dials): health as segmented bars on CRT screens (green for you, amber for him), gold tops for rounds won, a round clock dial, a GOLD TOP gauge, and the moves and combos on green screens. Move names land in big chrome letters. Redrawn with the cartoon cast (9 Dec 2026): Colin's crate swing against Hyper Dairy reeling back with milk in his face (`pose_reel` in `hyper.py`), the kid, the dog and the cat watching, and the Jetmobile from its sheet. **(to check)**

## Scoring

- Each bottle on a step: 100.
- A house done with no smashes: 500 bonus.
- **Tips:** some houses leave a coin under the empty bottle. Grab it on the way back.
- **Time bonus:** minutes left before 7 o'clock.
- **Gold top:** a rare order. Worth double, and Dave is very proud of you.

## Rounds

Seven to start, one for each day of the week. More later.

| Round | Where | New thing |
|---|---|---|
| Monday | Cascadeville village | Two houses. Learn the ropes |
| Tuesday | The high street | Buses, and the paper boy |
| Wednesday | Farm lanes | Tractors, cows, cow pats |
| Thursday | The seafront | Seagulls steal bottles; wet sand |
| Friday | The new estate | Dogs, gnomes, sprinklers |
| Saturday | Fog | You see the traffic late |
| Sunday | Everywhere | Gold tops, and the big finish |

**(to check: all of it)**

## The Jetmobile

- An old electric milk float, with a jet engine bolted on the back. Chrome, flames, a racing stripe.
- **Vehicle sheet** (9 Dec 2026): `docs/designs/jetmobile-vehicle-sheet.png`, drawn by `tools/jetmobile/vehicle.py`, in the cast's style: side, front and back, BOOST (stretched, wheels blurred, a big flame) and CRASH (tipped, a wheel off, bottles everywhere). EAT MY DUST on the back bumper. **(to check)**
- **Upgrades** between rounds, bought with tips: bigger engine, better brakes, a crate that doesn't smash, a horn that scares cats. **(to check: a nice-to-have)**

## Characters

- **You.** The milkman, with the name you typed. White coat, cap on backwards, shades, a gold chain and a gold tooth. Very fast legs, a big mouth.
  - **Character sheet** (Paul, 9 Dec 2026: "Colin is great"): `docs/designs/jetmobile-colin-sheet.png`, drawn by `tools/jetmobile/characters.py`. The characters are cartoons in the style of Paul's Nibble drawing: thick ink lines with round ends, flat warm colours with one highlight, a big head, about 3 heads tall. Turnaround, four expressions (smug, shouting, knackered, slipped), the doorstep and crate-swing poses, and his colours.
- **Dave.** The dairy boss. Proud of the Jetmobile, which he built in his shed. **(Paul writes: his lines)**
  - **Character sheet** (Paul, 9 Dec 2026: "He's great"): `docs/designs/jetmobile-dave-sheet.png`, drawn by `tools/jetmobile/dave.py`. Shorter and wider than Colin, a round belly, a tweed flat cap, a walrus moustache, rosy cheeks, Cascadeville Dairy dungarees over a striped shirt, rolled sleeves, green wellies, a pencil behind his ear and a spanner in his pocket. Expressions: proud, "Where's my milk?!", worried, laughing. Poses: reading the orders, and "Built her in my shed".
- **Hyper Dairy.** Your rival milkman (above).
- **The customers.** A face in the window of each house, cross if you're slow, happy if you're quick.

## The opening

Paul, 9 Dec 2026: an 80s action-show opening with a narrator, in the style of Knight Rider's, but with the Fallout look: a 1950s TV broadcast in green phosphor. Our own words, not the show's. About 56 seconds, cut to the theme's bars (140 BPM). Space skips it.

| Bars | Seconds | What |
|---|---|---|
| 0-3 | 0-7 | The TV warms up: a white line opens to the **PLEASE STAND BY** card (the Cascadeville Dairy Board, a milk bottle in an atom), with static. The bass pulses alone |
| 4-11 | 7-21 | The roll of a changing channel, then Cascadeville at dawn, the road empty, pushing in. The narration types out in a green phosphor box |
| 12-19 | 21-34 | The tune starts: the Jetmobile comes down the road at you. *"I'm gettin' the milk delivered, bitches!"* pops up |
| 20-23 | 34-41 | Hyper Dairy: his purple float slides in, and him in silhouette, visor glowing |
| 24-27 | 41-48 | Flat out, shaking: **THE MILK MUST GET THROUGH.** typed big. Then a spray can rattles and hisses, and **BITCH!** is sprayed over it in pink, tilted, going outside the lines, with drips running down (Paul, 9 Dec 2026) |
| 28-31 | 48-55 | A flash, an orchestra hit, and the logo slams down. The title screen stays, PRESS SPACE blinking |

The narration **(Paul writes)**:

> CASCADEVILLE. 5:59 AM. / THE TOWN IS ASLEEP. / THE COWS ARE NOT.
> ONE MAN STANDS BETWEEN THIS TOWN / AND A DRY BOWL OF WEET-A-BRIX.
> A LONER. A LEGEND. / LACTOSE TOLERANT.
> HE DRIVES A MILK FLOAT / WITH A JET ENGINE ON THE BACK.
> IN A TOWN WHERE HYPER DAIRY / MAKES THE RULES... / ...ONE MILKMAN / DELIVERS HIS OWN.
> THE MILK MUST GET THROUGH.

- Every scene is a CRT: scanlines, a dark edge, a little flicker and grain, and a roll with static at each cut.
- **Colin throws bottles** (Paul, 9 Dec 2026): once the Jetmobile is close and he's shouted his line, he throws three bottles out of the window, Molotov-style. You see each throw: he cocks his arm back with the bottle, flings it, reaches down for another. Each one bursts on the road behind in a splat of milk, a little fireball and smoke, with a whoosh, a smash and a boom. Then he stops, and straight away throws one last big one: a gold top, a huge fireball, a flash and the screen shaking, just before the cut to Hyper Dairy. It doesn't keep happening after that.
- Hyper Dairy's shot uses his cartoon, arms folded, lit by his own neon.
- A preview video was made from the mock-up art and the theme (9 Dec 2026, redone with the cartoon cast the same day). It isn't the game: the game draws the opening itself, from the same SVG pictures.

## The title screen

Big, loud, 80s.

- A dawn sky in pinks and oranges, with a sun rising behind the hills. A grid road running to the horizon.
- **JETMOBILE** in chrome letters, with a flame trail.
- The Jetmobile roars across, flames out the back, and the logo lands with a flash and a splash of milk.
- Press Space to start. Then Dave asks your name.
- Along the bottom: **"For my homie Colin, from Nibble."** (Paul, 9 Dec 2026)
- Mock-up: `docs/designs/jetmobile-title.png` (9 Dec 2026): an atomic-age dawn over Cascadeville, the water tower and the dairy with its giant bottle, the Jetmobile blasting down the road with a flame trail, a gold top flying off the back, JETMOBILE in chrome with atom rings, and THE MILK MUST GET THROUGH on a ribbon. The milkman has his head out of the driver's window (Paul: "he is YOLOing it"), one hand on the wheel, the other arm out of the window holding a bottle high, shouting his line. HYPER DAIRY SUCKS is sprayed on the water tower. The real logo would be drawn as an SVG, not typed in a font. **(to check)**

## The look

Paul, 9 Dec 2026: retro cool, not kiddy. Draft 1's flat cartoon look is out.

- **Isometric**, in the spirit of the old isometric RPGs of the late 90s. Our own art: no characters, logos or names from any real game.
- **An atomic-age town at dawn.** 1950s bungalows, picket fences, finned cars, atomic street lamps. A British twist: red pillar boxes, a milk float.
- **Gritty:** cracked tarmac, faded paint, rust streaks, grime, long dawn shadows, morning mist, warm window light.
- **The Jetmobile:** a chrome milk float with a glowing jet turbine on the back, tail fins and a roof beacon.
- **The dashboard** along the bottom: riveted metal, green CRT screens with scanlines, a LOAD dial, a clock racing to 7:00, a JET HEAT bar, the crates left on the float.
- Mock-up: `docs/designs/jetmobile-doorstep.png`. Paul, 9 Dec 2026: "looks good". Redrawn the same day with the cartoon cast (Colin with his basket, the hazards from their sheet) and ink outlines on the street, so the backgrounds match the characters. **(to check)** The game must sort what it draws by depth (nearest last), as the mock-up does.

## Screen and art

The same as Rex Rocket:

- Laid out at **320 by 200** game units, filling the window at any size.
- **Smooth SVG art**, drawn by Ink at the window's scale, on the GPU where there is one.
- Text in **Ada.64**.
- A missing or broken picture shows the "bad file" screen, never crashes.

## Sound

Through **Music Shop**, as standard MIDI files (no note tables).

- **Title theme** (built 9 Dec 2026): `disk/jetmobile/music/Theme.mid`, written by `tools/jetmobile/music.py` (which reuses Rex Rocket's MIDI writer). 80s chiptune in A minor, 140 BPM, 32 bars, 55 s: an octave-pumping synth bass, a square lead, a thin arpeggio, a saw harmony, gated drums with handclaps (Paul, 9 Dec 2026), and an orchestra hit when the logo lands. Its sections are timed to the opening (above). The title screen loops bars 12-27. **(to check: once heard)**
- **A tune for driving**, and a tighter, bouncier one for the doorstep run.
- **Each day** gets its own driving tune in time.
- **Effects:** the spray can (two rattles, then the hiss) for the opening's graffiti, jet boost, the engine spluttering, horn, the reverse beep, bottles clinking (more bottles, more clink), a bottle smashing, slipping, a dog barking, the milk splash.

## Keys

| Key | Does |
|---|---|
| Up / Down (or W / S) | Change lane; on foot, walk up and down |
| Left / Right (or A / D) | Slow down and speed up; on foot, walk sideways |
| Space | Jet boost; on foot, grab a bottle or put one down |
| P | Pause |
| M | Music on or off |

**(to check)**

## Levels

Text files in the package (`Rounds/1.txt` and on), editable in GS Edit, like Rex Rocket's levels. Each has the road (traffic, houses, muck) and each house's doorstep screen. Format to decide at build time.

## Build order

So each piece can be played before the next:

1. **The doorstep run.** One house, one road, bottles that slow you, muck that drops one. The core of the game.
2. **Driving**, between two houses.
3. **The dairy:** Dave, your name, the orders, loading.
3b. **The fight** with Hyper Dairy. **(to check: where it goes in the order)**
4. **A full round** and scoring.
5. **The title screen** and music.
6. More rounds and hazards.
7. Upgrades.

## Built in Tinker (12 Dec 2026)

Paul, 11 Dec 2026: get Jetmobile working as a game, written in Tinker, following the rules and best practice (`docs/tinker-best-practice.md`). Built overnight while Paul was away, so the choices below are *Claude's, for Paul to check*. It replaces the C title screen of 9 Dec (`build/jetmobile-step1`, never merged).

**Where:** `tinker/games/jetmobile`, a Tinker project, a folder for each job:

| Folder | Its job |
|---|---|
| `shared/` | the 320 by 200 units, colours, drawing in units, the keys, the checks' shape |
| `art/` | the cast as sprites; `art/cast` is made by `tools/jetmobile/tinkerart.py` from the approved sheets |
| `week/` | the seven rounds, as records |
| `round/` | one morning: orders, the float, the clock to 7:00, the score |
| `dairy/` | loading crates |
| `road/` | driving: lanes, boost and heat, crashes, the lay-by |
| `doorstep/` | the doorstep run, tilted 3/4, sorted by depth |
| `traffic/` | what's on the road, and drawing it |
| `hud/` | the dashboard |
| `title/`, `results/` | the title, Dave asking your name, and between rounds |
| `music/` | the theme (from `music.py`, now in Tinker), a driving tune and a doorstep tune |

**What plays:** the title, your name, then each day: the dairy, the road to each house, the doorstep run, back to the dairy when the float's empty, and the score. Seven days. Late at 7:00: try the day again. `open Jetmobile check` runs the checks in text.

**Choices made (Claude's, for Paul to check):**
- The road scrolls sideways (the original's way), side on, so the approved side-view art fits. The lay-by is a fourth lane beside the near one, only at the house: Down to pull in, then stop.
- The doorstep's numbers: up to 6 bottles; each makes you 20% slower; a dog runs a little slower than you empty-handed, faster than you with three. A car knocks you down and you drop the lot; muck, a dog or a cat costs one bottle.
- Space at the float takes one bottle a press; Space at the step puts them all down. A tip is a coin on the lawn by the step, a step off the path.
- A crate is 4 pints; the float holds 8. A crash smashes 1, plus 1 for every 5 pints carried.
- The clock: a minute of the round every 5 seconds, so a round has 5 minutes.
- Rounds are records in `week/week`, not text files: a build copies only the icon and licences.
- Traffic is drawn in Tinker in the cast's style (new art, not from a sheet). Houses are drawn in Tinker too.
- The window is fixed at 960 by 600 points (3 points a unit), so the sprites stay sharp.
- Dave speaks his line with VoxBox. Colin's line pops up on the title as the Jetmobile roars past. The dairy calls you by your name.
- S hits the road from the dairy, as the nod to the original.

**Not built yet:** the opening film, the fight with Hyper Dairy, birds and kids, upgrades, sound effects (there are no WAVs for it yet), a resizable window.

**Tested:** every file checks and the whole game builds with Tinker's own compiler outside GS/OS (`tkbuild`, 1.16 MB of code); the cast's pictures read in Ink (`tools/svgpng.c`). **Not tested:** running it. Paul: `tools/tests/jetmobile-test.sh`.

## Not in this version

- High scores saved
- Two players
- Mouse controls
