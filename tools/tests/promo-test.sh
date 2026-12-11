#!/bin/sh
# Little Code Person's promo film and the game's short intro, and what
# they added: the song's own clock (MusicShop's songBeat), Ink's
# addEllipse and pictureOf, Tinker's appFolder, his back, ride, sleep and
# faces, and the cast and Scout. Little Code Person is a Tinker project
# (docs/workshop-spec.md, "The project folder").
#   tools/tests/promo-test.sh        the normal test
#   tools/tests/promo-test.sh leak   with a leak put in on purpose (Song Clock's leak loop must stop: out of memory)
# Builds, puts two projects in Documents/Tinker/Projects, "little code
# person" and "song clock", and starts GS/OS. Then in GS/Term, one at a
# time (close each before the next, and before quitting QEMU):
#   cd "Documents/Tinker/Projects/song clock"
#   tinker
#   tinker deploy
#   open "Song Clock"
#                   a kick on every beat; the big light flashes with each
#                   kick you hear; "Went back other than at the loop: 0"
#                   in green; a yellow ellipse, a tall one, and a magenta
#                   and cyan picture; "Not a picture:" with a reason; the
#                   Leak loop button counts to 300000
#   cd "../little code person"
#   tinker
#   tinker deploy
#   open "Little Code Person" promo
#                   the film, 2:35, with the whole song:
#     Act 1 (0:00)  "Home ] open Promo" types itself, the cursor blinks,
#                   rings of light on the kicks; his code falls behind;
#                   lines of it fly out and build him a part a bar; close
#                   on his face, his eyes open, his antenna lights green
#     Act 2 (0:16)  a dive into a glowing chip, him tiny inside, Scout
#                   peeking in with a question mark; the room drawn in by
#                   a sweep as he walks in; he turns, curious, and waves;
#                   the power cell fills a bar a beat, the lamp snaps on,
#                   and the camera rushes to his face
#     Act 3 (0:41)  the neon grid; he sings, mouth moving with the words;
#                   his hands leave cyan and magenta trails; a giant key
#                   slams down on "key", bells sparkle; "I'm alive!": he
#                   leaps, bits burst out, Scout dances in; "Hello": he
#                   lands and waves
#     Act 4 (1:13)  he shoos a Bug, red pixels behind it; side on at his
#                   terminal, notes floating up; plugged into the power
#                   cell, his chest glowing amber, a bat-and-ball game on
#                   the wall; the four friends step out and sway
#     Act 5 (1:30)  the Network's five places light up, each with who
#                   lives there; night: violet, curled up asleep, z's; he
#                   rides his board down a road of light through 0s and
#                   1s; the Worm looms, he flashes red, the screen tears,
#                   white
#     Act 6 (1:54)  everyone dancing on the grid in full-colour code
#                   rain; he turns round as he sings; fireworks of bits on
#                   "I'm alive!", Scout cartwheels; from behind, code flies
#                   up into the title, which lights up; on the last hit it
#                   blazes, he waves, Scout winks, "PRESS A KEY" breathes;
#                   it fades to the blinking cursor. Any key ends it.
#   open "Little Code Person" promo 1:46
#                   one still, that far in, with no sound
#   open "Little Code Person"
#                   the game's short intro (Act 1, the chorus, the title,
#                   about 57 seconds; a key skips it), then the title (a
#                   key: he hops and says hello), then the game
NAME=SongClock
PROGRAM=tinker/tests/run/songclock.tnkr
SRC=tinker/runtime/ink.c
OLD='    const char *why = NULL;
    ink_picture *pic = ink_picture_from_memory('
NEW='    const char *why = NULL;
    char big[4096]; memset(big, 1, sizeof(big)); (void)tk_rt_text(big, sizeof(big)); /* LEAK ON PURPOSE */
    ink_picture *pic = ink_picture_from_memory('
PROJECTS='tinker/games/code-person|little code person|Little Code Person
tinker/tests/run/songclock.tnkr|song clock|Song Clock'
. "$(dirname "$0")/tinker-test.sh"
