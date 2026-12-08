"""Episode 1, slide 23: what happens when I type `type`. One request travels
down from the shell to the disk image and comes back up as data to the
terminal; each stage lights as it's reached, with a caption saying what's
happening. True to this episode's code. Edits slides.html in place.

    python3 file_request.py path/to/slides.html
"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from deck_review import sections, label_of

# id, box class, x, y, w, h, title, sub
BOXES = [
    ('shell', 'nodebox', 30, 50, 200, 64, '1 · Shell', 'starts type'),
    ('type', 'nodebox', 260, 50, 200, 64, '2 · type', 'gs_open · gs_read'),
    ('libgs', 'nodebox', 490, 50, 200, 64, '3 · libgs', 'system call: svc #0'),
    ('term', 'nodebox', 880, 50, 200, 64, '8 · Terminal', 'the text appears'),
    ('kernel', 'kernelbox', 720, 200, 200, 64, '4 · Kernel', 'checks access'),
    ('gsfs', 'kernelbox', 490, 200, 200, 64, '5 · GSFS', 'entry · block runs'),
    ('driver', 'kernelbox', 260, 200, 200, 64, '6 · Disk driver', 'virtio-blk'),
    ('disk', 'hardwarebox', 260, 330, 200, 56, '7 · Disk image', 'hard-disk.img'),
]

DIAGRAM = '''<svg class="diagram journey" viewBox="0 0 1100 400" role="img" aria-labelledby="journey-title journey-desc" xmlns="http://www.w3.org/2000/svg">
<title id="journey-title">Reading a file, step by step</title>
<desc id="journey-desc">The shell starts type. type calls gs_open and gs_read; libgs makes system calls into the kernel. The kernel checks the path and access, GSFS finds the file's blocks, and the disk driver reads them from the disk image. The data comes back up the same way to type, which writes it to the terminal.</desc>
<rect class="zone" x="8" y="10" width="1084" height="130" rx="8"/><text class="area" x="22" y="32">USER SPACE</text>
<rect class="zone" x="8" y="160" width="1084" height="130" rx="8"/><text class="area" x="22" y="182">KERNEL</text>
<rect class="zone" x="8" y="310" width="1084" height="84" rx="8"/><text class="area" x="22" y="332">QEMU</text>
<path class="route" d="M230 82H260M460 82H490M690 82H705V232H720M720 232H690M490 232H460M434 264V330"/>
<path class="route back" d="M434 50V30H1054V50"/>
<text class="wirelabel" x="714" y="160">svc #0</text>
{boxes}
<g class="token" transform="translate(204 82)"><circle r="13" class="token-dot"/><path class="token-env" d="M-8-5h16v10h-16z M-8-5l8 6 8-6" fill="none" stroke="#101016" stroke-width="2"/>
<path class="token-page" d="M-6-8h8l4 4v12h-12z M-3-1h6M-3 3h6" fill="none" stroke="#101016" stroke-width="2"/></g>
</svg>'''

CAPTION = '''<div class="journey-caption" aria-live="polite"><span class="journey-step">1</span><p>I type <code>type "Read Me"</code>. The shell finds <code>type</code> in System/Commands and starts it as a new program.</p></div>'''

STEPS_JS = '''
// Slide 23: one request down to the disk and the data back up, a stage at a time.
(function () {
  const svg = document.querySelector('.diagram.journey');
  if (!svg) return;
  const slide = svg.closest('.slide');
  const token = svg.querySelector('.token');
  const cap = slide.querySelector('.journey-caption p');
  const num = slide.querySelector('.journey-step');
  const box = id => svg.querySelector('[data-stage="' + id + '"]');
  // where each stage's token sits, and the corners between them
  const P = { shell:[204,82], type:[434,82], libgs:[664,82], kernel:[894,232], gsfs:[664,232],
              driver:[434,232], disk:[434,358], term:[1054,82] };
  const via = { 'libgs>kernel':[[705,82],[705,232]], 'kernel>libgs':[[705,232],[705,82]], 'type>term':[[434,30],[1054,30]] };
  const T = (n, text) => ({ n, text });
  const legs = [
    ['shell', T(1, 'I type <code>type "Read Me"</code>. The shell finds <code>type</code> in System/Commands and starts it as a new program.'), 'req'],
    ['type', T(2, '<code>type</code> asks to open the file with <code>gs_open</code>, then to read it with <code>gs_read</code>.'), 'req'],
    ['libgs', T(3, 'libgs turns each into a system call: the call’s number goes in a register, and <code>svc #0</code> hands over to the kernel.'), 'req'],
    ['kernel', T(4, 'The kernel walks the path, folder by folder, and checks I’m allowed to read each one, and the file.'), 'req'],
    ['gsfs', T(5, 'GSFS finds the file’s entry and the runs of blocks that hold its data fork.'), 'req'],
    ['driver', T(6, 'The disk driver asks the virtual disk for those blocks.'), 'req'],
    ['disk', T(7, 'QEMU reads them from the disk image, a file on my Mac.'), 'data'],
    ['driver', null, 'data'], ['gsfs', null, 'data'],
    ['kernel', T('↑', 'The data comes back up the same way, and the kernel copies it into <code>type</code>’s own memory.'), 'data'],
    ['libgs', null, 'data'], ['type', null, 'data'],
    ['term', T(8, '<code>type</code> writes it out, and the text appears in the terminal.'), 'data'],
  ];
  const MOVE = 0.75, STAY = 2.4, QUICK = 0.35, END = 3;
  // build a timeline: [start, end, from, to, leg]
  const plan = []; let t = 0;
  for (let i = 0; i < legs.length; i++) {
    const [id, text] = legs[i];
    if (i) { const prev = legs[i - 1][0]; plan.push({ kind:'move', t0:t, t1:t + MOVE, a:prev, b:id, leg:legs[i] }); t += MOVE; }
    const stay = text ? STAY : QUICK;
    plan.push({ kind:'stay', t0:t, t1:t + stay, a:id, leg:legs[i] }); t += stay;
  }
  const total = t + END;
  const pts = (a, b) => [P[a], ...(via[a + '>' + b] || []), P[b]];
  function along(list, f) {
    let len = 0; const seg = [];
    for (let i = 1; i < list.length; i++) { const d = Math.hypot(list[i][0] - list[i-1][0], list[i][1] - list[i-1][1]); seg.push(d); len += d; }
    let want = len * f;
    for (let i = 0; i < seg.length; i++) {
      if (want <= seg[i] || i === seg.length - 1) { const k = seg[i] ? want / seg[i] : 0;
        return [list[i][0] + (list[i+1][0] - list[i][0]) * k, list[i][1] + (list[i+1][1] - list[i][1]) * k]; }
      want -= seg[i];
    }
  }
  let started = null, shown = '';
  function frame(now) {
    if (!slide.classList.contains('active')) { started = null; requestAnimationFrame(frame); return; }
    if (started === null) started = now;
    let s = ((now - started) / 1000) % total;
    const step = plan.find(p => s >= p.t0 && s < p.t1) || plan[plan.length - 1];
    let xy;
    if (step.kind === 'move') { const f = (s - step.t0) / MOVE; xy = along(pts(step.a, step.b), f < .5 ? 2*f*f : 1 - Math.pow(-2*f + 2, 2) / 2); }
    else xy = P[step.a];
    token.setAttribute('transform', 'translate(' + xy[0].toFixed(1) + ' ' + xy[1].toFixed(1) + ')');
    token.classList.toggle('data', step.leg[2] === 'data');
    svg.querySelectorAll('[data-stage]').forEach(b => b.classList.toggle('lit', step.kind === 'stay' && b.dataset.stage === step.a));
    // the caption: the latest one reached
    let text = null; for (const p of plan) { if (p.t0 > s) break; if (p.kind === 'stay' && p.leg[1]) text = p.leg[1]; }
    if (text && text.text !== shown) { shown = text.text; cap.innerHTML = text.text; num.textContent = text.n;
      cap.parentElement.classList.remove('fresh'); void cap.offsetWidth; cap.parentElement.classList.add('fresh'); }
    requestAnimationFrame(frame);
  }
  if (!matchMedia('(prefers-reduced-motion: reduce)').matches) requestAnimationFrame(frame);
})();
'''

CSS = '''
/* Slide 23: the file request journey. */
.diagram.journey { max-height:56vh; margin-top:1vh }
.diagram .route { fill:none; stroke:#3e4258; stroke-width:3; stroke-linecap:round; stroke-linejoin:round; stroke-dasharray:3 9 }
.diagram .route.back { stroke:#3b5248 }
.diagram [data-stage] rect { transition:stroke .25s, stroke-width .25s, filter .25s }
.diagram [data-stage].lit rect { stroke:#eed276; stroke-width:3.5; filter:drop-shadow(0 0 8px #eed27688) }
.diagram .token-dot { fill:#eed276; stroke:#101016; stroke-width:2 }
.diagram .token.data .token-dot { fill:#91cf80 }
.diagram .token .token-page { display:none }
.diagram .token.data .token-page { display:inline }
.diagram .token.data .token-env { display:none }
.journey-caption { display:flex; gap:1.2vw; align-items:center; min-height:9vh; margin-top:1.5vh; padding:1.4vh 1.4vw;
  background:#20202e; border:1px solid #3e4055; border-left:4px solid #eed276; border-radius:6px }
.journey-step { flex:none; width:2.6em; height:2.6em; border-radius:50%; display:grid; place-items:center;
  background:#eed276; color:#101016; font-weight:800; font-size:clamp(14px,1.2vw,22px) }
.journey-caption p { margin:0; font-size:clamp(16px,1.45vw,27px); color:#f1f0ed; line-height:1.35 }
.journey-caption.fresh p { animation:text-in .45s ease both }
'''


def boxes():
    out = []
    for i, c, x, y, w, h, t, sub in BOXES:
        out.append(f'<g data-stage="{i}"><rect class="{c}" x="{x}" y="{y}" width="{w}" height="{h}" rx="6"/>'
                   f'<text class="title" x="{x + 15}" y="{y + 26}">{t}</text><text class="sub" x="{x + 15}" y="{y + 48}">{sub}</text></g>')
    return '\n'.join(out)


SECTION = ('<section class="slide" aria-label="Slide 23"><div class="top"><span class="brand"><img src="../docs/designs/01-badge.svg" alt="">GS/OS 64</span>'
           '<span>A file request<svg class="retro-buddy" aria-hidden="true"><use href="#sprite-file"></use></svg></span></div>'
           '<main style="justify-content:flex-start;padding-top:2vh"><div class="kicker">An example: <code>type "Read Me"</code></div>'
           '<h2 style="font-size:clamp(27px,2.8vw,46px)">How does a file get from the disk to my screen?</h2>'
           + DIAGRAM.replace('{boxes}', boxes()) + CAPTION +
           '</main><div class="foot"><span>Request path</span><span>23</span></div></section>')


def main(p):
    s = open(p).read()
    m = next(m for m in sections(s) if label_of(m) == 'Slide 23')
    assert 'What happens when I type' in m.group(0) or 'from the disk to my screen' in m.group(0)
    s = s[:m.start()] + SECTION + s[m.end():]
    if 'the file request journey' not in s:
        i = s.index('\n', s.index('@keyframes text-in')) + 1
        s = s[:i] + CSS.lstrip('\n') + s[i:]
    if 'Slide 23: one request down to the disk' not in s:
        i = s.rindex('</script>')
        s = s[:i] + STEPS_JS + s[i:]
    open(p, 'w').write(s)
    print('ok')


if __name__ == '__main__':
    main(sys.argv[1])
