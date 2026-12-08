"""Episode 1: the GSFS slide becomes a five-step slide that shows off what
makes the filesystem special, true to this episode's code (929dbec). Also
the Bazyar Codes card, now about GSSquared. Edits slides.html in place.

    python3 gsfs_review.py path/to/slides.html
"""
import re, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from slide_steps import card
from deck_review import sections, label_of, renumber

PILL = '<rect x="{x}" y="{y}" width="30" height="13" rx="3" fill="{c}"/><text x="{tx}" y="{ty}" style="text-anchor:middle;fill:#101016">{t}</text>'


def pill(x, y, t, c):
    return PILL.format(x=x, y=y, c=c, t=t, tx=x + 15, ty=y + 10)


GSFS = [
    card('The path /Hard Disk/Users/nibble/My Notes, and two different files called My Notes and my notes', '''  <rect x="8" y="12" width="234" height="24" rx="4" fill="#252631"/>
  <rect class="vol-glow" x="12" y="15" width="70" height="18" rx="3" fill="#80b6c7" fill-opacity=".22"/>
  <text x="14" y="28"><tspan style="fill:#80b6c7">/Hard Disk</tspan>/Users/nibble/My Notes</text>
  <path d="M48 52h28l10 10v40H48z" fill="#f4dfbf"/><path d="M76 52v10h10" fill="#d9c39a"/>
  <path d="M164 52h28l10 10v40h-38z" fill="#f4dfbf"/><path d="M192 52v10h10" fill="#d9c39a"/>
  <text x="67" y="118" style="text-anchor:middle">My Notes</text><text x="183" y="118" style="text-anchor:middle">my notes</text>
  <text x="125" y="84" style="text-anchor:middle;fill:#eed276;font-size:20px">≠</text>''',
         'Names', 'The disk’s name is the root of every path, as in ProDOS.',
         'Names can be long, have spaces and care about capitals: My Notes and my notes are two files.'),
    card('A catalogue where each file carries a type: TXT, SYS, BIN and APP', '''  <rect x="14" y="8" width="222" height="110" rx="5" fill="#252631" stroke="#8c92ae" stroke-width="1.5"/>
  <text x="26" y="25" style="fill:#8c92ae">Name</text><text x="178" y="25" style="fill:#8c92ae">Type</text>
  <path d="M22 31h206" stroke="#383642" stroke-width="2"/>
  <rect class="type-row d1" x="18" y="35" width="214" height="19" rx="3" fill="#eed276" fill-opacity="0"/>
  <rect class="type-row d2" x="18" y="55" width="214" height="19" rx="3" fill="#eed276" fill-opacity="0"/>
  <rect class="type-row d3" x="18" y="75" width="214" height="19" rx="3" fill="#eed276" fill-opacity="0"/>
  <rect class="type-row d4" x="18" y="95" width="214" height="19" rx="3" fill="#eed276" fill-opacity="0"/>
  <text x="26" y="48">Read Me</text>''' + pill(176, 38, 'TXT', '#91cf80') + '''
  <text x="26" y="68">kernel</text>''' + pill(176, 58, 'SYS', '#efab79') + '''
  <text x="26" y="88">shell</text>''' + pill(176, 78, 'BIN', '#80b6c7') + '''
  <text x="26" y="108">Note Pad</text>''' + pill(176, 98, 'APP', '#eed276'),
         'Types, not extensions', 'Like ProDOS, every file carries a type code, so names need no .txt or .exe.',
         'SYS is the system itself: the loader won’t start a kernel that isn’t SYS. BIN is a program. TXT is text.'),
    card('The Note Pad APP package opens to show a hidden package.info and the program inside', '''  <path d="M14 34h34l8 8h46v58H14z" fill="#f5821f"/><path d="M14 46h88v54H14z" fill="#fdb827"/>
  <text x="58" y="78" style="text-anchor:middle;fill:#101016">Note Pad</text>''' + pill(43, 84, 'APP', '#101016').replace('fill:#101016">APP', 'fill:#eed276">APP') + '''
  <path class="pkg-arrow" d="M106 68h12" stroke="#eed276" stroke-width="3" stroke-dasharray="4 4"/><path d="M116 62l7 6-7 6" fill="none" stroke="#eed276" stroke-width="3"/>
  <rect x="128" y="14" width="116" height="98" rx="5" fill="#252631" stroke="#8c92ae" stroke-width="1.5"/>
  <text x="135" y="33" style="fill:#8c92ae">package.info</text><text x="135" y="46" style="fill:#596775">hidden</text>
  <text x="135" y="62" style="fill:#e7e5df">binary: note pad</text>
  <path d="M135 70h102" stroke="#383642" stroke-width="2"/>
  <text x="135" y="90">note pad</text>''' + pill(208, 80, 'BIN', '#80b6c7'),
         'Apps are packages', 'An APP is a folder that behaves like one program.',
         'A hidden package.info names the program inside. Type its name to run it; delete the folder and it’s gone, every piece.'),
    card('One file with two forks: its contents in the data fork, its icon, menu and sound in the resource fork', '''  <g class="fork-left"><rect x="22" y="14" width="98" height="96" rx="5" fill="#f4dfbf"/>
  <rect x="32" y="26" width="78" height="44" fill="#584370"/><path d="M32 50h78v20H32z" fill="#cb7677"/><circle cx="84" cy="52" r="9" fill="#f2c377"/>
  <path d="M32 80h70M32 90h56M32 100h64" stroke="#a69b75" stroke-width="3"/>
  <text x="71" y="122" style="text-anchor:middle;fill:#e7e5df">data fork</text></g>
  <g class="fork-right"><rect x="130" y="14" width="98" height="96" rx="5" fill="#383642" stroke="#8c92ae" stroke-width="1.5"/>
  <rect x="142" y="26" width="26" height="26" rx="4" fill="#80b6c7"/><path d="M148 44l6-8 5 5 4-4 4 7z" fill="#252631"/>
  <rect x="176" y="26" width="42" height="9" fill="#e3dece"/><rect x="176" y="38" width="42" height="18" fill="#d4cfc0"/>
  <text x="180" y="33" style="fill:#252631;font-size:8px">File</text>
  <text x="148" y="90" style="fill:#91cf80;font-size:22px">♪</text><text x="176" y="86" style="fill:#e7e5df">icon</text><text x="176" y="100" style="fill:#e7e5df">menus</text>
  <text x="179" y="122" style="text-anchor:middle;fill:#e7e5df">resource fork</text></g>''',
         'Two forks', 'Like GS/OS, one file can hold two parts.',
         'The data fork is what’s in it. The resource fork holds the extras, such as its icon, menus and sounds.'),
 card('Left, scattered pieces of a file gathered into one run. Right, a new copy written beside the old one, then swapped in when whole', '''  <text x="14" y="18" style="fill:#80b6c7">self-defragging</text>
  <g><rect x="14" y="26" width="13" height="13" fill="#eed276"/><rect x="29" y="26" width="13" height="13" fill="#383642"/><rect x="44" y="26" width="13" height="13" fill="#eed276"/>
  <rect x="59" y="26" width="13" height="13" fill="#383642"/><rect x="74" y="26" width="13" height="13" fill="#383642"/><rect x="89" y="26" width="13" height="13" fill="#eed276"/></g>
  <path class="defrag-arrow" d="M57 46v22m-6-6 6 7 6-7" fill="none" stroke="#91cf80" stroke-width="3"/>
  <g class="defrag-run"><rect x="14" y="76" width="13" height="13" fill="#eed276"/><rect x="29" y="76" width="13" height="13" fill="#eed276"/><rect x="44" y="76" width="13" height="13" fill="#eed276"/></g>
  <rect x="59" y="76" width="13" height="13" fill="#383642"/><rect x="74" y="76" width="13" height="13" fill="#383642"/><rect x="89" y="76" width="13" height="13" fill="#383642"/>
  <text x="14" y="110" style="fill:#8c92ae">Tidy, when idle</text>
  <path d="M120 14v100" stroke="#383642" stroke-width="2"/>
  <text x="132" y="18" style="fill:#80b6c7">safe saving</text>
  <rect x="132" y="28" width="104" height="26" rx="4" fill="#252631" stroke="#8c92ae" stroke-width="1.5"/><text x="140" y="45">My Notes</text><text x="228" y="45" style="text-anchor:end;fill:#91cf80">old</text>
  <rect x="132" y="62" width="104" height="26" rx="4" fill="#252631" stroke="#eed276" stroke-width="1.5" stroke-dasharray="4 3"/>
  <text x="140" y="79">new copy</text><rect x="140" y="83" width="88" height="3" fill="#2c2c38"/>
  <rect class="save-bar" x="140" y="83" width="88" height="3" fill="#eed276"/>
  <text x="132" y="110" style="fill:#8c92ae">swap when whole</text>''',
         'Looks after itself', 'It defragments itself: files are placed in one piece, and Tidy mends split ones when it’s idle.',
         'Safe saving (new since this build): the new copy is written beside the old, then swapped in whole.'),
    card('A file’s entry shows its owner, its group and three blocks of C R U D X access, with a padlock', '''  <rect x="10" y="10" width="186" height="104" rx="5" fill="#252631" stroke="#8c92ae" stroke-width="1.5"/>
  <text x="20" y="28" style="fill:#e7e5df">My Notes</text><text x="132" y="28" style="fill:#91cf80">TXT</text>
  <text x="20" y="46" style="fill:#8c92ae">owner</text><text x="70" y="46" style="fill:#eed276">nibble</text>
  <text x="20" y="62" style="fill:#8c92ae">group</text><text x="70" y="62" style="fill:#eed276">users</text>
  <text x="20" y="84" style="fill:#91cf80">CRUD-</text><text x="76" y="84" style="fill:#8c92ae">-<tspan style="fill:#91cf80">R</tspan>---</text><text x="132" y="84" style="fill:#8c92ae">-<tspan style="fill:#91cf80">R</tspan>---</text>
  <text x="20" y="102" style="fill:#596775">owner</text><text x="76" y="102" style="fill:#596775">group</text><text x="132" y="102" style="fill:#596775">everyone</text>
  <g class="lock-shackle"><path d="M210 62v-12a12 12 0 0 1 24 0v12" fill="none" stroke="#c9ccd4" stroke-width="5"/></g>
  <rect x="204" y="60" width="36" height="30" rx="5" fill="#eed276"/><circle cx="222" cy="73" r="4" fill="#252631"/><path d="M222 75v7" stroke="#252631" stroke-width="3"/>''',
         'Security from the start', 'Every file and folder has an owner, a group and its own access, kept in its entry.',
         'The kernel checks it on every request. Commands come locked, ProDOS-style, so nobody changes one by accident.'),
]

CSS = '''
/* The five-step GSFS slide. */
.history.five .columns { grid-template-columns:repeat(5,minmax(0,1fr)); gap:1vw }
.history.five .card p { font-size:clamp(12px,1.02vw,18px) }
@media screen and (prefers-reduced-motion:no-preference) {
  .history.active [aria-current="step"] .vol-glow { animation:blink 1.2s steps(1) infinite }
  .history.active [aria-current="step"] .type-row { animation:type-row 3.2s infinite }
  .history.active [aria-current="step"] .type-row.d2 { animation-delay:.8s }
  .history.active [aria-current="step"] .type-row.d3 { animation-delay:1.6s }
  .history.active [aria-current="step"] .type-row.d4 { animation-delay:2.4s }
  .history.active [aria-current="step"] .pkg-arrow { animation:travel 1s linear infinite }
  .history.active [aria-current="step"] .fork-left { animation:fork-left 2.4s ease-in-out infinite alternate }
  .history.active [aria-current="step"] .fork-right { animation:fork-right 2.4s ease-in-out infinite alternate }
  .history.active [aria-current="step"] .save-bar { transform-box:fill-box; transform-origin:left center; animation:save-bar 2.6s ease-out infinite }
  .history.active [aria-current="step"] .defrag-run { animation:defrag-run 2.6s ease-in-out infinite }
  .history.active [aria-current="step"] .defrag-arrow { animation:blink 1.3s steps(1) infinite }
  .history.active [aria-current="step"] .lock-shackle { animation:lock-shackle 1.6s ease-in-out infinite alternate }
}
@keyframes type-row { 0%,25%,100% { fill-opacity:0 } 5%,20% { fill-opacity:.2 } }
@keyframes fork-left { from { transform:translateX(4px) } to { transform:translateX(-4px) } }
@keyframes fork-right { from { transform:translateX(-4px) } to { transform:translateX(4px) } }
@keyframes save-bar { from { transform:scaleX(0) } 80%,to { transform:scaleX(1) } }
@keyframes defrag-run { 0%,40% { opacity:.25 } 60%,100% { opacity:1 } }
@keyframes lock-shackle { from { transform:translateY(-6px) } to { transform:translateY(0) } }
'''

TOP = ('<div class="top"><span class="brand"><img src="../docs/designs/01-badge.svg" alt="">GS/OS 64</span>'
       '<span>Filesystem<svg class="retro-buddy" aria-hidden="true"><use href="#sprite-disk"></use></svg></span></div>')


def gsfs_section(first):
    return (f'<section class="slide history five" data-first="{first}" aria-label="Slide {first}">\n' + TOP
            + '\n<main><div class="kicker">Meet GSFS</div><h2>A filesystem with a history, built for today</h2>\n<div class="columns">\n'
            + ''.join(GSFS)
            + f'</div></main><div class="foot"><span>GSFS · what makes it special</span><span>{first}</span></div></section>')


def main(p):
    s = open(p).read()
    # renumber what follows first, highest first: 25 to 28 become 29 to 32
    for old in range(28, 24, -1):
        m = next(m for m in sections(s) if label_of(m) == f'Slide {old}')
        s = s[:m.start()] + renumber(m.group(0), old + 4) + s[m.end():]
    m = next(m for m in sections(s) if label_of(m) == 'Slide 24')
    s = s[:m.start()] + gsfs_section(24) + s[m.end():]
    if 'The five-step GSFS slide' not in s:
        i = s.index('\n', s.index('@keyframes start-dot')) + 1
        s = s[:i] + CSS.lstrip('\n') + s[i:]
    # Bazyar Codes: GSSquared, not an arcade maze
    s = s.replace('<img src="bazyar-codes.svg" alt="A joystick beside a glowing arcade maze"><h3>Bazyar Codes</h3><p>Porting arcade games to the Apple IIGS</p>',
                  '<img src="bazyar-codes.svg" alt="An emulator window showing an Apple IIgs desktop, beside a gamepad"><h3>Bazyar Codes</h3><p>Making GS², an Apple II and IIgs emulator</p>')
    open(p, 'w').write(s)
    print('ok:', ', '.join(label_of(m) for m in sections(s)))


if __name__ == '__main__':
    main(sys.argv[1])
