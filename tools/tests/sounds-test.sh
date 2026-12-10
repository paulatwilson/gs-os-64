#!/bin/sh
# Tinker Sounds test: a WAV, a song, and the song paused and going on.
#   tools/tests/sounds-test.sh        the normal test
#   tools/tests/sounds-test.sh leak   with a leak put in on purpose (it must stop: out of memory)
# Builds, puts Sounds in Users/paul, and starts GS/OS. Then in GS/Term:
#   tinker Sounds
#   Sounds          (it has no window: type its name, not open)
# Press Return when it asks. The song should go quiet at "go on", and
# come back where it left off after Return. Then it counts tries up to
# 300000, in tens of thousands.
NAME=Sounds
PROGRAM=tinker/tests/run/sounds.tnkr
SRC=tinker/runtime/runtime.c
OLD='    struct tk_string *e = tk_rt_text(buf, (i64)n);
    free(buf);'
NEW='    struct tk_string *e = tk_rt_text(buf, (i64)n); /* LEAK ON PURPOSE */'
. "$(dirname "$0")/tinker-test.sh"
