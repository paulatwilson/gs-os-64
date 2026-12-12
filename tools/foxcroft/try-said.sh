#!/bin/sh
# try-said.sh: build and run the Said parser's tests (tools/foxcroft/saidtest.c)
# with Little Foxcroft's Words, Endings and Grammar, on the Mac or Linux.
#     sh tools/foxcroft/try-said.sh
cd "$(dirname "$0")/../.." || exit 1
cc -O1 -Iuserland/include -Icommon/include -Wno-incompatible-library-redeclaration \
   tools/foxcroft/saidtest.c -o /tmp/saidtest || exit 1
/tmp/saidtest disk/foxcroft/parser tools/foxcroft/said-tests.txt
