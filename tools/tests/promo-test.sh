#!/bin/sh
# Little Code Person's promo film, and what it added: the song's own
# clock (MusicShop's songBeat), Ink's addEllipse and pictureOf, his
# back, ride and sleep, his faces, and the cast and Scout.
#   tools/tests/promo-test.sh        the normal test
#   tools/tests/promo-test.sh leak   with a leak put in on purpose (Song Clock's leak loop must stop: out of memory)
# Builds, puts SongClock, Promo and the files they use in Users/paul,
# and starts GS/OS. Then in GS/Term, one at a time (close each before
# the next, and close them all before quitting QEMU):
#   tinker SongClock
#   open SongClock  a kick on every beat; the big light flashes with each
#                   kick you hear; "Went back other than at the loop: 0"
#                   in green; a yellow ellipse, a tall one, and a magenta
#                   and cyan picture; "Not a picture:" with a reason; the
#                   Leak loop button counts to 300000
#   tinker Promo
#   open Promo      the film, 2:35, with the whole song:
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
#                   it fades to the blinking cursor. Escape ends it.
#   open Promo 1:46 one still, that far in, with no sound
# The game and title still work as before: tinker Game, open Game;
# tinker Title, open Title.
NAME=SongClock
PROGRAM=tinker/tests/run/songclock.tnkr
SRC=tinker/runtime/ink.c
OLD='    const char *why = NULL;
    ink_picture *pic = ink_picture_from_memory('
NEW='    const char *why = NULL;
    char big[4096]; memset(big, 1, sizeof(big)); (void)tk_rt_text(big, sizeof(big)); /* LEAK ON PURPOSE */
    ink_picture *pic = ink_picture_from_memory('
ALSO='tinker/games/code-person/Promo.tnkr|Promo|TNKR
tinker/games/code-person/Him.tnkl|Him|TNKL
tinker/games/code-person/Cast.tnkl|Cast|TNKL
tinker/games/code-person/Room.tnkl|Room|TNKL
tinker/games/code-person/Theme.tnkl|Theme|TNKL
tinker/games/code-person/Game.tnkr|Game|TNKR
tinker/games/code-person/Title.tnkr|Title|TNKR'
. "$(dirname "$0")/tinker-test.sh"
