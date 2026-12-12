# Shared by the Tinker tests: each sets these, then runs this with ". ":
#   NAME     the program's name on the disk (Users/paul/NAME)
#   PROGRAM  its source, tinker/tests/run/... (NAME and PROGRAM may be
#            left out by a test that only brings PROJECTS)
#   SRC      the C file the leak goes into
#   OLD/NEW  the exact lines taken out, and what goes in their place
#            (left out by a test with no leak to put in: a game that
#            adds nothing to Tinker's libraries)
#   ALSO     optional: more files for Users/paul, each "source|name|TYPE",
#            one a line (a program's libraries, another program); added
#            after PROJECTS, so a project can be given more files
#   PROJECTS optional: Tinker projects (docs/workshop-spec.md, "The project
#            folder") for Users/paul/Documents/Tinker/Projects, each
#            "source|folder|name", one a line: source is a project's
#            folder in the repo, or a single .tnkr, which becomes its
#            source/main with a project.info naming it name. Tinker files
#            lose their endings, as on GS/OS; everything is Paul's to
#            change, so tinker can build it and move its version on
# With "leak" the leak is put in, in the build only: the source is put
# back before GS/OS starts, so it can't be committed by mistake. QEMU
# runs the disk as built (-o: not rebuilt from the put-back source); on
# quitting, the build is made again from it. It must stop with
# "out of memory" on screen.
set -e
cd "$(dirname "$0")/../.."
KEPT="build/$(basename "$SRC").kept"
if [ "$1" = "leak" ] && [ -z "$SRC" ]; then
    echo "this test has no leak option"; exit 1
fi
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
[ -z "$PROGRAM" ] || build/tools/mkvol add hard-disk.img "$PROGRAM" "Users/paul/$NAME" TNKR
if [ -n "$PROJECTS" ]; then
    echo "$PROJECTS" | while IFS='|' read -r from folder name; do
        [ -n "$from" ] || continue
        place="Users/paul/Documents/Tinker/Projects/$folder"
        for d in Documents Documents/Tinker Documents/Tinker/Projects; do
            build/tools/mkvol folder hard-disk.img "Users/paul/$d"
        done
        if [ -d "$from" ]; then
            # The project's own layout: project.info, source and assets.
            (cd "$from" && echo . && find source assets -type d) | sed 's#^\.$##' | while read -r d; do
                build/tools/mkvol folder hard-disk.img "$place${d:+/$d}"
                build/tools/mkvol access hard-disk.img "$place${d:+/$d}" "CRUD- CRUD- CRUD-"
            done
            (cd "$from" && echo project.info && find source assets -type f) | while read -r f; do
                case "$f" in
                    *.tnkr) to="${f%.tnkr}"; t=TNKR ;;
                    *.tnkl) to="${f%.tnkl}"; t=TNKL ;;
                    *) to="$f"; t=auto ;;
                esac
                build/tools/mkvol add hard-disk.img "$from/$f" "$place/$to" "$t"
                build/tools/mkvol access hard-disk.img "$place/$to" "CRUD- CRUD- CRUD-"
            done
        else
            info="build/$(echo "$folder" | tr ' ' '-').project.info"
            printf 'name = %s\nid = %s\nversion = 1.0.0\n' "$name" \
                "$(printf '%s' "$name" | cksum | awk '{ printf "%016x", $1 }')" > "$info"
            for d in "" /source; do
                build/tools/mkvol folder hard-disk.img "$place$d"
                build/tools/mkvol access hard-disk.img "$place$d" "CRUD- CRUD- CRUD-"
            done
            build/tools/mkvol add hard-disk.img "$info" "$place/project.info" auto
            build/tools/mkvol add hard-disk.img "$from" "$place/source/main" TNKR
            for f in project.info source/main; do
                build/tools/mkvol access hard-disk.img "$place/$f" "CRUD- CRUD- CRUD-"
            done
        fi
    done
fi
if [ -n "$ALSO" ]; then
    echo "$ALSO" | while IFS='|' read -r from name type; do
        [ -n "$from" ] || continue
        # Its folders first, if they're new.
        up=""
        for part in $(dirname "$name" | tr ' /' '\001 '); do
            up="$up${up:+/}$(echo "$part" | tr '\001' ' ')"
            [ "$up" = "." ] || build/tools/mkvol folder hard-disk.img "Users/paul/$up"
        done
        build/tools/mkvol add hard-disk.img "$from" "Users/paul/$name" "$type"
    done
fi
make -o hard-disk.img run
