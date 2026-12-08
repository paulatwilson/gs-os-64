"""Episode 1 deck review (8 Dec 2026). Edits slides.html in place:

- slides 12 and 13 as step-through slides, true to this episode's code
  (12 to 15: the machine; 16 to 19: startup)
- "What does an OS need to do?" before "What goes where?"
- every slide numbered straight through, 1 to 28
- the timer slide's pictures: a clock for the timer, a chip for the
  interrupt controller, a task queue for the scheduler

    python3 deck_review.py path/to/slides.html
"""
import re, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import slide_steps as st

CLOCK = ('<symbol id="sprite-clock" viewBox="0 0 120 120"><ellipse cx="60" cy="112" rx="34" ry="6" fill="#080a12" opacity=".25"/>'
         '<path d="M38 98l-8 10m52-10 8 10" stroke="#d3d5d6" stroke-width="7" stroke-linecap="round"/>'
         '<circle cx="30" cy="24" r="12" fill="#f3cd6c" stroke="#2e344e" stroke-width="4"/><circle cx="90" cy="24" r="12" fill="#f3cd6c" stroke="#2e344e" stroke-width="4"/>'
         '<circle cx="60" cy="62" r="42" fill="#efab79" stroke="#2e344e" stroke-width="4"/><circle cx="60" cy="62" r="32" fill="#fbf1dc"/>'
         '<path d="M60 34v6M60 84v6M32 62h6M82 62h6" stroke="#c98664" stroke-width="4" stroke-linecap="round"/>'
         '<circle cx="49" cy="58" r="4" fill="#302a38"/><circle cx="71" cy="58" r="4" fill="#302a38"/>'
         '<path d="M50 70q10 8 20 0" fill="none" stroke="#c98664" stroke-width="4" stroke-linecap="round"/></symbol>')
QUEUE = ('<symbol id="sprite-queue" viewBox="0 0 120 120"><ellipse cx="60" cy="112" rx="38" ry="6" fill="#080a12" opacity=".25"/>'
         '<rect x="44" y="12" width="62" height="50" rx="9" fill="#4f7d92" stroke="#2e344e" stroke-width="4"/>'
         '<rect x="30" y="28" width="62" height="50" rx="9" fill="#6aa5bd" stroke="#2e344e" stroke-width="4"/>'
         '<rect x="14" y="44" width="62" height="56" rx="9" fill="#bde3f0" stroke="#2e344e" stroke-width="4"/>'
         '<circle cx="34" cy="68" r="4" fill="#25283f"/><circle cx="56" cy="68" r="4" fill="#25283f"/>'
         '<path d="M36 80q9 8 18 0" fill="none" stroke="#4f7d92" stroke-width="4" stroke-linecap="round"/>'
         '<path d="M88 92h20m-7-7 7 7-7 7" fill="none" stroke="#f3cd6c" stroke-width="5" stroke-linecap="round" stroke-linejoin="round"/></symbol>')


def sections(s):
    return list(re.finditer(r'<section class="slide[^"]*"[^>]*>.*?</section>', s, re.S))


def label_of(m):
    return re.search(r'aria-label="([^"]*)"', m.group(0)[:400]).group(1)


def renumber(sec, n):
    sec = re.sub(r'aria-label="Slide [^"]*"', f'aria-label="Slide {n}"', sec, count=1)
    return re.sub(r'(<span>)\d+(</span></div></section>)$', lambda m: f'{m.group(1)}{n:02d}{m.group(2)}', sec)


def main(p):
    s = open(p).read()
    # 2. their animations, once
    if 'Step-through slides 12 and 13' not in s:
        i = s.index('\n', s.index('@keyframes point-to-folder')) + 1
        s = s[:i] + st.CSS.lstrip('\n') + s[i:]
    else:  # update the existing block
        a = s.index('/* Step-through slides 12 and 13')
        b = s.index('@keyframes start-dot', a)
        b = s.index('\n', b) + 1
        s = s[:a] + st.CSS.lstrip('\n') + s[b:]
    # 3. the step builder
    a = s.index('// Build ')
    b = s.index('historySlide.replaceWith(historySteps);', a) + len('historySlide.replaceWith(historySteps);')
    if s[b:b + 4] == '\n});':
        b += 4
    s = s[:a] + st.JS_NEW + s[b:]
    # 4. the basics before the design: swap slides 10 and 11
    secs = sections(s)
    m10 = next(m for m in secs if label_of(m) == 'Slide 10')
    m11 = next(m for m in secs if label_of(m) == 'Slide 11')
    assert m10.end() <= m11.start()
    a10, a11 = renumber(m11.group(0), 10), renumber(m10.group(0), 11)
    s = s[:m10.start()] + a10 + s[m10.end():m11.start()] + a11 + s[m11.end():]
    # 5. straight-through numbers after the step slides: 14 to 22 become 20 to 28
    for old in range(22, 13, -1):
        m = next(m for m in sections(s) if label_of(m) == f'Slide {old}')
        s = s[:m.start()] + renumber(m.group(0), old + 6) + s[m.end():]
    # 5b. the machine and startup, as step-through slides
    new12 = st.section(12, 'The machine', 'chip', 'Built from the ground up', 'From source code to a running computer',
                       'Development environment', st.MACHINE)
    new16 = st.section(16, 'Startup', 'disk', 'Boot sequence', 'How does it reach the prompt?', 'Boot sequence', st.STARTUP)
    for key, new in (('Slide 12', new12), ('Slide 13', new16)):
        m = next(m for m in sections(s) if label_of(m) == key)
        s = s[:m.start()] + new + s[m.end():]
    # 6. the timer slide's pictures
    if 'id="sprite-clock"' not in s:
        i = s.index('</symbol>', s.index('<symbol id="sprite-console"')) + len('</symbol>')
        s = s[:i] + '\n' + CLOCK + '\n' + QUEUE + s[i:]
    m = next(m for m in sections(s) if label_of(m) == 'Slide 22')
    t = m.group(0)
    t = t.replace('<use href="#sprite-chip"></use></svg><strong>ARM timer', '<use href="#sprite-clock"></use></svg><strong>ARM timer')
    t = t.replace('<use href="#sprite-console"></use></svg><strong>GICv2', '<use href="#sprite-chip"></use></svg><strong>GICv2')
    t = t.replace('<use href="#sprite-file"></use></svg><strong>Scheduler', '<use href="#sprite-queue"></use></svg><strong>Scheduler')
    s = s[:m.start()] + t + s[m.end():]
    open(p, 'w').write(s)
    print('ok:', ', '.join(label_of(m) for m in sections(s)))


if __name__ == '__main__':
    main(sys.argv[1])
