#!/bin/sh
# Runs jobs that Claude drops in while you're away: tools/jobs/watch.sh
#
# Leave it running in a Terminal window (it keeps the Mac awake). Stop it
# with Ctrl+C, or by making a file called work/jobs/STOP.
#
# A job is a file in work/jobs/queue ending in .job. Its first line is a
# script in this repo, with its options, or a make command, for example:
#
#     work/tinyvoca/train_test.sh
#     tools/promo/sing.sh music/offbyone offByOneSong
#     make test
#
# Only scripts inside the repo can run (.sh, .py or .js), or make: no
# other folders, no "..", nothing but letters, digits and - _ . / in the
# path. Jobs run from the repo's top folder, one at a time, oldest first.
# Python in work/tinyvoca uses its venv-train; other Python uses python3.
# Output goes to work/jobs/logs/NAME.log, and NAME.status says running, or
# "exit 0" (worked) or "exit N" (failed). Finished jobs move to work/jobs/done.
cd "$(dirname "$0")/../.." || exit 1
ROOT=$PWD
J=work/jobs
mkdir -p $J/queue $J/logs $J/done
export DIZIONE_DATA="$ROOT/work/tinyvoca/tiny-voca/weights/phonemizer"
export PYTORCH_ENABLE_MPS_FALLBACK=1
if [ "$1" != "--awake" ]; then
    exec caffeinate -i "$0" --awake
fi
echo "Watching $ROOT/$J/queue (Ctrl+C to stop)"
while [ ! -e $J/STOP ]; do
    job=$(ls $J/queue/*.job 2>/dev/null | head -n 1)
    if [ -z "$job" ]; then
        sleep 10
        continue
    fi
    name=$(basename "$job" .job)
    log="$J/logs/$name.log"
    set -- $(head -n 1 "$job")
    script=$1
    shift
    mv "$job" "$J/done/$name.job"
    run=""
    case "$script" in
        make) run="make" ;;
        *..*|/*) ;;
        *)
            if printf '%s' "$script" | grep -Eq '^[A-Za-z0-9_./-]+\.(sh|py|js)$' && [ -f "$script" ]; then
                case "$script" in
                    work/tinyvoca/*.py) run="work/tinyvoca/venv-train/bin/python -u $script" ;;
                    *.py) run="python3 -u $script" ;;
                    *.js) run="node $script" ;;
                    *) run="sh $script" ;;
                esac
            fi ;;
    esac
    if [ -z "$run" ]; then
        echo "refused: $script (must be make, or a .sh, .py or .js file in the repo)" > "$log"
        echo "exit refused" > "$J/logs/$name.status"
        echo "$(date '+%H:%M') $name: refused"
        continue
    fi
    echo running > "$J/logs/$name.status"
    echo "$(date '+%H:%M') $name: $script $*"
    $run "$@" > "$log" 2>&1
    code=$?
    echo "exit $code" > "$J/logs/$name.status"
    echo "$(date '+%H:%M') $name: exit $code"
done
echo "Stopped (work/jobs/STOP is there: delete it to run again)"
