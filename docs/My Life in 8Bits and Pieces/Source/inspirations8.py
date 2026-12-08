"""Episode 1, slide 9: eight inspirations in two rows of four. Edits slides.html in place.

    python3 inspirations8.py path/to/slides.html
"""
import sys

NEW = '''<article style="--accent:#c79ad6"><img src="retrobytes.svg" alt="A magnifying glass over an obscure old computer and its manual"><h3>RetroBytes</h3><p>Digging into computing’s obscure corners</p></article>
<article style="--accent:#ec8a85"><img src="grow-now-games.svg" alt="A pixel sprout growing out of a game cartridge"><h3>Grown Now! Games</h3><p>[Paul: one line about the channel]</p></article>
<article style="--accent:#7fd3d8"><img src="nostalgia-nerd.svg" alt="An open history book beside a retro television and a video cassette"><h3>Nostalgia Nerd</h3><p>The stories behind retro tech</p></article>
<article style="--accent:#f1a9c9"><img src="ctrl-alt-rees.svg" alt="Ctrl and Alt keycaps beside a handheld games console"><h3>ctrl-alt-rees</h3><p>A British collector, always tinkering</p></article>
'''

CSS = '''
/* Slide 9 with eight channels: two rows of four. */
.inspirations.eight { row-gap:3.2vh; column-gap:1.6vw; margin-top:2.4vh }
.inspirations.eight img { max-height:17vh; object-fit:contain }
.inspirations.eight h3 { margin:1.2vh 0 .4vh; font-size:clamp(16px,1.45vw,26px) }
.inspirations.eight p { font-size:clamp(13px,1.1vw,19px) }
'''


def main(p):
    s = open(p).read()
    if 'retrobytes.svg' not in s:
        anchor = '<h3>The 8-Bit Guy</h3><p>Restoring old machines and writing new games</p></article>\n'
        assert anchor in s
        s = s.replace(anchor, anchor + NEW)
        s = s.replace('<div class="inspirations">', '<div class="inspirations eight">', 1)
    if 'Slide 9 with eight channels' not in s:
        i = s.index('\n', s.index('.inspirations p {')) + 1
        s = s[:i] + CSS.lstrip('\n') + s[i:]
    open(p, 'w').write(s)
    print('ok')


if __name__ == '__main__':
    main(sys.argv[1])
