#!/bin/sh
# Little Code Person's title screen, and Tinker's music, random numbers
# and keys.
#   tools/tests/title-test.sh        the normal test
#   tools/tests/title-test.sh leak   with a leak put in on purpose (Music's leak loop must stop: out of memory)
# Builds, puts two projects in Documents/Tinker/Projects, "music" and
# "little code person", and starts GS/OS. Then in GS/Term:
#   cd Documents/Tinker/Projects/music
#   tinker
#   tinker deploy
#   open Music      a song made at random plays; ten even bars fill up;
#                   type keys to see them; Leak loop counts to 300000
#   cd "../little code person"
#   tinker
#   tinker deploy
#   open "Little Code Person"
#                   press a key to skip the intro: he floats up, the title
#                   glows, the theme plays; a key: he hops and says hello
NAME=Music
PROGRAM=tinker/tests/run/music.tnkr
SRC=tinker/runtime/music.c
OLD='        err = gs_play_song_data(file, size, loop != 0);
        free(file);'
NEW='        err = gs_play_song_data(file, size, loop != 0); /* LEAK ON PURPOSE */'
PROJECTS='tinker/tests/run/music.tnkr|music|Music
tinker/games/code-person|little code person|Little Code Person'
. "$(dirname "$0")/tinker-test.sh"
