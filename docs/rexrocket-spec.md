# Rex Rocket: game spec

7 Dec 2026 · Draft 1, built overnight for Paul's review

A side-scrolling run-and-gun in the spirit of the early 90s shareware platformers (Duke Nukem, Commander Keen). Our own game: our own hero, villain, robots, city, art and music. Nothing borrowed.

Every design call below was made overnight without Paul. Each one marked **(to check)** is a guess he may want to change.

## The story

Shown on the title screen.

> Neon City, 1993. Dr Sprocket has switched every robot in town to EVIL. The police are hiding. The army is on holiday.
>
> Good thing Rex Rocket is in town.

## The hero

- **Rex Rocket:** flat-top hair, sunglasses, red vest, blue jeans, a big blaster. Swaggers, talks too much. **(to check: the look)**
- **Health:** 8 pips. Robots and spikes take one; acid takes everything.
- **No lives.** Die and the level starts again, with the score you had when it began (as in Duke Nukem). **(to check)**

## Keys

Physical keys, so they work on any keyboard layout. They need the new **held keys** call (below).

| Key | Does |
|---|---|
| Left / Right (or A / D) | Run |
| Z, Space or Up (or W) | Jump. Hold for a higher jump |
| X (or J) | Fire |
| Down (or S) | Duck. Also drops through a ledge |
| Up at the exit door | Leave the level |
| P | Pause |
| M | Music on or off |

**(to check: the keys.)** Up both jumps and opens the exit, as in many games of the time.

## Screen

- The game is drawn at **320 by 200**, the old PC resolution: a play area of 320 by 176 (20 by 11 tiles of 16 points) and a 24-point bar along the bottom.
- It's drawn into the window at the largest whole zoom that fits, so pixels stay square, with black bars round it. The window can be resized and zoomed: zooming fills the screen.
- **The bar:** health pips, score (6 digits), key cards held, the level name.
- **One-liners** appear in a speech box at the top for 2 seconds.

## The levels

Four levels, each a text file in the package (`Levels/1.txt` to `4.txt`), so they can be edited in GS Edit. Up to 200 tiles wide by 40 tall.

1. **Downtown.** Streets and rooftops. Walkers and drones.
2. **The Sewers.** Acid pools, ledges, turrets.
3. **Robot Factory.** Conveyor belts, spikes, all three key cards.
4. **Sprocket Tower.** A short climb, then the boss.

### Level file format

```
Downtown              <- line 1: the level's name
0                     <- line 2: the theme (0 city, 1 sewer, 2 factory, 3 tower)
....tiles....         <- the map, one line per row, all the same width
```

| Char | What |
|---|---|
| `.` | Air |
| `#` | Wall (solid) |
| `=` | Girder (solid) |
| `-` | Ledge: jump up through it, stand on it, Down drops through |
| `%` | Cracked wall: solid, shoot it 3 times to break it |
| `C` | Crate: solid, shoot it to open it |
| `^` | Spikes: hurt (one pip), bounce you up |
| `~` | Acid: deadly |
| `<` `>` | Conveyor belt: solid, carries you that way |
| `r` `b` `y` | Red, blue, yellow key card |
| `R` `B` `Y` | Red, blue, yellow door: solid until you have the card |
| `s` | Soda: one pip of health |
| `p` | Pizza: full health |
| `*` | Floppy disk: 100 points |
| `G` | Power blaster: two shots at once for the rest of the level |
| `@` | Rex starts here (exactly one) |
| `E` | Exit door (exactly one): stand in it and press Up |
| `W` | Walker robot: patrols, turns at walls and edges |
| `D` | Drone: hovers, then swoops at Rex |
| `T` | Turret: fixed, fires along its row when Rex is in line |
| `X` | Dr Sprocket's Mega-Mech, the boss (level 4) |

A level the game can't read shows "Bad level file" and the line it stopped at, rather than crashing.

### Crates

Each crate holds one of: a soda, a floppy, a pizza (rare) or a power blaster (rare). Chosen at random when it's opened. **(to check)**

## Robots

| Robot | Health | Points | Does |
|---|---|---|---|
| Walker | 2 | 100 | Walks its floor, turns at walls and edges |
| Drone | 1 | 150 | Bobs in place until Rex comes near, then swoops at him |
| Turret | 3 | 200 | Fires a red bolt every 1.5 s when Rex is on its row and in front of it |
| Mega-Mech | 40 | 5,000 | Stomps side to side, fires bolts in a spread, jumps when hit hard |

Touching any robot takes a pip. After a hit Rex flashes and can't be hurt for 1.2 s.

## Scoring

Robots as above, floppies 100, cracked wall 50, crate 25, finishing a level 1,000 plus 100 for each pip of health left. Picking things up: soda 50, pizza 100, key card 250, power blaster 500.

## One-liners

Our own, written for Rex. A few for each moment, picked at random:

- **Level start:** "Time to rock." · "Neon City, I'm home." · "Let's get loud."
- **Boss level start:** "Doctor Sprocket! Your lease is up." · "Knock knock."
- **Soda:** "Fizzy. Like my personality." · "Ahh. Sugar."
- **Pizza:** "Extra cheese. Extra me." · "Who ordered the hero special?"
- **Key card:** "Shiny." · "That's my kind of plastic."
- **Door opening:** "Don't mind if I do." · "Open sesame." · "Access granted. Obviously."
- **Power blaster:** "Twice the Rex." · "Now we're talking."
- **Crate (sometimes):** "Special delivery." · "Ooh, a present."
- **Floppy:** none (too many of them)
- **Hurt (sometimes):** "Ow. Rude." · "Hey! These are new jeans." · "That tickled. Sort of."
- **Dying:** "That's gonna leave a mark." · "I meant to do that." · "Not my best work."
- **Exit:** "Next!" · "Rex has left the building." · "Too easy."
- **The boss wakes:** "Sprocket: You again?" · "Sprocket: Meet my Mega-Mech!"
- **Boss beaten:** "Scrap metal. Next." · "Batteries not included."

They're shown in capitals, in our 5 by 7 letters.

**(to check: the lines. Paul writes comedy; these are placeholders in the right spirit.)**

## Sound

Through Music Shop only, on the game's own Ensoniq chip, as Ratbags and Oceanus do. A driving title and level tune (bass, lead, drums), and effects: jump, shot, robot hit, robot blown up, pickup, hurt, door open, crate. M turns the music off; effects stay.

The note player is a shared piece, `userland/apps/common/chiptune.h`, written so Ratbags and Oceanus can move to it later (each has its own copy of the same code today). **(to check: whether to move them over.)**

## Held keys (new, for every game)

The Toolbox only told programs about keys going down and repeating, and the window server repeats only the newest key. So you couldn't run and jump at once. New:

- The window server tells the front window when a key is let go (`WS_KEY_UP`, 17, in `windowserver.h`).
- The Toolbox keeps which keys are held: `bool tb_key_held(int usb)` (USB key numbers from `keyboard.h`). All are let go when the window goes to the back.

Doom will need the same.

## Package

`/Apps/Games/Rex Rocket`: binary `rexrocket`, alias `rexrocket`, description "Run and gun through Neon City", its icon, and `Levels/1.txt` to `4.txt`.

## Not in this version

- Saving high scores
- Ladders
- Mouse controls
- A level editor (the levels are text for now)
