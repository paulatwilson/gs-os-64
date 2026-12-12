#!/bin/sh
# The Maths library (tinker/lib/Maths.tnkl), with floatBits and bitsFloat.
#   tools/tests/maths-test.sh       the test (no leak option: the Maths
#                                   functions make no counted values)
# Builds, puts the project "maths" in Documents/Tinker/Projects and starts
# GS/OS. Then in GS/Term:
#   tinker Documents/Tinker/Projects/maths
#   tinker deploy Documents/Tinker/Projects/maths
#   Maths Test      prints exactly tinker/tests/run/maths.expected, ending
#                   "main, line 39: stopped: this decimal isn't a real number"
PROJECTS='tinker/tests/run/maths.tnkr|maths|Maths Test'
. "$(dirname "$0")/tinker-test.sh"
