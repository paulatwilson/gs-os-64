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
- He's drawn one way, by `Him.tnkl` beside the game (now `source/him/him` in the project): the title and the game both use it (step 1).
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
- **Tested** in QEMU (the cloud), recorded through QEMU's WAV output: 2:35, no gaps; a speech recogniser heard most words ("Press a key" as "Bless a key"). Paul listened to draft 3: "Sounds great!!". *Not tested:* on the Mac.
- **`shortTheme()`, the short version** (11 Dec 2026), for the game's intro: the intro, the first chorus, and the ending and last hit in the chorus's own key (`outro` and `lastHit` now take the key), about 57 seconds; `shortMarks()` gives its sections. *Claude's, for Paul to check.* *Not heard yet.*

## The promo film (11 Dec 2026)

Paul: a cool opening animation that doubles as a promo, with the song and him singing; Tinker code scrolling behind him, faded, Matrix style; full and interesting; the other characters showing up, and a neon Scout now and then; him moving and seen from different angles, as his rig allows. The storyboard is agreed: `docs/designs/code-person/promo/Storyboard.html` (the canvas: https://claude.ai/artifact/BCJh2o2Tgmm3DadX7SwSNP).

- **Six acts, timed to `fullTheme()`:** boot up (0:00), a room made of numbers (0:16), the first chorus (0:41), his day and his friends (1:13), the Network, night and a dream (1:30), the last chorus and the title (1:54).
- **The code rain is his real code,** read from his files (Him, Game, Theme, Title) on the disk as it plays (Paul, 11 Dec 2026).
- **The cursor is GS/OS's checkerboard** (U+F814), and the opening shows the real prompt, "Home ]" (Paul, 11 Dec 2026).
- **The cast as their sheets draw them** (Cast.dc.html); **Scout** as the show's character (the file manager's floppy badge with its face and rainbow stripes, arms, legs and red trainers), in neon, four times.
- *Claude's, for Paul to check:* a Tinker program, `Promo`, draws it live in GS/OS with the game's own Him, Foundry sprites and layers, then it's recorded from the screen; the game's short intro is Act 1, then the chorus, ending on the title, about 50 seconds, any key skipping it.
- **Comes before step 2** (Paul, 11 Dec 2026). Step 2 was planned and not started: one question waits for Paul (GlowSpeed's numbers).
- **30 frames a second** (Paul, 11 Dec 2026: A). GlowSpeed says about 40 glowing sprites keep 30 on his Mac, and nothing reaches 60: the window server's 12 ms "show" stops every game near 42. So the film is built for 30, its busiest shots kept near 40 sprites, and fixing the window server's limit is a job of its own, later. Then it can be recorded at 60.

### One project (11 Dec 2026)

Tinker's projects came in the same day (workshop-spec, "The project folder"), and the old single-file way went. So Little Code Person is one project, `tinker/games/code-person` in the repo, and `/Home/Documents/Tinker/Projects/little code person` on GS/OS. Paul: the structure is Claude's call, as long as it follows the pattern. *Claude's, for Paul to check.*

```
project.info              Little Code Person, its id, version, licence
source/main.tnkr          the app: the intro, the title, the game; or the film
source/screen/screen      the window's size, shared by all
source/him/him            him (was Him.tnkl)
source/cast/cast          the cast and Scout (was Cast.tnkl)
source/room/room          his room (was Room.tnkl)
source/music/theme        the song (was Theme.tnkl)
source/film/film          the promo film and the intro (was Promo.tnkr)
source/title/title        the title screen (was Title.tnkr)
source/game/game          the game, step 1 (was Game.tnkr)
assets/icon.svg           his head, in neon
assets/licences/gsos64.txt
```

- **One app, one window** (1120 by 630, `screen/screen`). `open "Little Code Person"`: the short intro (a key skips it), the title (a key: he hops, says hello), then the game. `open "Little Code Person" promo`: the film; `promo 1:46` a still. The title and the game now fill the 16 by 9 window: the title laid out by the window's height, the room across its width.
- **Tinkle files hold no variables,** so each part makes what it draws once (`newFilm`, `newTitle`, `newGame`) and keeps what changes in a record that `main` holds and hands back and forth (`titleStep`, `gameStep`), as the game template's ball does.
- **His code in the film's rain** is read from the project's `source`, found from the app's own folder (`appFolder`, new in Tinker: build/NAME sits inside the project), or from where projects are kept once the app's deployed.
- **The prompt it types** is the real command: `open "Little Code Person"` for the intro, `open "Little Code Person" promo` for the film, smaller if the line wouldn't fit.
- **Later, a 4K video** (Paul, 11 Dec 2026): the film runs from a beat number (stills already do), so an export can step it 60 times a second and save each frame. Tinker can't save a frame yet: that goes in properly when we get there.

### Watching and recording it on the Mac (11 Dec 2026)

Paul: to watch the film and make changes before building it in Tinker, and to put it on YouTube without fuss. `tools/promo/preview.sh` makes `build/promo/preview.html` and opens it: the film with its song, a bar to move through it, the promo or the game's intro, 1080p or 4K, and Make video. *Claude's, for Paul to check.*

- **The same code, not a copy:** `tools/promo/tkjs.c` turns the project's Tinkle files into JavaScript with Tinker's own parser, and `tools/promo/tk.js` gives them what GS/OS's libraries give (Ink, Foundry, layers, the cursor) on a browser's canvas. Change `source/film/film`, run the script again, and the page shows it.
- **The song as GS/OS plays it:** `tools/promo/song.c` plays the theme with Music Shop's own chip and VoxBox's singing (the same headers), started as Music Shop starts each sung line, into a WAV the page plays and keeps time by.
- Found doing it: four sung lines in the film had been mangled by its move into the project ("a f.room made of numbers"), so those shots never started in GS/OS. Fixed.
- **Make video (Paul's: 4K recorded only half, 11 Dec 2026):** recording as it played (MediaRecorder) couldn't keep up at 4K, so half the film was lost. Now each frame is drawn in turn by the film's clock, 60 a second, and encoded (WebCodecs, H.264) into an MP4 with the song by mp4-muxer (`tools/promo/vendor`, MIT). No frame is dropped however slow it is to draw; 4K just takes longer than the film. Chrome asks where to save it and writes it as it goes; Safari keeps it in memory and saves it to Downloads. Bit rates: 50 Mbit/s at 4K, 12 at 1080p, as YouTube suggests for 60 frames a second. *Claude's, for Paul to check.* **On the GPU only (Paul's):** the encoder must use the Mac's video chip (`prefer-hardware`); a browser that can't refuses with a message, never using the processor. Every canvas asks to be kept on the GPU (`willReadFrequently: false`); a browser can't be made to, so a Mac with the GPU turned off in the browser would still draw on the processor.
- **Shorts (Paul's: just cropped, 11 Dec 2026):** `tools/promo/shorts.sh` opens the page set to Shorts, 1080 by 1920: the film drawn 1920 high and its middle kept. Being only a crop, it cuts off the prompt's start, the title's ends, long subtitles and the friends at the sides. Tested: 4 seconds in Chrome on Linux.
- **Its sound (Paul's: the first video had none):** the browser's own sound encoder isn't used. preview.sh makes the song into AAC once with the Mac's own `afconvert` (ffmpeg elsewhere), and the page puts its frames in the MP4 as they are. Why the browser's sound went missing isn't known: the page didn't say which encoder it used, and the file wasn't looked at.
- Tested: 3 seconds at 1080p and at 4K, in Chrome on Linux, before the GPU was required; with it, Linux Chrome (no video chip) refuses, as it should. The sound: 6 seconds at 1080p with the GPU rule taken out, AAC from ffmpeg, as loud as the song's WAV. *Not tested:* on the Mac, Safari, the whole film.

### Built (11 Dec 2026)

Now `source/film/film` in the project (below). Test: `tools/tests/promo-test.sh`. Every choice below is *Claude's, for Paul to check*, unless it says Paul's.

- **It keeps the song's time.** Each frame asks Music Shop where the song is as it's heard (`songBeat`, new: music-shop-spec, "The song's clock"), and every shot starts where the song's sections (`fullMarks`) or sung lines start, found by their words. The kicks, toms and bells it reacts to are the song's own notes. With no sound it keeps time by the clock, in step with where the song would be.
- **Stills:** `open Promo 1:46` shows that moment, still and silent, to check a shot. Escape ends the film.
- **The window** is the boards' 640 by 360 at 1.75: 1120 by 630 points, so it fits a 1280 by 720 point screen with the menu bar.
- **The code rain** is his files (Him, Game, Theme, Title) read as it starts, comments and blank lines left out: five columns, each a kept layer (drawn once, scrolling slowly up); a trail of light runs down each column, lighting the code as it passes, its lead line bright. Green and cyan by column; every colour in the last chorus.
- **Act 1:** the prompt in Ada.64 Mono, as GS/Term shows it, "Home" green as on the board (GS/Term uses the person's own colour), "open Promo" typed a letter every 0.4 of a beat, the real cursor (`drawCursor`). A ring of light on every kick. Columns of code come in one by one. Then real lines of his naming each part (`foot: Part;` and the rest, found in Him) fly out of the rain and he's built a part a bar, a faint him showing where. The intro has no tom fill (the board said one): his eyes open on the last beat instead.
- **Act 2:** circuit lines rushing past as the chip grows, him tiny inside, Scout peeking up with his question mark. The room drawn in by a sweep (a layer shown wider and wider) as he walks in; curious, then a wave. The pre-chorus fills the power cell a bar a beat, the lamp snaps on on "wake", and the snare roll rushes in to his face.
- **Act 3:** the title's grid, faster. He sings: his mouth opens on each sung note and closes between (`mouthAt`, from the song's lines). Trails behind his hands for "Made of light". The key drops and lands on "key"; a sparkle on every bell note. "I'm alive!": he leaps, bits burst, Scout dances in; on "Hello" he lands and waves.
- **Act 4:** a cut a line: the Bug shooed, its red pixels; side on at the terminal with notes rising; to the power cell, chest glowing amber, then bat-and-ball on the wall; the four friends sway in on the grid.
- **Act 5:** the room drops away and the Network's places light up (the board's places and colours, each with who's there); night, violet, curled up asleep on his bed with z's; the dream ride down a road of light through stars of bits; the Worm on the snare roll, him flashing red (`newHimColoured`), the screen torn by bars, then white.
- **Act 6:** everyone dancing in full-colour rain; on the second half he turns round as he sings (front, side, back, side), fireworks of bits on "I'm alive!", Scout cartwheeling; from behind, names of his functions (found in his code) fly up into "LITTLE CODE / PERSON" as it lights; the last hit blazes, he waves, Scout pops up and winks, "PRESS A KEY" breathes, and it fades to the blinking cursor.
- **Subtitles (Paul's, 11 Dec 2026):** each sung line is typed at the bottom as he sings it, a word at a time, on the note its first syllable takes, the checkerboard cursor after it (blinking once the line's done), on a dark band so it reads over anything. VoxBox sings a syllable a note, and `syllables` (MusicShop, new) counts them as VoxBox does, so the words keep time with his voice. A line goes when the next starts, or two beats after it's sung. Size, place and the half beat a word takes to type: *Claude's, for Paul to check*.
- **The dream (Paul's, 11 Dec 2026):** as he falls asleep his z's give way to three thought bubbles popping out of his head, half a beat apart, then a cloud full of twinkling ones and zeros. Four beats before "Ones and zeros" the bits drift apart and his dream shows through the cloud (drawn in it: Ink's `fillWithinAll`, its sprites kept inside); over the last two beats the cloud grows to fill the screen, and on "Ones and zeros" the dream is all there is. Timings and the cloud's shape: *Claude's, for Paul to check*.
- **The dance (Paul's, 11 Dec 2026):** on the last chorus's second half he no longer only turns round: four beats round on the spot, then he dances to the right, to the left and back, four beats each, his steps as long as the distance he goes. He's in front of his friends and behind Scout. How far (a fifth of the screen) and the order: *Claude's, for Paul to check*.
- **Fixes (Paul's, 11 Dec 2026):** the prompt's cursor blinks the whole time, typing or not. Scout's shutter stays where the storyboard has it, cut off by his disk's rounded corner (an SVG clipPath) rather than sticking out past it. The ending: he no longer turns his back; he sings to everyone, front on, his friends and Scout round him, as his functions' names fly up from him into the title. On the last hit he goes white, then into a ball of light, which draws in to the middle of the screen and becomes the cursor; everything else fades, and the cursor is left blinking, about six seconds in the promo (two in the game's intro, which goes on to the title). "PRESS A KEY" is gone from the film's end. Timings: *Claude's, for Paul to check*.
- **The game's short intro:** `open Promo intro`: Act 1, the first chorus (Act 3) and the title (Act 6's ending), to `shortTheme()` (the intro, one chorus and the ending in the chorus's key, about 57 seconds: `shortMarks()`). Any key ends it. The game will show it at its start once the game has one (step 2 on).
- **His new views and moves, in `Him.tnkl`,** so the title, game and film draw him one way: from behind (Main.dc.html: the vent, the scarf's knot and two ends, the antenna to his right; `facingBack`), riding his board (`ridePose`, the cycle sheet's 6 poses in 0.9 seconds, rocking and bobbing round the board), asleep curled up (`sleepPose`, his chest light breathing over 3 seconds, the antenna violet), being built (`built`), his faces (`face`: the storyboard's smile, singing with `mouth` open as wide as asked, happy, curious, asleep, glitched), and red (`newHimColoured`). The front head no longer has the smile drawn in: the face is drawn on it. The walk sheet's antenna turn when riding (-14 degrees) isn't there: the antenna is part of the head's sprite.
- **The cast, `Cast.tnkl`:** each of Cast.dc.html's pictures kept as its own SVG text, read by Ink (`pictureOf`, new) and drawn once into a sprite with its glow. Scout in parts (body, arms, legs, eyes, question mark) from the storyboard's neon Scout, so he can dance, cartwheel and wink.
- **The room, `Room.tnkl`:** moved out of the game so the film draws it the same way; the power cell's bars and the lamp are drawn apart from the rest, so they can light up. The game draws it as before.
- **Sprites:** the busiest frames (Act 6's dance, the fireworks) have him (up to 15), the four friends (4), Scout (7) and up to 21 bits: about 40 to 47, near GlowSpeed's 40. *Not measured:* the film's own frames a second on the Mac.
- **Tested** in QEMU (the cloud, no GPU, under TCG, so too slow to play: about two frames a second), each shot as a still, 0:03 to 2:40. *Not tested:* playing through with the song (the song's clock was tested by SongClock, below), on the GPU, on the Mac, recording it.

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
