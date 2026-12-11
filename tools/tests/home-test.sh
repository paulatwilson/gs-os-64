#!/bin/sh
# Little Code Person, step 1: his home and him (the game), the title
# drawing him the same way, Tinker's Clock and the time zone, and how
# many glowing sprites a frame there's room for.
#   tools/tests/home-test.sh        the normal test
#   tools/tests/home-test.sh leak   with a leak put in on purpose (Dates' leak loop must stop: out of memory)
# Builds, puts Dates, Game, Title, GlowSpeed and the files they use in
# Users/paul, and starts GS/OS. Then in GS/Term, one at a time (close
# each before the next, and close them all before quitting QEMU):
#   tinker Dates
#   open Dates      today's date and time (UK time); "Known dates: 10 of
#                   10 right" in green; the Leak loop button counts to 300000
#   tinker Game
#   open Game       the Core Room in neon; he floats, then walks (side
#                   on) to the bed, terminal or power cell, turns to you,
#                   and sometimes says a line; any key: "Hello!"; the day
#                   and time top right
#   tinker Title
#   open Title      as before: he floats, the theme plays, a key: he hops
#   tinker GlowSpeed
#   open GlowSpeed  more and more glowing sprites, Ink first, then the
#                   GPU; it ends with "At 30 frames a second: Ink ..., GPU ..."
#                   (those two numbers are what the spec needs)
NAME=Dates
PROGRAM=tinker/tests/run/clock.tnkr
SRC=tinker/runtime/clock.c
OLD='    return tk_rt_text(l.place, (i64)strlen(l.place));'
NEW='    char big[4096]; memset(big, 1, sizeof(big)); (void)tk_rt_text(big, sizeof(big)); /* LEAK ON PURPOSE */
    return tk_rt_text(l.place, (i64)strlen(l.place));'
ALSO='tinker/games/code-person/Him.tnkl|Him|TNKL
tinker/games/code-person/Room.tnkl|Room|TNKL
tinker/games/code-person/Game.tnkr|Game|TNKR
tinker/games/code-person/Title.tnkr|Title|TNKR
tinker/games/code-person/Theme.tnkl|Theme|TNKL
tinker/tests/run/glowspeed.tnkr|GlowSpeed|TNKR'
. "$(dirname "$0")/tinker-test.sh"
