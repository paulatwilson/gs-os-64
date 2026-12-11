#!/bin/sh
# Little Code Person, step 1: his home and him (the game), the title
# drawing him the same way, Tinker's Clock and the time zone, and how
# many glowing sprites a frame there's room for.
#   tools/tests/home-test.sh        the normal test
#   tools/tests/home-test.sh leak   with a leak put in on purpose (Dates' leak loop must stop: out of memory)
# Builds, puts three projects in Documents/Tinker/Projects ("dates",
# "little code person" and "glow speed") and starts GS/OS. Then in
# GS/Term, one at a time (close each before the next, and close them all
# before quitting QEMU), in each project's folder (cd
# Documents/Tinker/Projects/dates, and so on), tinker, then tinker
# deploy, then:
#   open Dates      today's date and time (UK time); "Known dates: 10 of
#                   10 right" in green; the Leak loop button counts to 300000
#   open "Little Code Person"
#                   a key skips the intro, a key on the title starts the
#                   game: the Core Room in neon; he floats, then walks
#                   (side on) to the bed, terminal or power cell, turns to
#                   you, and sometimes says a line; any key: "Hello!"; the
#                   day and time top right
#   open "Glow Speed"
#                   more and more glowing sprites, Ink first, then the
#                   GPU; it ends with "At 30 frames a second: Ink ..., GPU ..."
NAME=Dates
PROGRAM=tinker/tests/run/clock.tnkr
SRC=tinker/runtime/clock.c
OLD='    return tk_rt_text(l.place, (i64)strlen(l.place));'
NEW='    char big[4096]; memset(big, 1, sizeof(big)); (void)tk_rt_text(big, sizeof(big)); /* LEAK ON PURPOSE */
    return tk_rt_text(l.place, (i64)strlen(l.place));'
PROJECTS='tinker/tests/run/clock.tnkr|dates|Dates
tinker/games/code-person|little code person|Little Code Person
tinker/tests/run/glowspeed.tnkr|glow speed|Glow Speed'
ALSO='tinker/games/code-person/source/him/him.tnkl|Documents/Tinker/Projects/glow speed/source/him/him|TNKL'
. "$(dirname "$0")/tinker-test.sh"
