#!/bin/bash
# Puts the Mac's Tinker projects on the disk, every time GS/OS starts
# (make run calls this), so tinker in GS/OS builds what's on the Mac.
#   tools/sync-projects.sh [DISK]      (hard-disk.img if left out)
#
# Each project in tinker/games/ (a folder with a project.info) goes to
# Users/paul/Documents/Tinker/Projects/NAME, NAME being its project.info
# name in lowercase, as tinker init names a project's folder. Tinker
# files lose their endings, as on GS/OS.
#
#   - Only files that changed on the Mac are copied.
#   - project.info keeps the version GS/OS has, as tinker moves it on
#     with each build there.
#   - A file changed in GS/OS (in the Workshop, say) is never written
#     over: it's named, and left for you to bring back to the Mac.
#   - A file taken out on the Mac stays on the disk.
#
# What was last copied is kept in build/project-sync, to tell a change
# made in GS/OS from an old copy.
set -e
cd "$(dirname "$0")/.."
DISK="${1:-hard-disk.img}"
MKVOL=build/tools/mkvol
SEEN="build/project-sync/$(basename "$DISK")"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
[ -x "$MKVOL" ] || { echo "sync-projects: no $MKVOL (make all first)"; exit 1; }
[ -f "$DISK" ] || { echo "sync-projects: no $DISK"; exit 1; }

no_version() { grep -v '^[[:space:]]*version[[:space:]]*=' "$1" || true; }

copied=0 kept=0
for from in tinker/games/*/; do
    from="${from%/}"
    [ -f "$from/project.info" ] || continue
    name=$(sed -n 's/^[[:space:]]*name[[:space:]]*=[[:space:]]*//p' "$from/project.info" | head -1)
    [ -n "$name" ] || { echo "sync-projects: $from/project.info has no name"; continue; }
    folder=$(printf '%s' "$name" | tr '[:upper:]' '[:lower:]')
    place="Users/paul/Documents/Tinker/Projects/$folder"
    seen="$SEEN/$folder"

    for d in Documents Documents/Tinker Documents/Tinker/Projects; do
        "$MKVOL" folder "$DISK" "Users/paul/$d" >/dev/null
    done
    (cd "$from" && echo . && find source assets -type d 2>/dev/null) | sed 's#^\.$##' | while read -r d; do
        if ! "$MKVOL" list "$DISK" "$place${d:+/$d}" >/dev/null 2>&1; then
            "$MKVOL" folder "$DISK" "$place${d:+/$d}" >/dev/null
            "$MKVOL" access "$DISK" "$place${d:+/$d}" "CRUD- CRUD- CRUD-" >/dev/null
        fi
    done

    while read -r f; do
        case "$f" in
            *.tnkr) to="${f%.tnkr}"; t=TNKR ;;
            *.tnkl) to="${f%.tnkl}"; t=TNKL ;;
            *) to="$f"; t=auto ;;
        esac
        mac="$from/$f"
        disk="$TMP/disk"
        rm -f "$disk"
        "$MKVOL" get "$DISK" "$place/$to" "$disk" >/dev/null 2>&1 || rm -f "$disk"

        # What to compare: project.info without its version line.
        want="$mac" have="$disk" last="$seen/$f"
        if [ "$f" = project.info ]; then
            no_version "$mac" > "$TMP/want"; want="$TMP/want"
            if [ -f "$disk" ]; then no_version "$disk" > "$TMP/have"; have="$TMP/have"; fi
        fi

        if [ -f "$disk" ] && cmp -s "$want" "$have"; then
            mkdir -p "$(dirname "$last")"; cp "$want" "$last"
            continue                                    # the same already
        fi
        if [ -f "$disk" ] && [ -f "$last" ] && ! cmp -s "$have" "$last"; then
            echo "Kept, as it was changed in GS/OS: $folder/$to"
            kept=$((kept + 1))
            continue
        fi

        # Copy it, with GS/OS's version in project.info.
        put="$mac"
        if [ "$f" = project.info ] && [ -f "$disk" ]; then
            v=$(grep -m1 '^[[:space:]]*version[[:space:]]*=' "$disk" || true)
            if [ -n "$v" ]; then
                awk -v v="$v" '/^[[:space:]]*version[[:space:]]*=/ { print v; next } { print }' "$mac" > "$TMP/put"
                put="$TMP/put"
            fi
        fi
        "$MKVOL" add "$DISK" "$put" "$place/$to" "$t" >/dev/null
        "$MKVOL" access "$DISK" "$place/$to" "CRUD- CRUD- CRUD-" >/dev/null
        mkdir -p "$(dirname "$last")"; cp "$want" "$last"
        echo "Copied to GS/OS: $folder/$to"
        copied=$((copied + 1))
    done < <(cd "$from" && echo project.info && find source assets -type f 2>/dev/null | grep -v '/\.DS_Store$')
done
echo "Tinker projects: $copied file(s) copied to GS/OS, $kept kept as changed there"
