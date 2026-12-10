# Rex Rocket: game spec

7 Dec 2026 · **Draft 2**, Paul's decisions from his first play. **Build steps 1, 1b and 2 built** (7 Dec): pushing, level 1 reworked, the test harness and the level checker; smooth SVG art filling the window; then six weapons and the battery meter. Waiting for Paul to play step 2.

A side-scrolling platformer in the spirit of the early 90s shareware games (Duke Nukem, Commander Keen). Our own game: our own hero, villain, robots, city, art and music.

Marked **(to check)**: guesses Paul may want to change. Marked **(Paul writes)**: lines that are placeholders for Paul's own.

## What changed from draft 1

- Draft 1 couldn't be finished: level 1 had a crate on the edge of a building, a wall 3 tiles high, and Rex can only jump 2. Now crates can be **pushed**, and every climb is checked for it.
- No gun. Six **nerdy weapons**, running on one battery meter.
- **Chips and disks** build a **hacking machine** over the game. Each level ends with a **hack** at the exit.
- **Shrapnel**, Rex's wrist computer, briefs him and gives tips.
- **Easter eggs:** band stickers on Shrapnel's case, and **Maddox Grim's record shop** hidden in every level.

## The story

Shown on the title screen.

> Neon City, 1993. Dr Sprocket has switched every robot in town to EVIL. The police are hiding. The army is on holiday.
>
> Good thing Rex Rocket is in town. And Shrapnel is on his wrist.

## The opening (8 Dec 2026)

Paul's choice, 8 Dec 2026: the title opens like an 80s action show's titles, over the theme. "NEON CITY, 1993", then each star slams in on a bar with a flash and speed lines, in a frame of their colour, drifting slowly while their caption types out: Rex ("as himself"), Shrapnel, Maddox Grim, Maddox and the Reapers ("music by"), then Dr Sprocket's robots. Then the logo lands with a flash and the title screen stays. Paul, 8 Dec: the first cuts were too fast; each character gets their moment: 4 bars (6.4 s) each, the city 2, 22 bars (35 s) in all. Space skips it. The theme starts again from the top with it, and the cuts are timed by the clock (Music Shop can't say where a song is). The big pictures are `disk/rexrocket/pictures/*.svg`, installed as `Pictures/star-*.svg`. Code: "The opening" in `rexrocket.c`.

## Rex

- Flat-top hair, sunglasses, red vest, blue jeans. Swaggers, talks too much.
- **Health:** 8 pips. Robots and spikes take one; acid takes everything.
- **No lives.** Die and the level starts again, with the score and parts he had when it began.

## Keys

| Key | Does |
|---|---|
| Left / Right (or A / D) | Run. Into a crate: push it |
| Z, Space or Up (or W) | Jump. Hold for a higher jump |
| X (or J) | Fire |
| 1 to 6, or Tab | Take a weapon found in hand; Tab goes to the next |
| Down (or S) | Duck. Also drops through a ledge |
| Up at a door | Go in: the exit terminal, or the record shop |
| Up by Maddox | Talk to him |
| P | Pause |
| M | Music on or off |
| Return | Skip Shrapnel's typing (once: all of it; twice: close) |

## Crates

- **Wooden crates** (`C`): push them, or break them open with a weapon for a goodie.
- **Steel boxes** (`K`): push them only. Nothing breaks them, so the box a climb needs can't be lost to a stray shot.
- Pushing: walk into one on the ground and keep going. After a short shove (1/8 s) it slides a whole tile, and Rex follows at its pace, slowed to a shove. Keep holding and it goes on, tile by tile. So a crate always stops on a whole tile.
- A crate stops at walls, other crates, robots and items, and falls off edges.
- A falling crate lands on anything that isn't air. So acid holds it up, and it can bridge an acid pit. **(to check)**
- Crates and boxes stand on each other, so two can make a step 2 tiles high.
- **A stack can't be pushed** (Paul, 7 Dec): only a crate with nothing on top moves. A stack stays where it's built.
- The Arc Glove's spark knocks the top crate off a stack (Paul, 7 Dec; "Weapons").
- When what a crate stands on goes (a crate broken, a door opened), it falls.

### No dead ends

Paul's rule (7 Dec): if Rex can ever get stuck, the level is wrong.

- From anywhere Rex can get to, he must still be able to reach the exit.
- Having to die to start again counts as stuck.
- The level checker tests this for every level (below, "Testing").

Push-only boxes make it easy to get stuck: any box Rex can get round, he can push into a corner. So levels keep to these:

- A box a climb needs sits in a **corridor 2 tiles high**, ending at the climb. Rex can't jump over it there, so the only push is the useful one.
- Climbs use **steel boxes**, so a stray shot can't lose them.
- Loose wooden crates go where they can't block anything. (The checker caught one in draft 2's first try: a crate pushed through the red door jammed the tunnel.)
- Any climb more than 2 tiles high needs a box.

## Weapons

Rex starts each new game with nothing. Each weapon is found once and kept for the rest of the game.

| Weapon | Found in (for now) | Range | Does |
|---|---|---|---|
| **Keytar** | Level 1, on the first rooftop | Long | Fires sound waves. Each shot plays a note through Music Shop, walking up a little riff, so a fight sounds like a solo. Average power |
| **Arc Glove** | Level 2 | Short (about 5 tiles) | A home-made Tesla coil on his wrist. The spark leaps from the first robot it hits to up to 2 more close by |
| **Debugger** | Level 3 | Long | A chunky handheld that fires a slow beam of code. A robot it hits freezes, flashes **SYNTAX ERROR** and falls apart. Strongest; best against turrets. Slow to fire |

**Three more** (Paul, 7 Dec, step 2), so six in all:

| Weapon | Does |
|---|---|
| **Hair Gel** | Paul's idea: Rex's secret, in an exploding pot. Lobbed; it sticks where it lands (wall, floor or robot), fizzes, then goes off, breaking crates and cracked walls close by |
| **Flash Cam** | An instant camera (our own, with our own neon stripe; not named for any real brand). The flash freezes every robot on screen for a moment, and a photo whirrs out |
| **Boombox** | Carried by the handle. One big bass drop rolls out in a ring, knocking robots back and drones down. Slow to recharge |

- **The Arc Glove moves stacks** (Paul, 7 Dec): its spark knocks the top crate off a stack, so a stack can be taken apart.
- **Designs** (7 Dec, Paul: "looks great"): `tools/rexrocket/weapons.py`, each weapon to pick up (16 by 16), in Rex's hand, and what it fires, all SVG at game size. Its sheet: `build/rexrocket/draft2/art/weapons.png`. Rex's arm holds whatever it's given (`rex_top(held=...)`), with the hand at 0 0.

- **One new weapon a level** (Paul, 8 Dec): Keytar in level 1, Arc Glove in 2, Debugger in 3, Hair Gel in 4. Flash Cam and Boombox wait for levels 5 and up. In levels 2 to 4 each sits where draft 1 had its blaster (`G`, no longer a tile; it stopped those levels loading).
- Before a weapon is found, Rex can't fire. Weapons are kept from level to level; dying puts back what he had when the level began.
- The bar shows the weapon in hand, the charge meter, and the batteries in his pocket.
- Breaking cracked walls and wooden crates works with any weapon.

### Charge and batteries

Paul's rules (7 Dec): no ammo. Weapons run on charge, and batteries top it up.

- **One battery meter** for every weapon (Paul's pick). Each shot takes a bite; the bigger the weapon, the bigger the bite.
- **The Keytar never uses charge**, so running flat can never leave Rex stuck (with "any weapon breaks walls and crates", that keeps "No dead ends" true).
- **A battery** (`+`) fills the meter. If it's already full, the battery goes in his **pocket** (up to 3), and a pocketed one is used as soon as a shot needs it.
- **Every robot drops a battery** when it blows up (Paul's idea), and wooden crates sometimes hold one.
- Flat, with an empty pocket: a click, and "OUT OF JUICE." **(to check: the sound)**

| Weapon | How it fires | Wait between shots | Charge | Damage |
|---|---|---|---|---|
| Keytar | Straight, fast | 0.18 s | none | 1 |
| Arc Glove | A spark, up to 5 tiles ahead, then on to 2 more robots within 3½ tiles | 0.27 s | 6 | 1 each |
| Debugger | Straight, slow; "SYNTAX ERROR" on a hit | 0.67 s | 10 | 3 |
| Hair Gel | Lobbed; sticks to a wall or a robot; goes off after 0.75 s, reaching about 1½ tiles | 0.5 s | 12 | 3 |
| Flash Cam | Every robot on screen stops for 2 s (the boss, ⅔ s), harmless while stopped | 1 s | 30 | 0 |
| Boombox | A ring 4½ tiles round Rex; knocks walkers back | 1.5 s | 25 | 1 |

All **(to check)** once played. One table in the code (`weapons[]`): a new weapon is a new row and, if it fires in a new way, one more case.

- **With no robot in reach, the Arc Glove's spark strikes the first solid tile**: a crate with more on top knocks the top one off, away from Rex; otherwise it hits the tile like any shot.
- Not yet: the Keytar's notes walking up a riff, and sounds of their own for the new weapons (they borrow the game's effects for now). **(to do)**

## The hacking machine

Built over the whole game from **chips** (`c`) and **disks** (`*`, the old floppies). Each level's hack needs the next stage built.

| Stage | Level | Looks like | Needs |
|---|---|---|---|
| 1. The board | 1 | A bare circuit board and a boot disk | 2 chips, 1 disk |
| 2. Keyboard and screen | 2 | The board in a case, a tiny keyboard and screen | 3 chips, 1 disk |
| 3. The modem | 3 | Add a modem with blinking lights | 3 chips, 1 disk |
| 4. The full computer | 4 | A proper home-made computer | 4 chips, 1 disk |

- Each level hides **2 spare parts** on top of what it needs. Spares carry forward, so missing one isn't a dead end.
- Parts are counted, not named: any chip is a chip.
- The bar shows chips and disks held, and a little picture of the machine at its current stage.
- At the exit, if parts are short, Shrapnel says what's missing: "NEEDS 1 MORE CHIP".

## The hacks

At the end of each level Rex plugs the machine into the **exit terminal** (`E`). A hack **can't kill Rex**. Failing just means another go. Every hack is gentle: this game is meant to be fun. **(to check: the difficulty, once played)**

| Level | Hack | How it plays |
|---|---|---|
| 1 | **Automatic** | Plug in and watch: lines of code scroll on Shrapnel's screen, a progress bar, Shrapnel's commentary. It teaches the idea |
| 2 | **Wire puzzle** | A 5 by 4 grid of wire tiles. Rotate tiles (arrows to move, Space to turn) to join the power on the left to the door on the right. A generous timer; it starts again if it runs out. No robots |
| 3 | **Code match** | Three slow columns of hex scroll past. Stop each on the code Shrapnel shows (Space). A miss costs a second. A few robots trickle in, slowly, and the hack pauses while Rex fights |
| 4 | **Sprocket's mainframe** | After the boss: a short wire puzzle, then two columns of code match, as a victory lap. No timer |

## Shrapnel

Rex's wrist computer, and his friend. In the spirit of the wrist computers and talking cars of 80s and 90s TV, but our own design.

- **The case:** chunky and home-made. Gaffer tape, safety pins, a studded strap, and band stickers (Easter eggs below).
- **The screen:** amber phosphor, with scanlines and a slight flicker. It boots with a beep and types letter by letter, with chip-tune bleeps through Music Shop.
- **Her face:** amber, on her screen. An undercut with a spiky fringe, heavy eyeliner, a nose ring, a cheeky grin. She blinks, rolls her eyes and winks.
- **Her personality:** sharp, sarcastic, fiercely loyal. The brains to Rex's bluster.

### When she appears

- **Level briefing:** fills the screen at the start of each level. The mission, the machine stage to build (with its picture), the parts needed, and the weapon to find.
- **Tips during play:** a small pop-up in a corner, now and then, never during a fight: the first push, the first chip, the weapon found, low health, the exit reached without enough parts, the shop found.
- **Hacks:** she runs them with Rex and talks him through.

### Her lines (Paul writes)

Placeholders in the right spirit:

- Level 1 briefing: *"Wake up, Rex. The city's on fire and your hair's still perfect."*
- First push: *"Lift with your legs. Oh wait, you're not lifting. Carry on."*
- Low health: *"You're leaking. Find a soda."*

## Easter eggs

### The stickers

Four stickers on Shrapnel's case, a tribute to Paul's favourite bands: **Depeche Mode, Pet Shop Boys, New Order, The Clash**.

- The band names in our own letters, on our own sticker shapes and colours. **No real logos and no album art** (they belong to the bands and their designers).
- Shrapnel may drop a song title now and then as a nod. Titles only, never lyrics.

### The sticker close-up

During any briefing, **Down, Down, S** turns Rex's wrist over: the back of Shrapnel's case, big and sharp, every sticker in detail. Shrapnel: *"Oi. Eyes up here."* (Paul writes)

The combo is printed on a flyer in the record shop's window.

### Maddox Grim's record shop

Hidden in **every level**: behind a cracked wall, down a secret drop, or up a crate climb. Its door is `M` in the level file. Up at the door goes in.

- **Inside:** a tiny shop on one screen. Racks of records, the flyer in the window, a counter, and posters a bit ripped (torn corners, a slit or two):
  - the four bands, with the same pictures as the stickers (the rose, the striped glasses, the 5¼ inch disk, the guitar), names in our letters;
  - over the counter, Maddox's own: **Maddox and the Reapers, 1981**, a gold record with a scythe behind it, in rays of light.
- **Its own music:** a laid-back shop tune, while inside.
- **Maddox Grim**, once frontman of **Maddox and the Reapers**. A faded New Romantic dandy decades on, our own character in that era's spirit: an old hussar-style jacket with tarnished gold braid over a frilly shirt gone grey, a monocle on a gold chain (Paul, 7 Dec: in place of the white stripe across his nose, which looked strange), a long grey ponytail, reading glasses on a chain, a tricorn hat on the counter.
- **He potters:** flicks through records, polishes a 7" on his sleeve, does a stiff little dance when the tune kicks in.
- **His voice:** grand and theatrical, as if it's still 1981 and he's on telly. *"Ah. A customer. We get one a decade."* (Paul writes)
- **Up by Maddox:** he gives that level's gift, once.
- Up at the shop door leaves, back where Rex came in.

**Built (8 Dec 2026, Paul's choice: a walk-in room).** Up at `M` puts the level aside exactly as it is and Rex is in a one-screen room (`shop_room` in `rexrocket.c`): he runs and jumps as anywhere, the two record racks are ledges, and he can't fire. The room's pictures are drawn by `tools/rexrocket/shop.py` (the room, the counter, Maddox in three poses, the door with RECORDS in neon), and the Reapers' poster and the four band posters hang on the wall. Maddox stands behind his counter, still or polishing a 7-inch, and does a stiff little dance for a few seconds whenever a new song starts. Up at the counter: that level's gift, once (1,000 points; `kit.gifts`). Up at the door: back where Rex came in, with what he has (cards, health), and the level's tune from the top. Inside, the record shop songs (below, "Music") play at random, a different one as each ends: `theme_song_ms` in `apps/common/theme.h` reads how long a song runs. Each level has one shop door (level 1: on the girder ledge by the crate and pizza; 2 to 4 placed in their drafts); the level checker now also says if the shop's door can't be reached. Maddox's lines are placeholders.

**The band posters (8 Dec 2026).** Four gig posters side by side between the window and the Reapers' poster, each taped up, a corner torn and a slit in it: Depeche Mode (dark, the rose), Pet Shop Boys (orange, the striped glasses), New Order (pink, the 5¼ inch disk), The Clash (olive, the guitar), with the same drawings as the stickers, the names in our letters and made-up nights in Neon City. One picture, `disk/rexrocket/pictures/bands.svg` (`bands()` in `closeups.py`), installed as `Pictures/poster-bands.svg`. No logos and no album art.

### Maddox's gifts

Just for fun: they don't help in the game. **(Paul writes: the gifts and the made-up song titles)**

| Level | Gift (placeholder) |
|---|---|
| 1 | An Ensoniq synth chip |
| 2 | A rare 7" single: a made-up song by one of the four bands |
| 3 | A long-forgotten sweet or bubblegum |
| 4 | His old tour jacket |

- They go on a **trophy shelf**, seen from Shrapnel's screen (Return during a briefing, or from the pause screen).
- A full shelf gets a special line from Shrapnel.

**The trophy shelf, built (8 Dec 2026)** on the pause screen (P). Made to grow to 20 levels or more (Paul, 8 Dec): a cabinet of shelves, five gifts to a shelf, with as many shelves as the levels need (one now, four for 20). Each gift given stands on its shelf, a question mark for each not yet. Over it: PAUSED, and MADDOX'S GIFTS with how many of how many. The arrow keys (or WASD) move a gold frame from gift to gift, and the one picked shows its level and name below ("NOT YET" if not given); it opens on the newest gift. A full cabinet puts Shrapnel's line in place of the count (a placeholder: "A FULL SHELF. YOU ABSOLUTE NERD."). The gifts' pictures, drawn at 24 by 24: the synth chip, the 7-inch in its sleeve, the bubblegum in its wrapper, the tour jacket on a hanger (`gift-1` to `gift-4` in `shop.py`), and one shelf (`trophy-shelf`, 250 by 12) that the game puts up as often as it needs. A new level adds a gift name to `gift_names[]` and a `gift-N` picture. From a briefing's Return comes with Shrapnel's briefings (step 4). The gifts carry over from level to level and start again with a new game.

## Close-ups

Big, shaded pictures of the characters, to show them off and show what GS/OS can draw (Paul, 7 Dec). SVGs drawn by GS/OS's own Ink at the window's full size, with gradients (added to Ink for this), see-through layers and rotation; not pixel art.

- **Rex Rocket**, **Shrapnel** (her face, wide and sharply drawn, on the amber screen of her taped-up case, with scanlines, on his wrist; "HI REX." and GS/OS's own cursor, the checkerboard of Ada.64's U+F814) and **Maddox Grim** (with his monocle), each 600 by 760, the name in our letters along the bottom.
- **Maddox and the Reapers**, the poster from his wall, 640 by 880: a gold record in a sunburst, a scythe behind it, the band in silhouette in front (the young Maddox in his tricorn, with his ponytail), MADDOX AND THE REAPERS in gold and red, 1981, ripped at the corners and taped to the wall. The record's label: MR, 33 1/3.
- **The stickers** on the back of Shrapnel's case, 900 by 640, slapped on at angles, overlapping, corners coming up, a strip of gaffer tape:
  - **Depeche Mode:** our own drawing of a red rose
  - **Pet Shop Boys:** dark glasses with white stripes along the lenses
  - **New Order:** a stylised 5¼ inch floppy disk (the shop's poster too)
  - **The Clash:** our own electric guitar
- Names in our 5 by 7 letters (pictures can't hold text). No logos and no album art.
- Made by `tools/rexrocket/closeups.py` into `disk/rexrocket/pictures/` (also `cast.svg`, all three side by side at 1920 by 1080). Not in the game yet: where they're shown (title screen, briefings, the sticker close-up) is decided at steps 4 and 6. **(to check)**

## Screen

- Laid out at **320 by 200** game units: a play area of 320 by 176 (20 by 11 tiles of 16 units) and a 24-unit bar along the bottom.
- **Fills the window at any size** (Paul, 7 Dec, step 1b), keeping the 16 by 10 shape: black bars only where the window's shape differs. Always 20 by 11 tiles.
- **Smooth, not blocky** (Paul, 7 Dec: "same vibe, just less blocky and more GS/OS cool and slick"). Every tile, sprite, pick-up and layer of the backdrop is an SVG in the package's `Pictures` folder, made by `tools/rexrocket/sprites.py` in game units. Ink draws each once at the window's scale into a cache, then the game copies it each frame (flipped, upside down or flashed white as needed). A resize redraws the cache.
- **Drawn by the GPU where there is one** (GPU step 4, bit 4; `docs/gpu-spec.md`, "Build record"). The same picture: each picture is kept on the GPU once at the window's scale (flipped, upside-down and white copies too) and drawn by it each frame; boxes are GPU fills; text and Ink's shapes are drawn on the frame's Ink canvas, which the GPU draws in order with the rest (GPU step 7, 8 Dec 2026: no layers any more), and words and shapes drawn the same as last frame (the bar, the title) are kept on the GPU, so they cost only a draw. With no GPU, or the window server drawing with the CPU, Ink draws it as above. Frames come as fast as the screen takes them (`tb_want_frames`); the game still steps 60 times a second by real time.
- **Rex's legs bend** (Paul, 7 Dec): each leg is a thigh and a shin of fixed lengths, posed by angles, so a knee always bends the right way; the boot tilts with the foot. His body drops as his knees bend, so his planted foot stays on the ground. The run is six steps (heel strike, knee giving, push, toe off, heel kicked up, swing through), the back leg the same steps half a stride later; 0.4 s a stride.
- **Text in Ada.64**, GS/OS's own font (Paul's call), drawn by Ink.
- A missing or broken picture shows the "bad file" screen with its name, never crashes.
- **The bar:** health, score, key cards, the weapon in hand, chips and disks, the machine's picture, the level name.

## The levels

Four levels for now; Paul wants at least 20 in time. Text files in the package (`Levels/1.txt` to `4.txt`), editable in GS Edit. Up to 200 tiles wide by 40 tall.

1. **Downtown.** Streets and rooftops. The Keytar. Walkers and drones. Reworked for step 1, with Rex unarmed: the overpass (a steel box to push to the first building), rooftops over acid, ledges up to the red key, the red door, the tunnel (the second box), and a stack up to the pizza. No cracked walls on the way. The Keytar sits on the first rooftop, past the first box, so Rex starts unarmed and finds it before the first robot (Paul, 8 Dec).
2. **The Sewers.** Acid, ledges, turrets. The Arc Glove.
3. **Robot Factory.** Belts, spikes, all three key cards. The Debugger.
4. **Sprocket Tower.** A climb, the boss, then the mainframe.

### Level file format

```
DOWNTOWN              <- line 1: the level's name
0                     <- line 2: the theme (0 city, 1 sewer, 2 factory, 3 tower)
....tiles....         <- the map, one line per row, all the same width
```

| Char | What |
|---|---|
| `.` | Air |
| `#` | Wall |
| `=` | Girder |
| `-` | Ledge: jump up through it, stand on it, Down drops through |
| `%` | Cracked wall: shoot it 3 times |
| `C` | Wooden crate: push it or break it |
| `K` | Steel box: push it |
| `^` | Spikes |
| `~` | Acid |
| `<` `>` | Conveyor belt |
| `r` `b` `y` / `R` `B` `Y` | Key cards / their doors |
| `s` | Soda: one pip |
| `p` | Pizza: full health |
| `c` | Chip |
| `*` | Disk |
| `1` to `6` | A weapon: Keytar, Arc Glove, Debugger, Hair Gel, Flash Cam, Boombox |
| `+` | A battery |
| `@` | Rex starts here (one) |
| `E` | Exit terminal (one; level 4's appears when the boss falls) |
| `M` | Record shop door (one) |
| `W` `D` `T` | Walker, drone, turret |
| `X` | The Mega-Mech (level 4) |

A level the game can't read shows "Bad level file" and the line, rather than crashing.

## Robots

| Robot | Health | Points | Does |
|---|---|---|---|
| Walker | 2 | 100 | Walks its floor, turns at walls and edges |
| Drone | 1 | 150 | Bobs until Rex is near, then swoops |
| Turret | 3 | 200 | Fires along its row every 1.5 s when Rex is in front of it |
| Mega-Mech | 40 | 5,000 | Stomps side to side, fires a spread, jumps when hit hard. Dr Sprocket in a glass dome |

Weapon damage: "Charge and batteries".

Touching a robot takes a pip; then Rex flashes and can't be hurt for 1.2 s.

## Scoring

Robots as above. Chip 100, disk 100, cracked wall 50, crate 25, soda 50, pizza 100, key card 250, weapon 500, Maddox's gift 1,000. A hack done: 1,000 plus 100 for each pip of health left.

## Rex's one-liners (Paul writes)

Placeholders, in capitals in Ada.64: level start ("TIME TO ROCK."), soda ("FIZZY. LIKE MY PERSONALITY."), pizza ("EXTRA CHEESE. EXTRA ME."), key card ("SHINY."), door ("ACCESS GRANTED. OBVIOUSLY."), crate ("SPECIAL DELIVERY."), hurt ("OW. RUDE."), dying ("I MEANT TO DO THAT."), hack done ("REX HAS LEFT THE BUILDING."), boss ("SCRAP METAL. NEXT.").

Shrapnel's lines and Rex's take turns: when she's talking, he doesn't.

## Sound

**New music (8 Dec 2026).** `tools/rexrocket/music.py` writes each level's tune and five record shop songs as MIDI files into `disk/rexrocket/music/` (Paul heard them as MP3s and liked them). Levels: Downtown (driving synthwave, A minor, 132), The Sewers (slow, drips, a clarinet, D minor, 92), Robot Factory (industrial, bleeps, a guitar riff, C minor climbing to D minor, 140), Sprocket Tower (organ, chugging guitars, a heroic lead, B minor, 156); each 32 to 36 bars in 4 or 5 sections, so not quick to repeat. Each level plays its own tune from the top; the title keeps the theme. The shop's songs, by made-up bands (titles are placeholders): Neon Heartache (synth-pop), Chrome Romance (hi-energy), Static Lovers (dark synth), Riot on Route 9 (punk), and Maddox and the Reapers' own (new romantic, a sax).

Through Music Shop, on the game's own Ensoniq chip. The level tune, the shop tune, Shrapnel's typing bleeps, the Keytar's notes, and effects. M turns the music off; effects stay. Shared player: `userland/apps/common/chiptune.h`.

**The theme, reworked (8 Dec 2026).** Paul found it scrappy and odd at the end. Now a MIDI file, `disk/rexrocket/music/Theme.mid` (`Music/Theme.mid` in the package), played by Music Shop (see music-shop-spec, "Songs"); open it in any MIDI program to change it. E minor rock, 150 BPM, 16 bars: the hook twice over Em C D Em (B turning it round), then a higher, longer half over C D Em Em, C D B B. Lead (chiff lead), a quiet harmony (square), a driving bass with octaves and a walk into each chord, the drums (kick, snare on 2 and 4, hats, open hat, crashes, rolls), and effects in time: a laser zap (Gunshot), a rocket riser (Helicopter), a robot's bleeps (Telephone) and a launch back to the top. It plays on the title and in play, held while paused, in the background or with M off, and from the top at each level.
- **Two bugs in the shared player (`chiptune.h`), fixed:** each note was timed from when it started, a frame late, so parts slipped apart; and noise was read so fast every noise sound was the same hiss (a noise pitch now sets how bright it is, so explosions and thuds have weight). The jingles and effects still use it.

## Held keys

Built in draft 1: the window server tells the front window when a key is let go (`WS_KEY_UP`), and the Toolbox keeps which keys are held (`tb_key_held`). Doom will need the same.

## Testing

In `tools/rexrocket/`, on Linux. Both #include the real `rexrocket.c` against the real GS/OS headers, with stand-ins only for the GS/OS and Toolbox calls, so they test the code that ships.

- **`harness.c`** plays the game from a script: hold keys, run steps, check where Rex and the tiles are, save pictures. Runs under the address and undefined-behaviour checkers. Scripts and small test levels are in `tests/`.
- **`levelcheck.c`** explores a level as a player could, using the game's own `step_rex` for every move: walks, jumps of every height and length, running jumps, dropping through ledges, pushing crates. A state is where Rex stands, his key cards, and the map (crates move, doors open). It reports anything that can't be reached, and every dead end, one line per layout of crates.
- **`sprites.py`** writes the game's tiles, robots, pick-ups and backdrops, and with `weapons.py` Rex in every pose with each weapon and what they fire (135 pictures), to `disk/rexrocket/sprites/`; the Makefile puts them in the package. The harness draws with them and Ink, so `shot name w h` saves the real game at any window size (after `make`, which builds the font).
- The pixel art sheet (`artsheet.c`, `rexrocket/art.h`) was retired with step 1b. Its pictures are still in `build/rexrocket/draft2/art/`.
- **`run.sh`**, from the top of the tree: builds both, runs the tests (test level 2 has a dead end on purpose and must fail), then checks the reworked levels. Level 1 takes about a second.
- The harness's `gifts N` sets Maddox's gifts given (a bit a level), to see the shelf. Built with `-DSHELF_SLOTS=20`, it shows the cabinet with 20 places, to see it full.
- **`tests/weapons.txt`**, on test level 4: each weapon on robots, walls and crates, the meter, the pocket, and the keys.

Not checked yet: the level checker doesn't use weapons, robots or health. They come in when levels need them.

## Build order

So each piece can be played before the next:

1. Pushable crates and steel boxes, and level 1 reworked. Rex unarmed. **Built 7 Dec, waiting for Paul to play.**
   - Close-ups (7 Dec): Rex, Shrapnel, Maddox, the stickers and the Reapers poster, as shaded SVGs ("Close-ups"). Waiting for Paul's notes.
   - First art for the rest (7 Dec): Shrapnel's face, Maddox and his tricorn, the three weapons, their shots, the shop door, and drafts of the briefing, the sticker close-up and the shop. Drawn as pixel art, retired with 1b; each comes back as SVG with the step that uses it (2, 4 and 6).
   - **1b, smooth art** (7 Dec): every picture redrawn as SVG, filling the window, text in Ada.64 ("Screen"). Tested in QEMU at 960 by 600 and zoomed to the full screen. Waiting for Paul to play.
2. The weapons, charge and batteries. **Built 7 Dec**, waiting for Paul to play. Not yet: the level checker doesn't use weapons (no level needs one yet; it learns them when levels use cracked walls).
3. Chips, disks, the machine and the bar.
4. Shrapnel: briefings and tips.
5. The four hacks.
6. Maddox's shop, gifts, trophy shelf, stickers and the close-up.
7. Levels 2 to 4 reworked for all of the above.

## Not in this version

- Saving high scores, or saving part-way through
- Ladders
- Mouse controls
- A level editor
