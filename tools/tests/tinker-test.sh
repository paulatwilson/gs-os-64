# Shared by the Tinker tests: each sets these, then runs this with ". ":
#   NAME     the program's name on the disk (Users/paul/NAME)
#   PROGRAM  its source, tinker/tests/run/...
#   SRC      the C file the leak goes into
#   OLD/NEW  the exact lines taken out, and what goes in their place
#   ALSO     optional: more files for Users/paul, each "source|name|TYPE",
#            one a line (a program's libraries, another program)
# With "leak" the leak is put in, in the build only: the source is put
# back before GS/OS starts, so it can't be committed by mistake. QEMU
# runs the disk as built (-o: not rebuilt from the put-back source); on
# quitting, the build is made again from it. It must stop with
# "out of memory" on screen.
set -e
cd "$(dirname "$0")/../.."
KEPT="build/$(basename "$SRC").kept"
if [ "$1" = "leak" ]; then
    cp "$SRC" "$KEPT"
    trap 'cp "$KEPT" "$SRC"; make all >/dev/null' EXIT
    OLD="$OLD" NEW="$NEW" perl -0pi -e '
        my ($o, $n) = ($ENV{OLD}, $ENV{NEW});
        my $c = () = /\Q$o\E/g;
        die "the lines to take out are there $c times, not once\n" unless $c == 1;
        s/\Q$o\E/$n/;' "$SRC"
elif [ -n "$1" ]; then
    echo "say nothing for the normal test, or leak"; exit 1
fi
make all
make all
if [ "$1" = "leak" ]; then
    cp "$KEPT" "$SRC"
fi
build/tools/mkvol add hard-disk.img "$PROGRAM" "Users/paul/$NAME" TNKR
if [ -n "$ALSO" ]; then
    echo "$ALSO" | while IFS='|' read -r from name type; do
        [ -n "$from" ] && build/tools/mkvol add hard-disk.img "$from" "Users/paul/$name" "$type"
    done
fi
make -o hard-disk.img run
