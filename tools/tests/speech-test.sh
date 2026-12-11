#!/bin/sh
# VoxBox, Music Shop's voice, from Tinker: speaking and singing.
#   tools/tests/speech-test.sh        the normal test
#   tools/tests/speech-test.sh leak   with a leak put in on purpose (the leak loop must stop: out of memory)
# Builds, puts Speech in Users/paul (with Title and Theme, for the theme
# sung), and starts GS/OS. Then in GS/Term:
#   tinker Speech
#   Speech          (it has no window: type its name, not open)
# Press Return when it asks. You should hear: a plain voice; a high one
# asking a question; a deep robot saying "G P U" and "three hundred
# thousand"; "hello world"; a line cut off by "Cut off"; then a bass with
# "I live inside the code" sung each time round. "300 words" should say
# Too big. Then it counts lines said, up to 300000.
#   tinker Title
#   open Title      the theme, with him singing once the intro is over
NAME=Speech
PROGRAM=tinker/tests/run/speech.tnkr
SRC=userland/lib/speech.c
OLD='    err = gs_sound_hand_over(g.share, SOUND_SAY, g.used, NULL, 0);
    gs_share_drop(g.share);'
NEW='    err = gs_sound_hand_over(g.share, SOUND_SAY, g.used, NULL, 0); /* LEAK ON PURPOSE */'
ALSO='tinker/games/code-person/Title.tnkr|Title|TNKR
tinker/games/code-person/Theme.tnkl|Theme|TNKL'
. "$(dirname "$0")/tinker-test.sh"
