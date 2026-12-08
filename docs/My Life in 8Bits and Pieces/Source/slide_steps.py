"""Turns slides 12 (The machine) and 13 (Startup) into step-through slides
like the Apple II history: four illustrated cards, one lit and animated at a
time. Edits slides.html in place.

    python3 slide_steps.py path/to/slides.html
"""
import re, sys

TOP = ('<div class="top"><span class="brand"><img src="../docs/designs/01-badge.svg" alt="">GS/OS 64</span>'
       '<span>{title}<svg class="retro-buddy" aria-hidden="true"><use href="#sprite-{buddy}"></use></svg></span></div>')


def card(label, art, h3, p1, p2):
    return (f'<article class="card">\n<svg class="history-art" viewBox="0 0 250 125" role="img" aria-label="{label}">\n'
            f'{art}\n</svg>\n<h3>{h3}</h3>\n<p>{p1}</p>\n<p>{p2}</p>\n</article>\n')


def section(num, title, buddy, kicker, h2, foot, cards):
    return (f'<section class="slide history" data-first="{num}" aria-label="Slide {num}">\n'
            + TOP.format(title=title, buddy=buddy)
            + f'\n<main><div class="kicker">{kicker}</div><h2>{h2}</h2>\n<div class="columns">\n'
            + ''.join(cards)
            + f'</div></main><div class="foot"><span>{foot}</span><span>{num}</span></div></section>')


BADGE = ('<g transform="translate({x} {y}) scale({s}) translate(-264 -30)">'
         '<path d="M264,34 Q264,30 268,30 H310 A26,26 0 0 0 336,56 V106 Q336,110 332,110 H268 Q264,110 264,106 Z" fill="#3a3a46"/>'
         '<path d="M282 30h28v20h-28z" fill="#9aa0a8"/>'
         '<path d="M270 62h60v7h-60z" fill="#61bb46"/><path d="M270 69h60v7h-60z" fill="#fdb827"/>'
         '<path d="M270 76h60v7h-60z" fill="#f5821f"/><path d="M270 83h60v7h-60z" fill="#e03a3e"/>'
         '<path d="M270 90h60v7h-60z" fill="#963d97"/><path d="M270 97h60v7h-60z" fill="#009ddc"/></g>')

# ------------------------------------------------------------------ slide 12

MACHINE = [
    card('An editor window of C code beside a small window of ARM assembly', '''  <rect x="10" y="12" width="150" height="101" rx="5" fill="#c7bca6"/>
  <rect x="16" y="24" width="138" height="83" fill="#252631"/>
  <path d="M16 14h138v8H16z" fill="#e3dece"/><circle cx="22" cy="18" r="2.2" fill="#e03a3e"/>
  <rect class="code-scan" x="17" y="27" width="136" height="13" fill="#eed276" fill-opacity=".14"/>
  <text x="21" y="37">void kmain(void)</text>
  <text x="21" y="51">{</text>
  <text x="21" y="65" style="fill:#91cf80">  sched_init();</text>
  <text x="21" y="79" style="fill:#91cf80">  timer_init();</text>
  <text x="21" y="93">}</text><rect class="caret" x="29" y="84" width="6" height="11" fill="#eed276"/>
  <rect x="170" y="40" width="70" height="56" rx="4" fill="#383642" stroke="#8c92ae" stroke-width="1.5"/>
  <text x="177" y="58" style="fill:#efab79">svc  #0</text><text x="177" y="72" style="fill:#efab79">eret</text>
  <text x="177" y="86" style="fill:#80b6c7">// ARM</text>''',
         'C and assembly', 'Most of GS/OS 64 is written in C.',
         'A little ARM assembly handles what C can’t: the very first instructions and the switch between tasks.'),
    card('A Mac laptop streams ones and zeros into a file called kernel', '''  <rect x="14" y="30" width="72" height="48" rx="4" fill="#c7bca6"/>
  <rect x="19" y="35" width="62" height="38" fill="#252631"/>
  <text x="24" y="52" style="fill:#91cf80">make</text><text x="24" y="66" style="fill:#e7e5df">clang</text>
  <path d="M6 82h88l-6 8H12z" fill="#a59c91"/>
  <defs><clipPath id="bit-window"><rect x="94" y="44" width="62" height="26"/></clipPath></defs>
  <g clip-path="url(#bit-window)"><g class="bit-stream">
    <text x="64" y="62" style="fill:#eed276">1011 0110 1001 0111</text></g></g>
  <path d="M168 22h46l16 16v70h-62z" fill="#f4dfbf"/><path d="M214 22v16h16" fill="#d9c39a"/>
  <text x="176" y="50" style="fill:#252631">kernel</text>
  <path d="M176 62h44M176 72h38M176 82h44M176 92h30" stroke="#a69b75" stroke-width="3"/>''',
         'ARM64 programs', 'Built on the Mac with a cross-compiler.',
         'It turns the C into 64-bit ARM machine code, ready for the machine in the next box.'),
    card('A dashed box marks an emulated machine: an ARM64 chip, memory, a serial terminal and a disk', '''  <rect class="vm-edge" x="10" y="10" width="230" height="105" rx="8" fill="none" stroke="#80b6c7" stroke-width="2" stroke-dasharray="7 7"/>
  <text x="18" y="26" style="fill:#80b6c7">QEMU</text>
  <path d="M95 34v-6m12 6v-6m12 6v-6m12 6v-6M95 98v6m12-6v6m12-6v6m12-6v6" stroke="#c9ccd4" stroke-width="3"/>
  <rect x="86" y="34" width="56" height="64" rx="6" fill="#3a3a46" stroke="#8c92ae" stroke-width="1.5"/>
  <text x="114" y="70" style="text-anchor:middle;fill:#e7e5df">ARM64</text>
  <circle class="cpu-led" cx="132" cy="44" r="3" fill="#91cf80"/>
  <rect x="24" y="44" width="46" height="16" rx="2" fill="#61bb46"/><path d="M28 60v5m8-5v5m8-5v5m8-5v5m8-5v5" stroke="#c9ccd4" stroke-width="2"/>
  <text x="24" y="84">memory</text>
  <rect x="160" y="36" width="64" height="40" rx="3" fill="#252631" stroke="#8c92ae" stroke-width="1.5"/>
  <path d="M167 47h22M167 56h30" stroke="#91cf80" stroke-width="3"/><rect class="caret" x="167" y="61" width="5" height="8" fill="#91cf80"/>
  <text x="166" y="30" style="fill:#80b6c7">serial</text>
  <rect x="172" y="84" width="40" height="20" rx="3" fill="#596775"/><circle class="disk-led" cx="205" cy="94" r="2.5" fill="#e03a3e"/>''',
         'QEMU', 'QEMU pretends to be a 64-bit ARM computer.',
         'It gives GS/OS 64 a processor, memory, a disk and a serial line to type on, all made of software.'),
    card('A terminal shows GS/OS 64 starting: a rainbow strip, its name and the User prompt', '''  <rect x="14" y="10" width="222" height="104" rx="5" fill="#101016" stroke="#8c92ae" stroke-width="1.5"/>
  <path d="M15 11h220v14H15z" fill="#383642"/><text x="24" y="22" style="fill:#e7e5df">Terminal · QEMU</text>
  <path d="M26 36h96v3H26z" fill="#61bb46"/><path d="M26 39h96v3H26z" fill="#fdb827"/><path d="M26 42h96v3H26z" fill="#f5821f"/>
  <path d="M26 45h96v3H26z" fill="#e03a3e"/><path d="M26 48h96v3H26z" fill="#963d97"/><path d="M26 51h96v3H26z" fill="#009ddc"/>
  <text x="26" y="72" style="fill:#f1f0ed">GS/OS 64</text>
  <text x="26" y="96" style="fill:#eed276">User:</text><rect class="caret" x="66" y="87" width="7" height="11" fill="#e7e5df"/>''',
         'GS/OS 64', 'Then our own boot loader, kernel and filesystem take over.',
         'For now it talks through a text terminal. One day the same code will run on a Raspberry Pi 400.'),
]

# ------------------------------------------------------------------ slide 13

STARTUP = [
    card('The boot loader lifts System/kernel off the drive and into memory', '''  <g fill="#3a3a46" stroke="#8c92ae" stroke-width="1.5"><rect x="128" y="14" width="22" height="18" rx="2"/><rect x="152" y="14" width="22" height="18" rx="2"/>
  <rect x="176" y="14" width="22" height="18" rx="2"/><rect x="200" y="14" width="22" height="18" rx="2"/></g>
  <text x="200" y="45" style="fill:#80b6c7;text-anchor:middle">memory</text>
  <rect class="kernel-slot" x="128" y="14" width="46" height="18" rx="2" fill="#eed276" fill-opacity=".25"/>
  <rect x="16" y="70" width="92" height="40" rx="5" fill="#596775"/><circle class="disk-led" cx="98" cy="80" r="3" fill="#91cf80"/>
  <text x="24" y="104" style="fill:#e7e5df">Hard Disk</text>
  <text x="118" y="100" style="fill:#eed276">System/kernel</text>
  <g class="kernel-file"><path d="M46 52h22l8 8v24H46z" fill="#f4dfbf"/><path d="M68 52v8h8" fill="#d9c39a"/>
  <path d="M51 66h18M51 72h14M51 78h18" stroke="#a69b75" stroke-width="2"/></g>''',
         'Boot loader', 'The first GS/OS 64 code to run.',
         'It mounts the disk, finds System/kernel, loads it into memory and starts it.'),
    card('Colonel Kernel takes charge of memory, the timer, the task queue and the disk', '''  <use href="#sprite-colonel" x="8" y="10" width="86" height="104"/>
  <rect x="112" y="18" width="52" height="40" rx="5" fill="#252631"/>
  <g fill="#61bb46"><rect x="118" y="26" width="10" height="10"/><rect x="131" y="26" width="10" height="10" fill-opacity=".4"/>
  <rect x="144" y="26" width="10" height="10"/><rect x="118" y="39" width="10" height="10" fill-opacity=".4"/><rect x="131" y="39" width="10" height="10"/></g>
  <rect x="174" y="18" width="52" height="40" rx="5" fill="#252631"/>
  <circle cx="200" cy="38" r="14" fill="none" stroke="#efab79" stroke-width="3"/>
  <path class="clock-hand" d="M200 38v-10" stroke="#efab79" stroke-width="3" stroke-linecap="round"/>
  <rect x="112" y="68" width="52" height="40" rx="5" fill="#252631"/>
  <g class="task-queue"><path d="M120 78h36" stroke="#80b6c7" stroke-width="5"/><path d="M120 88h26" stroke="#80b6c7" stroke-width="5" stroke-opacity=".6"/>
  <path d="M120 98h32" stroke="#80b6c7" stroke-width="5" stroke-opacity=".35"/></g>
  <rect x="174" y="68" width="52" height="40" rx="5" fill="#252631"/>
  <rect x="184" y="78" width="32" height="20" rx="3" fill="#596775"/><circle class="disk-led" cx="210" cy="92" r="2.5" fill="#91cf80"/>''',
         'Kernel', 'Colonel Kernel takes charge.',
         'He sets up memory, interrupts, the scheduler and the timer, mounts the disk and starts init.'),
    card('init starts Tidy from System/Startup, then login', '''  <rect x="18" y="12" width="214" height="101" rx="5" fill="#252631" stroke="#8c92ae" stroke-width="1.5"/>
  <path d="M19 13h212v16H19z" fill="#383642"/><text x="27" y="25" style="fill:#e7e5df">init</text>
  <text x="28" y="50" style="fill:#8c92ae">System/Startup</text>
  <text x="44" y="68">tidy</text>
  <text x="28" y="88" style="fill:#8c92ae">System</text>
  <text x="44" y="106" style="fill:#eed276">login</text>
  <circle class="start-dot d1" cx="34" cy="64" r="5" fill="#91cf80"/><circle class="start-dot d2" cx="34" cy="102" r="5" fill="#eed276"/>''',
         'init', 'The first program, like launchd on a Mac.',
         'It starts the background programs in System/Startup, such as Tidy, then login.'),
    card('Login asks for a user and password, welcomes nibble, then shows the Home prompt', '''  <rect x="14" y="10" width="222" height="104" rx="5" fill="#101016" stroke="#8c92ae" stroke-width="1.5"/>
  <path d="M15 11h220v5H15z" fill="#61bb46"/><path d="M15 16h220v4H15z" fill="#009ddc"/>
  <text x="26" y="40">User: <tspan style="fill:#eed276">nibble</tspan></text>
  <text x="26" y="58">Password:</text>
  <text x="26" y="78"><tspan style="fill:#80b6c7">Welcome</tspan>, nibble.</text>
  <text x="26" y="100"><tspan style="fill:#61bb46">Home</tspan> ]</text>
  <rect class="caret" x="72" y="90" width="7" height="12" fill="#e7e5df"/>''',
         'Login', 'Login checks who you are.',
         'Then it starts your shell and the task menu, and you’re at the prompt.'),
]

CSS = '''
/* Step-through slides 12 and 13 (the same build as the history slides). */
@media screen and (prefers-reduced-motion:no-preference) {
  .history.active [aria-current="step"] .caret { animation:blink 1s steps(1) infinite }
  .history.active [aria-current="step"] .code-scan { animation:code-scan 3.2s steps(4) infinite }
  .history.active [aria-current="step"] .bit-stream { animation:bit-stream 1.4s linear infinite }
  .history.active [aria-current="step"] .vm-edge { animation:travel 1.2s linear infinite }
  .history.active [aria-current="step"] .cpu-led, .history.active [aria-current="step"] .disk-led { animation:blink .5s steps(1) infinite }
  .history.active [aria-current="step"] .boot-bar { transform-box:fill-box; transform-origin:left center; animation:boot-bar 2.6s ease-out infinite }
  .history.active [aria-current="step"] .kernel-file { animation:kernel-load 2.4s ease-in-out infinite }
  .history.active [aria-current="step"] .kernel-slot { animation:kernel-slot 2.4s ease-in-out infinite }
  .history.active [aria-current="step"] .clock-hand { transform-box:view-box; transform-origin:200px 38px; animation:tape-turn 2s steps(12) infinite }
  .history.active [aria-current="step"] .task-queue { animation:task-queue 1.6s steps(3) infinite }
  .history.active [aria-current="step"] .start-dot { animation:start-dot 3.2s infinite }
  .history.active [aria-current="step"] .start-dot.d2 { animation-delay:.8s }
  .history.active [aria-current="step"] .start-dot.d3 { animation-delay:1s }
  .history.active [aria-current="step"] .start-dot.d4 { animation-delay:1.5s }
}
@keyframes blink { 50% { opacity:0 } }
@keyframes code-scan { to { transform:translateY(56px) } }
@keyframes bit-stream { to { transform:translateX(40px) } }
@keyframes boot-bar { from { transform:scaleX(0) } 80%,to { transform:scaleX(1) } }
@keyframes kernel-load { 0%,15% { transform:translate(0,0); opacity:1 } 70% { transform:translate(96px,-40px); opacity:1 } 85%,100% { transform:translate(96px,-40px); opacity:0 } }
@keyframes kernel-slot { 0%,60% { fill-opacity:.1 } 75%,100% { fill-opacity:.55 } }
@keyframes task-queue { 33% { transform:translateY(10px) } 66% { transform:translateY(-10px) } }
@keyframes start-dot { 0% { opacity:.15 } 12%,100% { opacity:1 } }
'''

JS_OLD_START = '// Build the four history slides from the same artwork and narration panels.'
JS_NEW = '''// Build step-through slides (the Apple II history, the machine, startup):
// each card gets its own step and slide number, counting on from data-first.
document.querySelectorAll('.slide.history').forEach(historySlide => {
  const historyPanels = Array.from(historySlide.querySelectorAll('.card'));
  const first = Number(historySlide.dataset.first || 3);
  const historySteps = document.createDocumentFragment();
  historyPanels.forEach((_, currentIndex) => {
    const step = historySlide.cloneNode(true);
    const slideNumber = first + currentIndex;
    step.setAttribute('aria-label', 'Slide ' + slideNumber);
    step.querySelector('.foot span:last-child').textContent = String(slideNumber).padStart(2, '0');
    step.querySelectorAll('.card').forEach((panel, index) => {
      if (index === currentIndex) panel.setAttribute('aria-current', 'step');
      panel.classList.toggle('upcoming', index > currentIndex);
    });
    historySteps.append(step);
  });
  historySlide.replaceWith(historySteps);
});'''

if __name__ == '__main__':
    p = sys.argv[1]
    s = open(p).read()
    s12 = section(12, 'The machine', 'chip', 'Built from the ground up', 'From source code to a running computer',
                  'Development environment', MACHINE)
    s13 = section(13, 'Startup', 'disk', 'Boot sequence', 'How does it reach the prompt?', 'Boot sequence', STARTUP)
    for num, new in ((12, s12), (13, s13)):
        m = re.search(r'<section class="slide[^"]*"[^>]*aria-label="Slide %d">.*?</section>' % num, s, re.S)
        assert m, num
        s = s[:m.start()] + new + s[m.end():]
    # CSS after the history animations
    anchor = '@keyframes point-to-folder'
    i = s.index('\n', s.index(anchor)) + 1
    if 'Step-through slides 12 and 13' not in s:
        s = s[:i] + CSS.lstrip('\n') + s[i:]
    # the step builder, for every step-through slide
    a = s.index(JS_OLD_START)
    b = s.index('historySlide.replaceWith(historySteps);', a) + len('historySlide.replaceWith(historySteps);')
    if s[b:b + 4] == '\n});':
        b += 4
    s = s[:a] + JS_NEW + s[b:]
    open(p, 'w').write(s)
    print('ok')
