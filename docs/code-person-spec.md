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

All names, rooms, places, needs and sample lines in the designs are *Claude's*.

## How he is drawn

- Each character is separate parts (head, body, hands, feet), so parts glide and turn. No frame-by-frame pictures.
- Each part is a Foundry sprite, drawn once with Ink paths. Glow is Ink's `blurred`, worked out once per sprite.
- Rooms are layers: a kept layer for the room, a redrawn layer for him.
- *Not tested:* how many glowing sprites a frame the game can afford, with and without the GPU.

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

- **Random numbers.** Needed for variety. None yet.
- **The clock and date.** Needed for his day, and for "you were gone a long time". None yet.
- Saving is there: `readFile` and `writeFile`.

Both are small additions to Tinker, to be done properly in its libraries, not worked round in the game.

## Steps

Each step ends with a test script (`tools/tests/*.sh`) that shows its progress on screen. *Claude's* order.

1. **Him on screen.** The Core Room and him, in neon, idling and walking. Random numbers and the clock added to Tinker.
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
- The speed of glow and many sprites inside GS/OS.
- Who writes the music, and in what form (Music Shop plays MIDI songs and WAV sounds).
