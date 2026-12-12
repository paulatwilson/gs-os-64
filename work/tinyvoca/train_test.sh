#!/bin/sh
# The short British training test, on this Mac: work/tinyvoca/train_test.sh
#
# Turns the books in data/books into training clips, then trains tiny-voca
# for an hour with our British voices added. Each step is skipped if it has
# already finished, so it can be stopped and run again.
#
#   1. a Python 3.12 of its own (venv-train: the ML packages don't support
#      3.15 yet) and the aligner, about 3 GB, first time only
#   2. cut_books.py: chapters into sentences (data/clips-v2)
#   3. tiny-voca's prepare and annotate, with British phonemes (data/features-v2, data/annotations-v2)
#   4. one hour of training (runs/test-v2)
#   5. say a sentence in each new voice (out/brit-*.wav)
set -e
cd "$(dirname "$0")"
export DIZIONE_DATA="$PWD/tiny-voca/weights/phonemizer"
export PYTORCH_ENABLE_MPS_FALLBACK=1
PY=venv-train/bin/python
DEVICE=${DEVICE:-mps}
# Half tiny-voca's 9000-frame batches: the full size ran the M1's GPU out of
# memory at step 170. Lower it again (BATCH_FRAMES=3000) if that happens.
VOICES="karen-savage:F2 simon-evers:M2"
V=${V:-v2}   # a new name after a change to cutting, so old results stay apart
CLIPS=data/clips-$V FEATURES=data/features-$V ANNOTATIONS=data/annotations-$V RUN=runs/test-$V

if [ ! -x venv-train/bin/python ]; then
    [ -x /opt/homebrew/bin/python3.12 ] || brew install python@3.12
    /opt/homebrew/bin/python3.12 -m venv venv-train
fi
if ! $PY -c "import faster_whisper, librosa, transformers, torchaudio, dizione, tiny_voca" 2>/dev/null; then
    venv-train/bin/pip install --upgrade pip
    venv-train/bin/pip install torch torchaudio faster-whisper "av<18" librosa pyarrow scipy "transformers<5" huggingface_hub
    venv-train/bin/pip install -e "./tiny-voca[own]"
fi
venv-train/bin/hf download facebook/wav2vec2-lv-60-espeak-cv-ft --exclude "*.h5" "*.msgpack" "*.ot" >/dev/null

[ -f $CLIPS/test.jsonl ] || $PY cut_books.py --out clips-$V
[ -f runs/start.pt ] || $PY make_start.py $VOICES

for split in train validation test; do
    [ -f $FEATURES/$split.jsonl ] && grep -q '"complete": true' $FEATURES/$split.preparation.json 2>/dev/null && continue
    $PY brit_run.py prepare --inputs $CLIPS/$split.jsonl --split $split --speaker-column speaker \
        --config brit-config.json --output $FEATURES --resume
done

if ! grep -q '"complete": true' $ANNOTATIONS/annotations.json 2>/dev/null; then
    $PY brit_run.py annotate --features $FEATURES --output $ANNOTATIONS --dataset-revision books-$V \
        --config brit-config.json --device $DEVICE --resume
fi

# Train to STEPS (1500 is about two hours on the M1). It saves every 100
# steps. If it crashes (the M1's GPU has run out of memory before), it
# starts again from the last save, up to 10 times. A run that crashed
# before its first save is moved aside, as tiny-voca won't start in a
# folder that isn't empty.
STEPS=${STEPS:-1500}
tries=0
until [ -f $RUN/done-$STEPS ]; do
    if [ -f $RUN/last.pt ]; then
        START="--resume $RUN/last.pt"
    else
        [ -d $RUN ] && mv $RUN $RUN-stopped-$(date +%H%M%S)
        START="--init-from runs/start.pt --new-data"
    fi
    if $PY brit_run.py train --train $ANNOTATIONS/train.jsonl --validation $ANNOTATIONS/validation.jsonl \
        --output $RUN --config brit-config.json --device $DEVICE $START \
        --steps $STEPS --gan-start 100000 --teacher-final 0 --max-seconds 100000 \
        --batch-frames ${BATCH_FRAMES:-4500} --save-every 100; then
        touch $RUN/done-$STEPS
    else
        tries=$((tries + 1))
        [ $tries -ge 10 ] && { echo "Training crashed 10 times; stopping."; exit 1; }
        echo "Training stopped (crash $tries). Starting again from the last save..."
        sleep 5
    fi
done

for voice in karen-savage simon-evers; do
    $PY brit_run.py say $RUN/inference.pt $voice \
        "Hello! I'm Little Code Person. I live in a computer on the Isle of Wight, and I'd love a cup of tea." \
        out/brit-$voice-$V.wav
done
echo "Done. Listen: afplay out/brit-karen-savage-$V.wav; afplay out/brit-simon-evers-$V.wav"
