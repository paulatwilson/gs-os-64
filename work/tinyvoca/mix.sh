#!/bin/sh
# tiny-voca singing one of Little Code Person's songs over its backing, on
# this Mac (an experiment; run.sh sets tiny-voca up the first time):
#
#     work/tinyvoca/mix.sh                                  (Off By One, the man's voice)
#     work/tinyvoca/mix.sh music/offbyone offByOneSong F2   (the woman's)
#     work/tinyvoca/mix.sh music/openapple openAppleSong duet   (both, as the song says)
#     work/tinyvoca/mix.sh music/openapple openAppleSong blend:0.3   (a new voice: 30% her, 70% him)
#     VOICE_GAIN=1.4 work/tinyvoca/mix.sh ...               (the voice louder)
#     REVERB=0.4 work/tinyvoca/mix.sh ...                   (more room; 0 for none, 0.25 usual)
#     WOMAN_GAIN=1.5 work/tinyvoca/mix.sh ... duet          (her louder against him; 1.3 usual)
#     ROBOT=0.5 work/tinyvoca/mix.sh ...                    (more vocoder; 0 for none, 0.35 usual)
#
# Makes build/songs/FUNCTION-tinyvoca-VOICE.wav (the mix) and
# ...-voice.wav (the voice alone), and plays the mix.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE/../.."
LIB=${1:-music/offbyone}
FN=${2:-offByOneSong}
VOICE=${3:-M2}
if [ ! -x "$HERE/venv/bin/python" ]; then
    echo "Run work/tinyvoca/run.sh first: it sets tiny-voca up." >&2
    exit 1
fi

# The song as text, and the song played (VoxBox's version too, for comparing).
PLAY=no tools/promo/sing.sh "$LIB" "$FN"
# The backing: the same song with its singing taken out.
grep -v -e '^line ' -e '^sung ' "build/songs/$FN.song" > "build/songs/$FN-backing.song"
build/promo/song "build/songs/$FN-backing.wav" build/voxbox/Words "build/songs/$FN-backing.song"

export DIZIONE_DATA="$HERE/tiny-voca/weights/phonemizer"
PYTHONPATH="$HERE" "$HERE/venv/bin/python" "$HERE/sing_song.py" --weights "$HERE/tiny-voca/weights" \
    --song "build/songs/$FN.song" --backing "build/songs/$FN-backing.wav" --syllables "build/songs/$FN.syllables" \
    --out "build/songs/$FN-tinyvoca-$VOICE.wav" --voice "$VOICE" --voice-gain "${VOICE_GAIN:-1.0}" --reverb "${REVERB:-0.25}" --woman-gain "${WOMAN_GAIN:-1.3}" --robot "${ROBOT:-0.35}"
if [ "${PLAY:-yes}" != no ] && command -v afplay >/dev/null 2>&1; then
    afplay "build/songs/$FN-tinyvoca-$VOICE.wav"
fi
