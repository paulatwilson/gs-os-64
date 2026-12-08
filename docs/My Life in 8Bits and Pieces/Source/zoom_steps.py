"""Step-through slides: the current card opens up big and wide, the others
close down to their picture and title. Stepping on, the card just left
shrinks as the next one grows. Edits slides.html in place.

    python3 zoom_steps.py path/to/slides.html
"""
import sys

CSS = '''
/* Step-through slides: the current card opens up big; the others close down. */
.history .columns, .history.five .columns { display:flex; gap:1vw; align-items:stretch; height:64vh; flex:none }
.history .card { overflow:hidden }
.history .card { flex:1 1 0; min-width:0 }
.history .card:not([aria-current="step"]) { align-self:flex-start }
.history .card[aria-current="step"] { flex-grow:4.5 }
.history .card:not([aria-current="step"]) p { display:none }
.history .card:not([aria-current="step"]) h3 { font-size:clamp(13px,1.05vw,19px); line-height:1.2 }
.history .card .history-art { height:13vh }
.history .card[aria-current="step"] .history-art { height:32vh }
.history .card[aria-current="step"] h3 { font-size:clamp(20px,2vw,36px) }
.history .card[aria-current="step"] p { font-size:clamp(15px,1.35vw,25px); max-width:62ch }
@media screen and (prefers-reduced-motion:no-preference) {
  .history.active .card[aria-current="step"] { animation:card-grow .65s ease both }
  .history.active .card[aria-current="step"] .history-art { animation:art-grow .65s ease both }
  .history.active .card.previous { animation:card-shrink .65s ease both }
  .history.active .card.previous .history-art { animation:art-shrink .65s ease both }
  .history.active .card[aria-current="step"] p { animation:text-in .5s .35s ease both }
}
@keyframes card-grow { from { flex-grow:1 } to { flex-grow:4.5 } }
@keyframes card-shrink { from { flex-grow:4.5 } to { flex-grow:1 } }
@keyframes art-grow { from { height:13vh } to { height:32vh } }
@keyframes art-shrink { from { height:32vh } to { height:13vh } }
@keyframes text-in { from { opacity:0; transform:translateY(8px) } to { opacity:1; transform:none } }
'''

OLD_JS = "      if (index === currentIndex) panel.setAttribute('aria-current', 'step');"
NEW_JS = ("      if (index === currentIndex) panel.setAttribute('aria-current', 'step');\n"
          "      panel.classList.toggle('previous', index === currentIndex - 1);   // shrinks as the next grows")


def main(p):
    s = open(p).read()
    if 'the current card opens up big' in s:
        a = s.index('/* Step-through slides: the current card opens up big')
        b = s.index('\n', s.index('@keyframes text-in', a)) + 1
        s = s[:a] + s[b:]
    i = s.index('\n', s.index('@keyframes extra')) + 1
    s = s[:i] + CSS.lstrip('\n') + s[i:]
    if "panel.classList.toggle('previous'" not in s:
        assert OLD_JS in s
        s = s.replace(OLD_JS, NEW_JS)
    open(p, 'w').write(s)
    print('ok')


if __name__ == '__main__':
    main(sys.argv[1])
