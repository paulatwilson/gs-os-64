# Jetmobile trailer (10 Dec 2026)

The opening, rendered as a trailer, with "HEY DINGUS, IT'S COMING SOON" where
PRESS SPACE goes. 59 s, 1920 by 1080 (the 16:10 picture with black sides).

- `assets.py`: the PLEASE STAND BY card, Hyper Dairy (from `../hyper.py`) and his float.
- `opening.py`: the frames. `python3 opening.py FIRST LAST` writes `frames/`.
- `sound.py`: `Theme.mid` on a little chiptune band, plus the effects.

It needs `L/`: the title pictures from `disk/jetmobile/pictures` drawn at 1600
by 1000 (the step 1 patch), `Theme.mid`, and `assets.py`'s output. Then:

    ffmpeg -framerate 30 -i frames/%05d.png -i trailer.wav \
      -filter_complex "[0:v]lenscorrection=k1=-0.05:k2=-0.02,scale=1728:1080,pad=1920:1080:96:0,format=yuv420p[v]" \
      -map "[v]" -map 1:a -c:v libx264 -crf 18 -c:a aac -b:a 192k "Jetmobile trailer.mp4"

A preview, not the game: the game draws its opening itself.
