# Rex Rocket: game spec

7 Dec 2026 · **Draft 2**, Paul's decisions from his first play. For Paul's review before building.

A side-scrolling platformer in the spirit of the early 90s shareware games (Duke Nukem, Commander Keen). Our own game: our own hero, villain, robots, city, art and music.

Marked **(to check)**: guesses Paul may want to change. Marked **(Paul writes)**: lines that are placeholders for Paul's own.

## What changed from draft 1

- Draft 1 couldn't be finished: level 1 had a crate on the edge of a building, a wall 3 tiles high, and Rex can only jump 2. Now crates can be **pushed**, and every climb is checked for it.
- No gun. Three **nerdy weapons**, one found in each of levels 1 to 3.
- **Chips and disks** build a **hacking machine** over the game. Each level ends with a **hack** at the exit.
- **Shrapnel**, Rex's wrist computer, briefs him and gives tips.
- **Easter eggs:** band stickers on Shrapnel's case, and **Maddox Grim's record shop** hidden in every level.

## The story

Shown on the title screen.

> Neon City, 1993. Dr Sprocket has switched every robot in town to EVIL. The police are hiding. The army is on holiday.
>
> Good thing Rex Rocket is in town. And Shrapnel is on his wrist.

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
| 1, 2, 3 or Tab | Change weapon |
| Down (or S) | Duck. Also drops through a ledge |
| Up at a door | Go in: the exit terminal, or the record shop |
| Up by Maddox | Talk to him |
| P | Pause |
| M | Music on or off |
| Return | Skip Shrapnel's typing (once: all of it; twice: close) |

## Crates

- **Wooden crates** (`C`): push them, or break them open with a weapon for a goodie.
- **Steel boxes** (`K`): push them only. Nothing breaks them, so the box a climb needs can't be lost to a stray shot.
- Pushing: walk into one on the ground and keep going. Rex slows to a shove. A crate stops at walls and other crates, and falls off edges.
- Crates and boxes stand on each other, so two can make a step 2 tiles high.
- **Rule for every level:** any climb more than 2 tiles high has a box within reach. The level checker tests this.

## Weapons

Rex starts each new game with nothing. Each weapon is found in its own level and kept for the rest of the game.

| Weapon | Found in | Range | Does |
|---|---|---|---|
| **Keytar** | Level 1 | Long | Fires sound waves. Each shot plays a note through Music Shop, walking up a little riff, so a fight sounds like a solo. Average power |
| **Arc Glove** | Level 2 | Short (about 5 tiles) | A home-made Tesla coil on his wrist. The spark leaps from the first robot it hits to up to 2 more close by |
| **Debugger** | Level 3 | Long | A chunky handheld that fires a slow beam of code. A robot it hits freezes, flashes **SYNTAX ERROR** and falls apart. Strongest; best against turrets. Slow to fire |

- Before the Keytar is found, Rex can't fire. Level 1's start has no robots until after the Keytar. **(to check)**
- The bar shows the weapon in hand.
- Breaking cracked walls and wooden crates works with any weapon.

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
- **Her face:** amber pixel art. An undercut with a spiky fringe, heavy eyeliner, a nose ring, a cheeky grin. She blinks, rolls her eyes and winks.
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

- The band names in our own pixel letters, on our own sticker shapes and colours. **No real logos and no album art** (they belong to the bands and their designers).
- Shrapnel may drop a song title now and then as a nod. Titles only, never lyrics.

### The sticker close-up

During any briefing, **Down, Down, S** turns Rex's wrist over: the back of Shrapnel's case, big and pixel-sharp, every sticker in detail. Shrapnel: *"Oi. Eyes up here."* (Paul writes)

The combo is printed on a flyer in the record shop's window.

### Maddox Grim's record shop

Hidden in **every level**: behind a cracked wall, down a secret drop, or up a crate climb. Its door is `M` in the level file. Up at the door goes in.

- **Inside:** a tiny shop on one screen. Racks of records, posters of the four bands (our own drawings, names in our letters), the flyer in the window, a counter.
- **Its own music:** a laid-back shop tune, while inside.
- **Maddox Grim**, once frontman of **Maddox and the Reapers**. A faded New Romantic dandy decades on, our own character in that era's spirit: an old hussar-style jacket with tarnished gold braid over a frilly shirt gone grey, a chalky white stripe across his nose half rubbed off, a long grey ponytail, reading glasses on a chain, a tricorn hat on the counter.
- **He potters:** flicks through records, polishes a 7" on his sleeve, does a stiff little dance when the tune kicks in.
- **His voice:** grand and theatrical, as if it's still 1981 and he's on telly. *"Ah. A customer. We get one a decade."* (Paul writes)
- **Up by Maddox:** he gives that level's gift, once.
- Up at the shop door leaves, back where Rex came in.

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

## Screen

- Drawn at **320 by 200**: a play area of 320 by 176 (20 by 11 tiles of 16 points) and a 24-point bar along the bottom.
- Scaled into the window by the largest whole zoom that fits, black round it.
- **The bar:** health, score, key cards, the weapon in hand, chips and disks, the machine's picture, the level name.

## The levels

Four levels, text files in the package (`Levels/1.txt` to `4.txt`), editable in GS Edit. Up to 200 tiles wide by 40 tall.

1. **Downtown.** Streets and rooftops. The Keytar. Walkers and drones. Reworked so every climb has a box.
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
| `!` | This level's weapon |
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

Weapon power: Keytar 1, Arc Glove 1 to each robot in the chain, Debugger 3. **(to check)**

Touching a robot takes a pip; then Rex flashes and can't be hurt for 1.2 s.

## Scoring

Robots as above. Chip 100, disk 100, cracked wall 50, crate 25, soda 50, pizza 100, key card 250, weapon 500, Maddox's gift 1,000. A hack done: 1,000 plus 100 for each pip of health left.

## Rex's one-liners (Paul writes)

Placeholders, in capitals in our 5 by 7 letters: level start ("TIME TO ROCK."), soda ("FIZZY. LIKE MY PERSONALITY."), pizza ("EXTRA CHEESE. EXTRA ME."), key card ("SHINY."), door ("ACCESS GRANTED. OBVIOUSLY."), crate ("SPECIAL DELIVERY."), hurt ("OW. RUDE."), dying ("I MEANT TO DO THAT."), hack done ("REX HAS LEFT THE BUILDING."), boss ("SCRAP METAL. NEXT.").

Shrapnel's lines and Rex's take turns: when she's talking, he doesn't.

## Sound

Through Music Shop, on the game's own Ensoniq chip. The level tune, the shop tune, Shrapnel's typing bleeps, the Keytar's notes, and effects. M turns the music off; effects stay. Shared player: `userland/apps/common/chiptune.h`.

## Held keys

Built in draft 1: the window server tells the front window when a key is let go (`WS_KEY_UP`), and the Toolbox keeps which keys are held (`tb_key_held`). Doom will need the same.

## Build order

So each piece can be played before the next:

1. Pushable crates and steel boxes, and level 1 reworked. Rex unarmed.
2. The weapons.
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
