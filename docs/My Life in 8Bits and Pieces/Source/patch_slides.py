"""Puts the new Scout (arms, gloves, legs and trainers) into an episode's
slides.html in place of the sprite-disk buddy. Nibble is left as Paul drew him.
Run: python3 patch_slides.py path/to/slides.html"""
import sys, re, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import characters as c

p = sys.argv[1]
s = open(p).read()
m = re.search(r'<symbol id="sprite-disk" viewBox="[^"]*">.*?</symbol>', s, re.S)
s = s[:m.start()] + '<symbol id="sprite-disk" viewBox="0 0 120 140">' + c.scout('wave', 'sd') + '</symbol>' + s[m.end():]
open(p, 'w').write(s)
print('patched', p)
