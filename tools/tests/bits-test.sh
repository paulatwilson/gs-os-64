#!/bin/sh
# Tinker's bit operators: & | ^ ~ << >> >>> and their = forms.
#   tools/tests/bits-test.sh        the test (no leak option: bit
#                                   operators make no counted values)
# Builds, puts two projects in Documents/Tinker/Projects ("bits" and
# "wrong bits") and starts GS/OS. Then in GS/Term:
#   tinker Documents/Tinker/Projects/bits
#   tinker deploy Documents/Tinker/Projects/bits
#   Bits            prints exactly tinker/tests/run/bits.expected, ending
#                   "main, line 73: stopped: a shift moves 0 to 63 places"
#   tinker "Documents/Tinker/Projects/wrong bits"
#                   the 16 messages in tinker/tests/check/bits.out (named
#                   main, not bits)
PROJECTS='tinker/tests/run/bits.tnkr|bits|Bits
tinker/tests/check/bits.tnkr|wrong bits|Wrong Bits'
. "$(dirname "$0")/tinker-test.sh"
