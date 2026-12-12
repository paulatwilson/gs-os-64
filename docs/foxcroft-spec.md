# Little Foxcroft

"The Unmaking of Little Foxcroft": a graphical adventure in the Sierra way, and the first piece of our own AGI-style engine. Paul's idea and outline, 8 Dec 2026. Built overnight, 8 Dec 2026.

Evelyn Highblossom walks about a little English village. You move her with the arrow keys or the mouse, and type what she should do.

## Playing it

- `/Main Drive/Apps/Games/Little Foxcroft` (or `open foxcroft` once it's in the name lists).
- Arrow keys: tap one and she keeps walking, King's Quest style; tap it again to stop. Hold one and she stops when you let go.
- Click anywhere on the ground: she finds her way there, round fences and posts.
- Type, then Return. Esc clears the line. Any key or a click puts a message away.
- Game menu: New Game, Sound, Quit.

### Words it knows

LOOK (on its own: the room), LOOK AT X, LOOK UNDER X, TAKE, LIFT, OPEN, CLOSE, READ, LISTEN (TO X), SMELL, TOUCH, TALK TO, GIVE X TO Y, BUY, EAT, DRINK, CLIMB, PUSH, KNOCK, SIT, SWIM, CATCH, WIND, CUT, TURN, TELL, INVENTORY (I), SCORE, HELP, SOUND, SAVE, QUIT, RESTART. Each has its other words ("examine", "pick up", "put ear to").

Tester's words, not in HELP: `GOTO 1` to `GOTO 6` jumps to a room; `GPU` says which painter is drawing (Foundry or Ink).

## The demo: six rooms, 45 points

| Room | What's there |
|---|---|
| 1 Evelyn's Cottage | The thatched cottage, roses, the picket fence with no gate, the gate itself leaning on the cobbler's door, chimney smoke once the fire's lit |
| 2 High Street | The post office (stamps and pickled onions), the Half-Crowned Hare and its swinging sign, the NOWHERE signpost |
| 3 The Green | The Old Oak (it gossips), St Aldhelm's with its clock running backwards, the bell tolling thirteen |
| 4 The Millpond | Fish jumping (kloop) with spreading rings, dragonflies, the mill wheel, the willow, the Bog-Barrow sign |
| 5 The Briar-Toll | The beechwood, the fog-hound drifting through the trees, the toll-stone, the wall of briars, a pile of beech logs |
| 6 Bramble Cottage | Inside (12 Dec 2026): cold, the grate full of ash. The armchair and its cushions, the hearth, the fire (animated), the Chimney-Hob. OPEN DOOR at the cottage, then walk in |

Map: 1, 2 and 3 run west to east. 4 is south of 2; 5 is south of 3 and east of 4. 6 is through the cottage door in 1.

The thread (puzzles.h):

| Do | Points |
|---|---|
| Lift the flowerpot by the door: a silver sixpence | 3 |
| Buy a ginger biscuit at the post office hatch | 5 |
| Listen to the Old Oak: gossip, and the hint | 3 |
| Take the watch glinting in the reeds | 4 |
| Wind the watch | 3 |
| Read the toll-stone: ONE TRUE THING | 2 |
| Take logs from the pile in the beechwood | 3 |
| Sit in the armchair, then search the cushions: the matches | 3 |
| Light the fire (with the logs and matches; PUT LOGS IN GRATE first, or it's done for her) | 4 |
| Give the ginger biscuit to the furious Chimney-Hob: he tells a true thing | 5 |
| Tell the briars the Hob's true thing | 10 |

Then the briars part, and walking east ends the demo.

The Hob's part is Paul's (12 Dec 2026): home is cold, logs from the wood, the matches down the armchair, the fire, the Hob shooting out and running round dropping soot, the biscuit to calm him, and his information. The biscuit no longer pays the briars: the Hob's true thing does (Paul's choice), so the stone now says ONE TRUE THING only, the oak's gossip points to the Hob, and the briars turn the biscuit down. The Hob's words are a first go, for Paul to rewrite.

## How it's made

### The engine

- `userland/apps/foxcroft.c`: drawing, walking, the frame loop, input, replies.
- `userland/apps/foxcroft/world.h`: reads the room files; the walkable ground.
- `userland/apps/foxcroft/parser.h`: verbs, small words, nouns.
- `userland/apps/foxcroft/puzzles.h`: flags, items, points.

The world lives outside the program, as AGI kept its logic and pictures in resources. A room is a text file in the package's `Rooms` folder (`disk/foxcroft/rooms/N.txt`):

```
name = The Millpond
picture = room4                 Pictures/room4.svg
music = Pond                    Music/Pond.mid
scale = 119 0.56 192 0.92       her size at two heights: perspective
walk = 40,118 95,118 ...        ground she can walk on (any number)
block = 86,150 92,150 ...       ground she can't
exit = 376 160 14 32 5 12 -1    step in the box: off to room 5 at (12, same y)
front = room4-reeds 110 124 60 60 176    drawn over her when she's behind it
door = room1-door 55 76 34 49           a door: pictures room1-door-0 (shut) to -3 (open)
person = pettigrew 85 129.5 front hatch   someone there: feet, view, the noun she answers to
look = The millpond: still, deep and copper-bright...
thing = pond,millpond,water | 240 176 | The water is very clear for about a foot...
say = swim pond | In late October? In a millpond with a sign about a Bog-Barrow? No.
```

A flag word in front of a `walk`, `exit` or `front` line makes it count only once that flag is set (`walk = toll ...`: the path through the briars).

A door (`door =`) is four pictures, swapped as it swings (110 ms each). OPEN DOOR and CLOSE DOOR, from near it, set and clear the flag `door`; so `walk = door ...` and `exit = door ...` are the way through, and `front = door room6-doorlight ...` is daylight on the floor while it's open. Through a door she comes out facing us, and an arrow still held is ignored until it's let go (or she'd walk straight back). A front piece with baseline 0 is always behind her.

Replies are looked for in order: the puzzles, then the room's `say` lines, then its `thing` descriptions, then a reply for the verb.

### Depth

Each front piece has a baseline. Evelyn's feet above it: she's behind it, so it's drawn over her. Her size follows `scale`, so she shrinks as she walks up the picture.

### Walking

Her feet must stay inside a `walk` shape and out of every `block`. Against an edge she slides along it. A click is found with a search over a grid of the ground (4 by 2.5 units), then straightened.

### Drawing

The game is 384 by 216 units: a 12-unit status bar, a 384 by 192 picture, a 12-unit parser line. It's fitted to the window at any size, black round it.

- **With the GPU** (paint_gpu): the room's background in a kept layer, drawn into it only when the room or size changes. Front pieces and Evelyn's frames as kept pictures (Foundry); the GPU shrinks her frames as she walks away. Everything else is Ink on the frame's canvas, drawn by the GPU: the words, the boxes, the smoke, the ripples, the fog-hound, the leaves, the clock's hands.
- **Without** (paint): the same picture with Ink. Background and front pieces are drawn once into dots and copied; Evelyn is drawn fresh at her size each frame.
- A kept picture hanging off the top or left of the window is cut on the GPU, not drawn by Ink (12 Dec 2026: Evelyn stepping in at a room's edge went slow and see-through). A kept picture bigger than a Foundry sheet is kept in tiles of up to 960 dots (12 Dec 2026). The kept pictures are let go at each new room, so only that room's (and Evelyn's frames as she uses them) take up sheets. They're let go again whenever the sheets fill (at most once a second), and what's on screen is kept again: at a big window size Evelyn's 72 frames don't all fit, and the fallback (Ink drawing her on the GPU every frame) ran out of Ink's own GPU sheets and left her gradient fills out, so she looked see-through (Paul's screenshot, 12 Dec 2026). Before that, the new art filled Foundry's 16 sheets by the Briar-Toll, and everything after was drawn by Ink every frame: the game crawled there (Paul, 12 Dec 2026).

All words in Ada.64. The parser's cursor is Ada.64's U+F814, the IIe checkerboard, blinking.

### The new art (12 Dec 2026)

In the game since 12 Dec 2026 (not yet seen running: compiled, and every picture read and timed by Ink with `tools/foxcroft/try-art.sh`).

- `python3 tools/foxcroft/install.py` writes the pictures into `disk/foxcroft/pictures` and the `front =` and `door =` lines into the room files: the six rooms and their pieces (`rooms2.py`), the carp (`fish.py`), Evelyn and the Fog-Hound (`cast/`). docs/designs/foxcroft/README.md has the drawing scripts.
- **Figures**: eight views (front, front-right, right, back-right, back, back-left, left, front-left), each standing (frame 0) and eight steps: `Pictures/evelyn-VIEW-N.svg`. 48 by 72 units, feet at (24, 67.5). A step frame is 5.625 units of walking (45 a cycle, as before). Frames are read when first wanted. Her view follows the way she's moving, to the nearest 45 degrees.
- **The Fog-Hound**: `hound-right-N.svg`, 72 by 72 units, loping left to right, fading in and out.
- **The fish**: `fish-0` to `fish-11`, 48 by 40 units, 75 ms each; then two long rings from Ink.
- Still Ink's: smoke, leaves, the pub's sign, the clock's hands, the glint, dragonflies, mist.
- **Weight**: rooms are 220 to 885 KB and 130 to 500 gradients each, so Ink's limit went from 128 gradients a picture to 1024 (`svg.c`). Ink reads a room in about 5 ms and draws it in 40 to 80 ms at 1536 by 768 (the old ones: 33 to 49 ms), once a room. A figure frame (about 80 KB) reads in half a millisecond and draws in 2. No slimming needed. Room 2 is 885 KB: Ink's limit is 1 MB a picture.
- Not used any more, still in `disk/foxcroft/pictures`: `evelyn-side-0` to `-6` (the old side view).
- **People in rooms** (`person =`): Mrs Pettigrew behind her hatch on the High Street (Paul's choice, 12 Dec 2026): she stands inside, and the door (`room2-postdoor`, baseline 130, the hatch a hole in it) is drawn over her, so only her head and shoulders show. The ground in front of the door is blocked, so Evelyn stays in front of it. She idles (170 ms a frame), faces her own way until Evelyn comes within about 70 units, then turns to her, and talks (110 ms a frame) while the narrator's box is up after TALK TO, KNOCK ON or OPEN her noun (the hatch), or BUY or GIVE, for about as long as the words take to say. People, front pieces and Evelyn are drawn furthest first. install.py writes their standing, idle and talk frames, 8 views each (PEOPLE).
- **The Chimney-Hob** (`person = fire hob ...`, `run = !calm hob ...`, `shout = hob ...`): once the fire's lit he appears in front of it and runs round the room's `run` points, shouting a `shout` line every 2.2 s over his head, and dropping soot (marks on the floor that stay, each with a puff). Given the biscuit, the run stops and he walks back to his own place by the hearth and idles. His frames are cut down to 72 by 112 cm round him (install.py, CROP): a figure's size is read from its first frame.
- **The fire**: drawn by the game over the logs piece (`front = laid room6-logs ... 0`): a glow, nine flickering flames in three colours, sparks. Until it's lit, room 6 has a cold blue cast; after, a flickering warm one. Room 1's chimney smokes only once it's lit.
- Front pieces with baseline 0 are drawn first, under the room's own life. Flags can be `!FLAG` (until it's set), on block lines too: the briars are `!toll`, so they're no longer a special case in the code.
- Not in the game yet: Evelyn's idle, talk and take cycles (and sitting); Mr Tredwell, the Wisse and the ghosts; the name-wisps.

### The old art (tools/foxcroft/)

Everything is SVG, made by Python with only its own library, and kept to what Ink reads (gradients yes; text, filters, dashes no).

- `evelyn.py`: her walk cycles. Side (flipped for left), front and back; six frames and a standing one each, 48 by 72 units, feet at (24, 70). Worked out from joint angles each frame; the hair and skirt move a beat behind her steps.
- `rooms.py`: the five rooms, their front pieces and the title. It writes the `front =` lines into the room files.
- `nature.py`, `letters.py`, `svg.py`: sky, downs, trees, grass and mist; a hand-cut stroke alphabet for signs (NOWHERE, POST OFFICE, TOLL); the SVG writer.

### Music and sounds

- `tools/foxcroft/music.py`: four MIDI songs for Music Shop, soft instruments only (celesta, vibes, music box, flute, warm pad, plucked bass, pizzicato).
  - Theme, "The Unmaking": D minor, 3/4, the title and the end.
  - Village: G, lilting: the cottage, the High Street, the green.
  - Pond: E minor, slow and watery.
  - Wood: A minor with a flattened second: the Briar-Toll.
- `tools/foxcroft/preview.c`: plays a MIDI file through Music Shop's own synth (gmsynth.h on the Ensoniq chip) on Linux or a Mac, into a WAV. So songs can be heard as GS/OS plays them.
- `sounds/foxcroft/`: recipes for `tools/build-sounds.py`: kloop, splash, three birds (robin, wren, blue tit), two footsteps, chime, bell, rustle, coin, crunch, tick, magic, hatch.
- Birds sing every few seconds in the outdoor rooms; fish kloop at the pond; steps on every footfall.

## Tested

- Built on Linux with the tree's own Makefile.
- In QEMU (TCG), 2D screen, no GPU: the title, every room, walking by keys and by clicks (round the fence through the gate gap), the depth pieces, every exit, the whole puzzle thread to 30 of 30, the ending. Sound recorded with QEMU's WAV output: music and effects throughout.
- In QEMU with virtio-gpu-gl (virgl, on software GL under Xvfb): `GPU` answers "Drawing with the GPU (Foundry)"; the title, the cottage, the millpond and the Briar-Toll, walking, and full screen all look the same as with Ink.
- Not tested: a front piece too big for a Foundry sheet (over 1000 dots, so full screen at 4K): it should fall back to Ink on the GPU.
- Not tested: on Paul's Mac, with hvf and the Mac's own GPU.

## Next

- Save and restore ("The Wisse's ledger").
- More of Paul's outline: the Wisse's Salt-House, the Market of Unspoken Things.
- People in rooms: a Hob by the fire, the ghosts. Evelyn's idle, talk and take cycles.
- Room scripts in the room files, so puzzles move out of C too.
- Priority bands drawn from the picture, as SCI did, rather than front pieces.
