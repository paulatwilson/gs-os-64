"""Episode 1: a five-step security slide straight after the GSFS steps,
replacing the old "Files belong to people" slide. True to this episode's
kernel/core/access.c. Edits slides.html in place.

    python3 security_review.py path/to/slides.html
"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from slide_steps import card
from deck_review import sections, label_of, renumber

OWN, GRP, ALL = '#eed276', '#80b6c7', '#c79ad6'
YES, NO = '#91cf80', '#596775'


def block(x, y, letters, colour, label, who, cls=''):
    """One block of five letters, in a box of its colour."""
    t = ''.join(f'<tspan style="fill:{YES if ch != "-" else NO}">{ch}</tspan>' for ch in letters)
    return (f'<g class="{cls}"><rect x="{x}" y="{y}" width="70" height="44" rx="5" fill="#252631" stroke="{colour}" stroke-width="2.5"/>'
            f'<text x="{x + 35}" y="{y + 20}" style="text-anchor:middle;font-size:14px;letter-spacing:1px">{t}</text>'
            f'<text x="{x + 35}" y="{y + 36}" style="text-anchor:middle;fill:{colour}">{label}</text>'
            f'<text x="{x + 35}" y="{y + 60}" style="text-anchor:middle;fill:#8c92ae">{who}</text></g>')


def chip(x, y, name):
    return (f'<rect x="{x}" y="{y}" width="92" height="22" rx="4" fill="#252631" stroke="#8c92ae" stroke-width="1.2"/>'
            f'<text x="{x + 8}" y="{y + 15}">{name}</text>'
            f'<text x="{x + 86}" y="{y + 15}" style="text-anchor:end;fill:{OWN}">nibble</text>')


def letter_row(y, l, folder, file_):
    return (f'<text x="22" y="{y}" style="fill:{YES};font-size:13px">{l}</text>'
            f'<text x="40" y="{y}">{folder}</text><text x="176" y="{y}">{file_}</text>')


def step(x, y, name, ok, cls):
    mark = (f'<path d="M{x + 4} {y - 3}l3 3 6-7" fill="none" stroke="{YES}" stroke-width="2.5" stroke-linecap="round"/>' if ok
            else f'<path d="M{x + 4} {y - 9}l7 7m0-7-7 7" stroke="#e03a3e" stroke-width="2.5" stroke-linecap="round"/>')
    return (f'<g class="walk {cls}"><rect x="{x}" y="{y - 14}" width="17" height="17" rx="3" fill="#252631"/>{mark}</g>'
            f'<text x="{x + 24}" y="{y}">{name}</text>')


SECURITY = [
    card('Login gives nibble’s user and group to every program nibble starts', f'''  <rect x="8" y="30" width="62" height="64" rx="5" fill="#101016" stroke="#8c92ae" stroke-width="1.5"/>
  <path d="M9 31h60v4H9z" fill="#61bb46"/><path d="M9 35h60v3H9z" fill="#009ddc"/>
  <text x="14" y="54" style="fill:#e7e5df">login</text><text x="14" y="72" style="fill:{OWN}">nibble</text><text x="14" y="88" style="fill:{GRP}">users</text>
  <path class="who-arrow" d="M72 62h40" stroke="{OWN}" stroke-width="3" stroke-dasharray="4 4"/><path d="M110 56l7 6-7 6" fill="none" stroke="{OWN}" stroke-width="3"/>
  {chip(126, 22, 'shell')}{chip(126, 51, 'type')}{chip(126, 80, 'cat')}''',
         'Who you are', 'Login gives every program you start your user and your group.',
         'So when <code>type</code> asks to open a file, the kernel knows exactly who’s asking.'),
    card('A file’s three blocks of five letters: CRUD- for its owner, -R--- for its group, -R--- for everyone', f'''  <text x="125" y="20" style="text-anchor:middle;fill:#e7e5df">My Notes</text>
  {block(12, 30, 'CRUD-', OWN, 'owner', 'nibble', 'blk b1')}{block(90, 30, '-R---', GRP, 'group', 'users', 'blk b2')}{block(168, 30, '-R---', ALL, 'everyone', 'anyone else', 'blk b3')}''',
         'Three blocks', 'Every file and folder carries three blocks of five letters: owner, group, everyone.',
         'The kernel uses exactly one: the owner’s if it’s yours, the group’s if you share it, otherwise everyone’s.'),
    card('What each letter means on a folder and on a file', f'''  <text x="40" y="18" style="fill:#8c92ae">on a folder</text><text x="176" y="18" style="fill:#8c92ae">on a file</text>
  <path d="M16 24h218" stroke="#383642" stroke-width="2"/>
  {letter_row(41, 'C', 'add inside', '–')}{letter_row(60, 'R', 'look in, go through', 'open it')}
  {letter_row(79, 'U', 'rename it', 'change it')}{letter_row(98, 'D', 'delete it', 'delete it')}{letter_row(117, 'X', 'run an APP', 'run it')}
  <rect class="letter-scan" x="14" y="28" width="222" height="18" rx="3" fill="{OWN}" fill-opacity=".14"/>''',
         'Five letters', 'C create, R read, U update, D delete, X run.',
         'R on a folder lets you look inside and go through it, so a private home is private all the way down.'),
    card('sam asks for a file in nibble’s home: the kernel checks R on each folder and stops at the private home', f'''  <rect x="10" y="8" width="230" height="24" rx="12" fill="#252631"/>
  <text x="22" y="24"><tspan style="fill:{GRP}">sam</tspan> → open nibble’s My Notes</text>
  {step(22, 58, '/Hard Disk   R', True, 'w1')}{step(22, 82, 'Users   R', True, 'w2')}{step(22, 106, 'nibble (private)', False, 'w3')}
  <text class="walk w3" x="214" y="106" style="text-anchor:end;fill:#e03a3e">denied</text>''',
         'The kernel checks', 'On every request, the kernel walks the path and needs R on each folder on the way.',
         'Then it checks the letter for the job: R to open, U to change, D to delete, C to add, X to run.'),
    card('The extras: the ProDOS lock, admins, run as owner and hashed passwords', f'''  <g class="extra e1"><rect x="10" y="8" width="112" height="52" rx="5" fill="#252631"/>
  <path d="M24 30v-6a8 8 0 0 1 16 0v6" fill="none" stroke="#c9ccd4" stroke-width="3.5"/><rect x="20" y="29" width="24" height="18" rx="3" fill="{OWN}"/>
  <text x="52" y="31">locked</text><text x="52" y="45" style="fill:#8c92ae">no changes</text></g>
  <g class="extra e2"><rect x="128" y="8" width="112" height="52" rx="5" fill="#252631"/>
  <path d="M138 44l4-18 8 9 6-12 6 12 8-9 4 18z" fill="{OWN}"/>
  <text x="180" y="31">admins</text><text x="180" y="45" style="fill:#8c92ae">everything</text></g>
  <g class="extra e3"><rect x="10" y="66" width="112" height="52" rx="5" fill="#252631"/>
  <circle cx="28" cy="88" r="7" fill="none" stroke="{GRP}" stroke-width="3.5"/><path d="M34 92l10 10m-4-4 4-4" stroke="{GRP}" stroke-width="3.5" stroke-linecap="round"/>
  <text x="52" y="89">run as</text><text x="52" y="103">owner</text></g>
  <g class="extra e4"><rect x="128" y="66" width="112" height="52" rx="5" fill="#252631"/>
  <text x="140" y="91" style="fill:{YES}">#a9f3…</text>
  <text x="140" y="107" style="fill:#8c92ae">passwords hashed</text></g>''',
         'The extras', 'Admins and the system itself may do anything. Locked files can’t be changed until they’re unlocked.',
         'Run-as-owner lets <code>password</code> update the accounts file for you, and passwords are only ever kept salted and hashed.'),
]

CSS = '''
/* The five-step security slide. */
@media screen and (prefers-reduced-motion:no-preference) {
  .history.active [aria-current="step"] .who-arrow { animation:travel 1s linear infinite }
  .history.active [aria-current="step"] .blk { animation:blk 4.5s infinite }
  .history.active [aria-current="step"] .blk.b2 { animation-delay:1.5s }
  .history.active [aria-current="step"] .blk.b3 { animation-delay:3s }
  .history.active [aria-current="step"] .letter-scan { animation:letter-scan 4s steps(5) infinite }
  .history.active [aria-current="step"] .walk { animation:walk 4s infinite }
  .history.active [aria-current="step"] .walk.w2 { animation-delay:.6s }
  .history.active [aria-current="step"] .walk.w3 { animation-delay:1.2s }
  .history.active [aria-current="step"] .extra { animation:extra 4s infinite }
  .history.active [aria-current="step"] .extra.e2 { animation-delay:1s }
  .history.active [aria-current="step"] .extra.e3 { animation-delay:2s }
  .history.active [aria-current="step"] .extra.e4 { animation-delay:3s }
}
@keyframes blk { 0%,30%,100% { opacity:.55 } 5%,25% { opacity:1 } }
@keyframes letter-scan { to { transform:translateY(95px) } }
@keyframes walk { 0% { opacity:0 } 10%,85% { opacity:1 } 100% { opacity:0 } }
@keyframes extra { 0%,30%,100% { opacity:.6 } 5%,25% { opacity:1 } }
'''

TOP = ('<div class="top"><span class="brand"><img src="../docs/designs/01-badge.svg" alt="">GS/OS 64</span>'
       '<span>Security<svg class="retro-buddy" aria-hidden="true"><use href="#sprite-colonel"></use></svg></span></div>')


def security_section(first):
    return (f'<section class="slide history five" data-first="{first}" aria-label="Slide {first}">\n' + TOP
            + '\n<main><div class="kicker">Users &amp; permissions</div><h2>Who may do what, and how the kernel decides</h2>\n<div class="columns">\n'
            + ''.join(SECURITY)
            + f'</div></main><div class="foot"><span>Security · how it works</span><span>{first}</span></div></section>')


def main(p):
    s = open(p).read()
    # the old access slide goes
    m = next(m for m in sections(s) if label_of(m) == 'Slide 30')
    assert 'Files belong to people' in m.group(0)
    s = s[:m.start()] + s[m.end():].lstrip('\n')
    # CLI and demo move on by four, on-disk by five (highest first)
    for old, new in ((32, 36), (31, 35), (29, 34)):
        m = next(m for m in sections(s) if label_of(m) == f'Slide {old}')
        s = s[:m.start()] + renumber(m.group(0), new) + s[m.end():]
    # the security steps go before the on-disk slide
    m = next(m for m in sections(s) if label_of(m) == 'Slide 34')
    s = s[:m.start()] + security_section(29) + '\n' + s[m.start():]
    if 'The five-step security slide' not in s:
        i = s.index('\n', s.index('@keyframes lock-shackle')) + 1
        s = s[:i] + CSS.lstrip('\n') + s[i:]
    open(p, 'w').write(s)
    print('ok:', ', '.join(label_of(m) for m in sections(s)))


if __name__ == '__main__':
    main(sys.argv[1])
