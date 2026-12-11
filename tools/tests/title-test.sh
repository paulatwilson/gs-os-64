#!/bin/sh
# Little Code Person's title screen, and Tinker's music, random numbers
# and keys.
#   tools/tests/title-test.sh        the normal test
#   tools/tests/title-test.sh leak   with a leak put in on purpose (Music's leak loop must stop: out of memory)
# Builds, puts Music, Title and Theme in Users/paul, and starts GS/OS.
# Then in GS/Term:
#   tinker Music
#   open Music      a song made at random plays; ten even bars fill up;
#                   type keys to see them; Leak loop counts to 300000
#   tinker Title
#   open Title      he floats up, the title glows, the theme plays; a key: he hops
NAME=Music
PROGRAM=tinker/tests/run/music.tnkr
SRC=tinker/runtime/music.c
OLD='        err = gs_play_song_data(file, size, loop != 0);
        free(file);'
NEW='        err = gs_play_song_data(file, size, loop != 0); /* LEAK ON PURPOSE */'
ALSO='tinker/games/code-person/Title.tnkr|Title|TNKR
tinker/games/code-person/Theme.tnkl|Theme|TNKL
tinker/games/code-person/Him.tnkl|Him|TNKL'
. "$(dirname "$0")/tinker-test.sh"
