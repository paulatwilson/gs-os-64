"""Episode 1: the GSFS slide gets a sixth step (self-defragging and safe
saving), and Note Pad replaces Defrag as the APP example. Everything after it
moves on by one. Edits slides.html in place.

    python3 gsfs6.py path/to/slides.html
"""
import re, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gsfs_review as g
from deck_review import sections, label_of, renumber


def main(p):
    s = open(p).read()
    labels = [label_of(m) for m in sections(s)]
    assert 'Slide 34' in labels and 'Slide 36' in labels, labels
    for old in (36, 35, 34):
        m = next(m for m in sections(s) if label_of(m) == f'Slide {old}')
        s = s[:m.start()] + renumber(m.group(0), old + 1) + s[m.end():]
    m = next(m for m in sections(s) if label_of(m) == 'Slide 29')
    t = m.group(0).replace('data-first="29"', 'data-first="30"', 1)
    s = s[:m.start()] + renumber(t, 30) + s[m.end():]
    m = next(m for m in sections(s) if label_of(m) == 'Slide 24')
    s = s[:m.start()] + g.gsfs_section(24) + s[m.end():]
    a = s.index('/* The five-step GSFS slide. */')
    b = s.index('\n', s.index('@keyframes lock-shackle', a)) + 1
    s = s[:a] + g.CSS.lstrip('\n') + s[b:]
    open(p, 'w').write(s)
    print('ok:', ', '.join(label_of(m) for m in sections(s)))


if __name__ == '__main__':
    main(sys.argv[1])
