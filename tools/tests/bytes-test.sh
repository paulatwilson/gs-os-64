#!/bin/sh
# Tinker's bytes: a list of 0 to 255 kept one byte each, readBytes and
# writeBytes.
#   tools/tests/bytes-test.sh        the normal test
#   tools/tests/bytes-test.sh leak   with a leak put in on purpose (b = [...b, x] lets go of its
#                                    bytes but they keep their count, so they're copied and never
#                                    freed): it must stop with "out of memory", in the loop adding
#                                    100,000 bytes or the leak loop after it
# Builds, puts two projects in Documents/Tinker/Projects ("bytes" and
# "wrong bytes") and starts GS/OS. Then in GS/Term:
#   tinker Documents/Tinker/Projects/bytes
#   tinker deploy Documents/Tinker/Projects/bytes
#   Bytes           prints exactly tinker/tests/run/bytes.expected, ending
#                   "main, line 171: stopped: a byte is 0 to 255"
#   filetype "Tinker Test ELF"     BIN (it starts 0x7F, "ELF")
#   filetype "Tinker Test Data"    DAT
#   tinker "Documents/Tinker/Projects/wrong bytes"
#                   the 20 messages in tinker/tests/check/bytes.out (named
#                   main, not bytes)
SRC=tinker/runtime/bytes.c
OLD='        b->count = 1;
        *place = NULL;'
NEW='        *place = NULL; /* LEAK ON PURPOSE */'
PROJECTS='tinker/tests/run/bytes.tnkr|bytes|Bytes
tinker/tests/check/bytes.tnkr|wrong bytes|Wrong Bytes'
. "$(dirname "$0")/tinker-test.sh"
