#!/bin/sh
# The tiny-voca singing test, on this Mac: work/tinyvoca/run.sh
#
# The first time, it fetches tiny-voca (Apache 2.0) and its weights (about
# 110 MB) and makes a Python of its own here (venv, about 1 GB, mostly
# PyTorch). After that it just sings. Nothing here goes into GS/OS: it's
# an experiment, kept out of git (work/tinyvoca/.gitignore).
#
# It makes out/sung-M2.wav and out/sung-F2.wav (Off By One's chorus, sung
# to the song's notes, man and woman), and out/spoken-M2.wav and
# out/spoken-F2.wav (the same words said), then plays the sung ones.
set -e
cd "$(dirname "$0")"
if [ ! -d tiny-voca ]; then
    git clone --depth 1 https://github.com/n4ze3m/tiny-voca
fi
if [ ! -d venv ]; then
    python3 -m venv venv
    venv/bin/pip install --upgrade pip
    venv/bin/pip install torch huggingface_hub
    venv/bin/pip install -e "./tiny-voca[own]"
fi
if [ ! -f tiny-voca/weights/tiny-voca.pt ]; then
    venv/bin/hf download n4ze3m/tiny-voca --local-dir tiny-voca/weights
fi
export DIZIONE_DATA="$PWD/tiny-voca/weights/phonemizer"
venv/bin/python sing_test.py --weights tiny-voca/weights --out out
if command -v afplay >/dev/null 2>&1; then
    echo "Playing the man's, then the woman's."
    afplay out/sung-M2.wav
    afplay out/sung-F2.wav
fi
