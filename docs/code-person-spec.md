# Little Code Person (working title)

A game for GS/OS 64, written in Tinker. A little person lives inside the code. You look after him, talk to him, grow his home and send him out on quests. Asked for by Paul, 10 Dec 2026. Every choice below marked *Claude's* is for Paul to check.

## Decided by Paul

- A "Little Computer People" kind of game, but he lives in the code, not a house.
- Care for him like a Tamagotchi. A free-roaming quest, Fallout style. His home can be expanded.
- Seen side-on, as a cutaway.
- Neon glow art: dark shapes, bright edges, soft glow. Not flat, blocky shapes.
- Great animation and a great soundtrack.
- Everything tiny: no big AI model. An LLM of 100 MB or more is out.
- Designs first, then this plan, then building.

## Not decided

- His name, and the game's name.
- His character, in a sentence or two (cheeky, shy, grumpy, brave?).
- Whether typing is the main way to play, with buttons as shortcuts.
- Whether the Archivist is "her" (*Claude's* guess).

## Designs

On the canvas "Little Code Person: character sheet" (claude.ai). Paul has seen them all and likes them.

- Character sheet: front, side, back; six moods; four poses; six colours.
- His home: the Core Room, a room being built, four empty slots.
- Game screen: the room, four needs, day and bits, a box to type in, five buttons.
- The Network: Sky Port, Bit Market, Old Archive, Rust Sector, Signal Tower.
- Who he meets: the Trader, the Archivist, the Courier, Old Kernel, Bugs, the Worm; each front and side.
- Cycle sheets: his walk, idle, ride and sleep; one side-on cycle for each of the cast.
- The promo film's storyboard (11 Dec 2026): `docs/designs/code-person/promo/` (`Storyboard.html` is all of it on one page).

All names, rooms, places, needs and sample lines in the designs are *Claude's*.

## How he is drawn

- Each character is separate parts (head, body, hands, feet), so parts glide and turn. No frame-by-frame pictures.
- Each part is a Foundry sprite, drawn once with Ink paths. Glow is Ink's `blurred`, worked out once per sprite.
- Rooms are layers: a kept layer for the room, a redrawn layer for him.
- He's drawn one way, by `Him.tnkl` beside the game: the title and the game both use it (step 1).
- **How many glowing sprites a frame** (GlowSpeed on Paul's Mac, 11 Dec 2026): Ink 10: 42.8, 20: 39.4, 40: 31.9, 80: 23.5, 160: 15.9 frames a second; GPU 10: 42.3, 20: 37.7, 40: 30.3, 80: 22.6, 160: 15.2. So 40 at 30 frames a second, none at 60, by either. The top of about 42 at 10 sprites is the window server's own limit (gpu-spec: its "show" takes about 12 ms, so about 40 frames a second is the most any game sees; Rex Rocket and Oceanus top out there too). *Not known yet:* why each sprite costs the GPU as much as Ink (about 0.25 ms).

## His brain

Four small parts. No big model.

1. **Feelings engine** (Tinker). His needs, what just happened, what he remembers and his personality give a mood. The mood chooses what he does and says.
2. **Grammar engine** (Tinker), like Tracery. Paul's written lines, with gaps filled in differently each time. A few kilobytes.
3. **Ears** (C, later). A tiny vector model (Model2Vec, potion-base-2M: a 7.56 MB file, MIT licence) so typed words are understood by meaning. Until then, a keyword reader.
4. **Dream-talk** (Tinker). A Markov generator for sleep and glitches, where garbled words are right.

**Our own tiny model (an idea, not tested).** Trained from scratch on public domain text plus Paul's lines, to finish sentences the grammar starts. The game checks each one and falls back to a written line. Size guessed at 5 to 15 MB. To be tried on the Mac before it goes in the plan.

**What he reads.** UK rule: free 70 years after the author died. Dates below are from memory: each must be checked before use.

- Thought safe: Wells, Shelley, Burroughs, Abbott, Hodgson, Conan Doyle, Twain, Bellamy, Weinbaum, Stapledon, Lindsay, Shiel, Griffith, MacPherson, Stevenson, Bulwer-Lytton; and Carroll and Lear for play (*Claude's*).
- Translation to check, or translate ourselves: Verne, Zamyatin, Capek, von Harbou.
- Not safe in the UK yet: E. E. Smith, Vonnegut, Dick, Norton, Harrison, Piper, Brackett, Kornbluth.

## What Tinker is missing

Found by looking at `tinker/lib` (10 Dec 2026):

- **Random numbers.** Added: `random()` in Maths (tinker-spec, step 14).
- **The clock and date.** Added: the `Clock` library (tinker-spec, step 16), with UK time (design-notes, "Time zones").
- Saving is there: `readFile` and `writeFile`.

## The title screen (10 Dec 2026)

`tinker/games/code-person/Title.tnkr`, with its music in `Theme.tnkl`. Test: `tools/tests/title-test.sh`, then `tinker Title` and `open Title`.

- **What's on it:** him floating over a neon grid that moves towards you, data streams of 0s and 1s falling behind, the title in glowing neon letters with a light sweeping across, and "PRESS A KEY" breathing. He rises into place as it opens.
- **He's alive:** his parts bob a little out of step, so they glide. His hands drift, his head tilts, his core light pulses, his antenna twinkles, and he looks about and blinks at random (sometimes twice).
- **A key:** he hops and waves, and it says "HELLO!". The game itself isn't there yet.
- **Drawn as the plan says:** each part a Foundry sprite, drawn once from the design's SVG with Ink paths, glow blurred. GPU when there is one, Ink when not.
- **The title's font:** Ada.64, as neon tubes. The boards use Space Grotesk (a web font). Kare.64 is closer, but only Ada.64, Ada.64 Mono and Woz.40 are on the disk. *Claude's, for Paul to check.*
- **The music** (*Claude's tune, for Paul to change*): A minor, 118 beats a minute. Eight bars of intro that build (arpeggio, then kick, bass, pad, snare and hats), then sixteen that loop: a square-wave lead over Am F C G, then higher over Dm Am F G Dm Am E E, with bells doubling it. Kick on every beat, snare and clap on two and four, falling toms to end each eight. Levels checked against the other games' themes: as loud, never more than 16 voices at once.
- **He sings in it** (11 Dec 2026): VoxBox, half robot, low, over the loop: "I am a little code person", "I live inside the code", "Made of light, awake all night", "Press a key, and play with me", "Hello". *Claude's words and tune, for Paul to change.*
- Where the game's Tinker files live: `tinker/games/code-person/`. *Claude's, for Paul to check.*
- Tested in QEMU (2D, no GPU): seen and heard as above. *Not tested:* on the GPU, on the Mac, its speed.

## Step 1: him on screen (11 Dec 2026)

`tinker/games/code-person/Game.tnkr`, drawn with `Him.tnkl`. Test: `tools/tests/home-test.sh`, then `tinker Game` and `open Game`. Every choice here is *Claude's, for Paul to check*.

- **The Core Room:** the game screen's design (Screen.dc.html) at three quarters of its size, a window 1128 by 570. The lamp, the window, the bed, the desk and terminal, the power cell, the floor, and the dashed slots where rooms can go. Drawn once, glow and all, into a sprite on a kept layer. Top right, the day and time from the real clock (the design's "Day 3 · 14:20" panel; days and bits come later).
- **Him:** on a redrawn layer. He floats (the idle sheet, as one smooth movement), then walks side on to the bed, the middle, the lamp, the terminal or the power cell, turns to face you, and rests 3 to 8 seconds. At the bed, terminal and power cell he sometimes says a line with VoxBox ("Bed. Not yet. I am wide awake.", "Compiling. Beep boop.", "Mmm. Fresh volts."). Any key: "Hello!".
- **His walk is the cycle sheet played backwards.** On the sheet his lifted foot moves back, so walking forwards he'd slide (a moonwalk). Backwards, the foot on the floor stays put, at 100 of his units a second. *For Paul to check against the sheet.*
- **Poses glide:** the walk's 8 poses are joined by smooth curves (Catmull-Rom), not shown one by one.
- **`Him.tnkl`:** his parts as sprites (front, side facing right, side facing left), a `Pose` record saying where each part is, `standing()` (the character sheet), `idlePose(t)`, `walkPose(t, facing)` and `drawHim`. The title now draws him with it too. The side view's chest light is the character sheet's (smaller, forward); the walk sheet leaves it and the antenna's light out, and he keeps both.
- **A speech bubble when he speaks** (Paul, 11 Dec 2026): the neon style, its tail ending at his mouth (`mouthOf` in `Him.tnkl`). The words type themselves in, timed to his voice (VoxBox's `say` gives how long it takes), in Woz.40, with GS/OS's own cursor after them (Toolbox's `drawCursor`, 11 Dec 2026): lit while typing (`cursorTyped` each frame he types), then blinking in step with every other cursor, as System Settings says. It stays 2.5 seconds once typed, then fades. It sits beside his head on the side he faces, and keeps still while he bobs, so it's easy to read. Paul asked for Woz.64: there's no such font, so it's Woz.40, the Apple II one (*Claude's, for Paul to check*). Lines wrap at 300 points; the bubble is its full size from the first letter, as a typed page is.
- **Names:** the game's file is `Game`, not `Home`: `tinker Home` in your own folder means the folder itself.
- **How many glowing sprites:** `tinker/tests/run/glowspeed.tnkr` (`GlowSpeed`) draws his parts, 10 then doubling, 3 seconds each, by Ink and then by the GPU, and says how many keep 30 and 60 frames a second. In the cloud (no hvf, no GPU) Ink managed 3 frames a second at 10: that only shows the cloud is slow. *Not known until it runs on the Mac.* One whole him is 12 sprites.
- Tested in QEMU (2D, no GPU): the room; him idling, walking both ways and turning; the title unchanged. *Not tested:* on the GPU, on the Mac, his lines heard.

## The theme, in full (11 Dec 2026)

Paul: the old theme (49 seconds, looping, no ending) stopped abruptly; he wanted a full song for a promo video, about 2 1/2 minutes, and a shorter version for the game's intro. "Lets get the song right first."

- **One song, made of sections** (`Theme.tnkl`): a `Section` says its chords (one a bar), a key change (`lift`), how the drums play (`kick`, `build`, `verse`, `drive`, `busy`, `half`, `hit`) and end (`toms`, `roll`), the arpeggio's loudness from start to end, bass, pad, the lead, bells, and the lines he sings. Each version is a list of sections, so they can't drift apart. *Claude's, for Paul to check.*
- **`theme()`**, the title: intro, then round the chorus for ever, as before, plus a crash at the chorus's start.
- **`fullTheme()`**, the promo: 2:35, 76 bars at 118. Intro (0:00), verse 1 (0:16), pre-chorus (0:33), chorus (0:41), verse 2 (1:13), pre-chorus (1:30), bridge, half time (1:38), the last chorus a tone up (1:54), the ending and one last hit, rung out (2:26). `fullMarks()` gives each section's name and first beat, for anything that follows the song.
- **The words** (*Claude's, for Paul to change*). Verse 1: "Deep inside your computer / Where the little lights glow / There's a room made of numbers / And a friend you don't know". Pre-chorus: "Switch me on, wake me up / Here I come, say hello". Verse 2: "I can tidy up my room / I can sing you a song / Feed me volts and play a game / And we'll all sing along". Bridge: "When the screen goes dark at night / I am dreaming in code / Ones and zeros, stars of light / On the long data road". Ending: "Little code person". The chorus as before, plus "I'm alive!" after "Press a key, and play with me" (Paul, 11 Dec 2026).
- **His timing fixed in VoxBox** (Paul heard "person" come in late): voxbox-spec, "Singing in time".
- **Tested** in QEMU (the cloud), recorded through QEMU's WAV output: 2:35, no gaps; a speech recogniser heard most words ("Press a key" as "Bless a key"). Paul listened to draft 3: "Sounds great!!". *Not tested:* on the Mac; the short version (not made yet).

## The promo film (11 Dec 2026)

Paul: a cool opening animation that doubles as a promo, with the song and him singing; Tinker code scrolling behind him, faded, Matrix style; full and interesting; the other characters showing up, and a neon Scout now and then; him moving and seen from different angles, as his rig allows. The storyboard is agreed: `docs/designs/code-person/promo/Storyboard.html` (the canvas: https://claude.ai/artifact/BCJh2o2Tgmm3DadX7SwSNP).

- **Six acts, timed to `fullTheme()`:** boot up (0:00), a room made of numbers (0:16), the first chorus (0:41), his day and his friends (1:13), the Network, night and a dream (1:30), the last chorus and the title (1:54).
- **The code rain is his real code,** read from his files (Him, Game, Theme, Title) on the disk as it plays (Paul, 11 Dec 2026).
- **The cursor is GS/OS's checkerboard** (U+F814), and the opening shows the real prompt, "Home ]" (Paul, 11 Dec 2026).
- **The cast as their sheets draw them** (Cast.dc.html); **Scout** as the show's character (the file manager's floppy badge with its face and rainbow stripes, arms, legs and red trainers), in neon, four times.
- *Claude's, for Paul to check:* a Tinker program, `Promo`, draws it live in GS/OS with the game's own Him, Foundry sprites and layers, then it's recorded from the screen; the game's short intro is Act 1, then the chorus, ending on the title, about 50 seconds, any key skipping it.
- **Comes before step 2** (Paul, 11 Dec 2026). Step 2 was planned and not started: one question waits for Paul (GlowSpeed's numbers).

## Steps

Each step ends with a test script (`tools/tests/*.sh`) that shows its progress on screen. *Claude's* order.

1. **Him on screen.** The Core Room and him, in neon, idling and walking. Random numbers and the clock added to Tinker. *Built 11 Dec 2026: waiting for Paul's test.*
2. **Needs and feelings.** Four needs fall over time. His face and lights show his mood. The bars show the needs.
3. **Looking after him.** Feed, Play and Tidy. He walks to the thing and uses it. The game is saved and loaded.
4. **His voice.** The grammar engine, speech bubbles, and Paul's first lines.
5. **Talking to him.** The typing box, with the keyword reader. He can say no.
6. **Growing his home.** Bits, Build, and the first new room built line by line.
7. **The Network.** The Sky Port, the ride, the Bit Market and the Trader. One quest.
8. **The others.** The rest of the cast, the Rust Sector, Bugs and glitches.
9. **Sound.** Music and sound effects through Music Shop.
10. **Ears, dream-talk, and our own model** if its try-out is good.

## Not known

- Whether the designs look in Tinker as they do on the canvas. The canvas is drawn by a web browser.
- Why a sprite costs the GPU as much as Ink (GlowSpeed, 11 Dec 2026).
- The music: written in Tinker (Paul, 10 Dec 2026), Claude's first tune for Paul to change.
