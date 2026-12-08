"""Episode 1, slide 20: how the pieces fit together, as a guided tour. The
picture builds up a part at a time: the current part lights, the parts still
to come wait dimmed, and a numbered caption says what each one does. True to
this episode's code. Edits slides.html in place.

    python3 arch_tour.py path/to/slides.html
"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from deck_review import sections, label_of


def box(part, cls, x, y, w, h, title, sub):
    return (f'<g data-part="{part}"><rect class="{cls}" x="{x}" y="{y}" width="{w}" height="{h}" rx="6"/>'
            f'<text class="title" x="{x + 15}" y="{y + 25}">{title}</text><text class="sub" x="{x + 15}" y="{y + 46}">{sub}</text></g>')


def wire(part, d, back=False):
    return f'<path data-part="{part}" class="route{" back" if back else ""}" d="{d}"/>'


DIAGRAM = ('''<svg class="diagram tour" viewBox="0 0 1100 420" role="img" aria-labelledby="tour-title tour-desc" xmlns="http://www.w3.org/2000/svg">
<title id="tour-title">How the pieces of GS/OS 64 fit together</title>
<desc id="tour-desc">Programs run in user space and call libgs, which makes system calls into the kernel. The kernel's dispatcher hands each call to the process and scheduler code, the memory manager, files and access, or GSFS and the drivers. Under it all, QEMU provides the ARM processor and timer, memory, a virtual disk and a serial line.</desc>
<g data-part="user"><rect class="zone" x="8" y="8" width="1084" height="118" rx="8"/><text class="area" x="22" y="30">USER SPACE · EACH PROGRAM IN ITS OWN PROTECTED MEMORY</text></g>
<g data-part="kernelzone"><rect class="zone" x="8" y="142" width="1084" height="166" rx="8"/><text class="area" x="22" y="164">KERNEL · FULL PRIVILEGES</text></g>
<g data-part="qemu"><rect class="zone" x="8" y="324" width="1084" height="88" rx="8"/><text class="area" x="572" y="382">QEMU · PRETEND HARDWARE</text></g>
''' + box('user', 'nodebox', 30, 46, 250, 60, 'System programs', 'init · login · shell')
    + box('user', 'nodebox', 300, 46, 250, 60, 'Commands &amp; apps', 'type · cat · tasks')
    + box('libgs', 'nodebox', 800, 46, 270, 60, 'libgs', 'the C library programs use')
    + wire('libgs', 'M550 76H800')
    + wire('dispatch', 'M935 106V198H730')
    + '<text data-part="dispatch" class="wirelabel" x="945" y="160">svc #0</text>'
    + box('dispatch', 'kernelbox', 400, 172, 330, 52, 'System-call dispatcher', 'hands each call to the right part')
    + wire('dispatch', 'M565 224V236M155 236H955')
    + wire('process', 'M155 236V248')
    + wire('memory', 'M425 236V248')
    + wire('files', 'M695 236V248')
    + wire('gsfs', 'M955 236V248')
    + box('process', 'kernelbox', 30, 248, 250, 52, 'Process &amp; scheduler', 'tasks · taking turns')
    + box('memory', 'kernelbox', 300, 248, 250, 52, 'Memory manager', 'pages · protected memory')
    + box('files', 'kernelbox', 570, 248, 250, 52, 'Files &amp; access', 'open files · permissions')
    + box('gsfs', 'kernelbox', 840, 248, 230, 52, 'GSFS &amp; drivers', 'virtio-blk · PL011 serial')
    + wire('hw', 'M155 300V352')
    + wire('hw', 'M425 300V352')
    + wire('hw', 'M955 300V352')
    + box('hw', 'hardwarebox', 30, 352, 250, 50, 'ARM CPU &amp; timer', 'runs the code · ticks')
    + box('hw', 'hardwarebox', 300, 352, 250, 50, 'Memory', 'the computer’s RAM')
    + box('hw', 'hardwarebox', 840, 352, 230, 50, 'Virtual disk &amp; serial', 'disk image · terminal')
    + '</svg>')

CAPTION = ('<div class="journey-caption tour-caption" aria-live="polite"><span class="journey-step">1</span>'
           '<p>Every program runs in user space, each in its own protected memory. If one crashes, nothing else is hurt.</p></div>')

TOUR_JS = '''
// Slide 20: a guided tour of the layers, a part at a time.
(function () {
  const svg = document.querySelector('.diagram.tour');
  if (!svg) return;
  const slide = svg.closest('.slide');
  const cap = slide.querySelector('.tour-caption p');
  const num = slide.querySelector('.tour-caption .journey-step');
  const stops = [
    [['user'], 'Every program runs in user space, each in its own protected memory: init, login, the shell, and commands like <code>type</code>. If one crashes, nothing else is hurt.'],
    [['libgs'], 'Programs never touch the hardware. They call libgs, the C library, which turns each request into a system call.'],
    [['kernelzone', 'dispatch'], '<code>svc #0</code> hands over to the kernel, which runs with full privileges. Its dispatcher reads the call’s number and passes the job on.'],
    [['process'], 'Process and scheduler: starts programs, and shares the processor between them, switching on every tick of the timer.'],
    [['memory'], 'The memory manager hands out memory a page at a time, and gives each program its own address space, so one can’t touch another’s.'],
    [['files'], 'Files and access: opens files on a program’s behalf, and checks who may do what.'],
    [['gsfs'], 'GSFS knows how the disk is laid out. The drivers talk to the virtual disk and the serial line.'],
    [['qemu', 'hw'], 'And under it all, QEMU plays the hardware: an ARM processor with its timer, memory, a virtual disk and a serial terminal.'],
  ];
  const STAY = 4.2, END = 4;
  const total = stops.length * STAY + END;
  const all = [...svg.querySelectorAll('[data-part]')];
  let started = null, shown = -1;
  function frame(now) {
    if (!slide.classList.contains('active')) { started = null; shown = -1; requestAnimationFrame(frame); return; }
    if (started === null) started = now;
    const s = ((now - started) / 1000) % total;
    const k = Math.min(stops.length - 1, Math.floor(s / STAY));
    const done = s >= stops.length * STAY;                 // the whole picture, for a moment
    const seen = new Set(), lit = new Set(stops[k][0]);
    for (let i = 0; i <= k; i++) stops[i][0].forEach(p => seen.add(p));
    all.forEach(el => {
      const p = el.dataset.part;
      el.classList.toggle('lit', !done && lit.has(p));
      el.classList.toggle('waiting', !done && !seen.has(p));
    });
    if (k !== shown) { shown = k; cap.innerHTML = stops[k][1]; num.textContent = k + 1;
      cap.parentElement.classList.remove('fresh'); void cap.offsetWidth; cap.parentElement.classList.add('fresh'); }
    requestAnimationFrame(frame);
  }
  if (!matchMedia('(prefers-reduced-motion: reduce)').matches) requestAnimationFrame(frame);
})();
'''

CSS = '''
/* Slide 20: the guided tour of the layers. */
.diagram.tour { max-height:55vh; margin-top:1vh }
.diagram.tour [data-part] { transition:opacity .45s }
.diagram.tour .waiting { opacity:.18 }
.diagram.tour [data-part] rect { transition:stroke .3s, stroke-width .3s, filter .3s }
.diagram.tour .lit rect:not(.zone) { stroke:#eed276; stroke-width:3.5; filter:drop-shadow(0 0 8px #eed27688) }
.diagram.tour .lit .zone { stroke:#eed276aa }
.diagram.tour path.route.lit { stroke:#eed276; stroke-dasharray:none }
'''

SECTION = ('<section class="slide" aria-label="Slide 20"><div class="top"><span class="brand"><img src="../docs/designs/01-badge.svg" alt="">GS/OS 64</span>'
           '<span>Architecture<svg class="retro-buddy" aria-hidden="true"><use href="#sprite-colonel"></use></svg></span></div>'
           '<main style="justify-content:flex-start;padding-top:2vh"><div class="kicker">The big picture</div>'
           '<h2 style="font-size:clamp(27px,2.8vw,46px)">How the pieces fit together</h2>'
           + DIAGRAM + CAPTION +
           '</main><div class="foot"><span>System architecture</span><span>20</span></div></section>')


def main(p):
    s = open(p).read()
    m = next(m for m in sections(s) if label_of(m) == 'Slide 20')
    assert 'How the pieces fit together' in m.group(0)
    s = s[:m.start()] + SECTION + s[m.end():]
    if 'the guided tour of the layers' not in s:
        i = s.index('\n', s.index('.journey-caption.fresh p')) + 1
        s = s[:i] + CSS.lstrip('\n') + s[i:]
    if 'Slide 20: a guided tour of the layers' not in s:
        i = s.rindex('</script>')
        s = s[:i] + TOUR_JS + s[i:]
    open(p, 'w').write(s)
    print('ok')


if __name__ == '__main__':
    main(sys.argv[1])
