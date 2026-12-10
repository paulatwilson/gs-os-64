# Draws a controls theme file as a sample Sound panel, for checking a theme
# by eye. Usage: python3 compose.py THEME.svg ACCENT OUT [ACCENT-LIGHT] [combo]
# Writes OUT.svg and OUT.png (needs rsvg-convert and GS/OS fonts installed).
# A rough preview only: Ink is the real drawer.
import re, sys, subprocess
src, accent, out = sys.argv[1], sys.argv[2], sys.argv[3]
light = sys.argv[4] if len(sys.argv) > 4 and sys.argv[4] != 'combo' else accent
t = open(src).read().replace('var(--accent-light)', light).replace('var(--accent)', accent)
root = re.search(r':root\s*\{(.*?)\}', t, re.S)
if root:
    for n, v in re.findall(r'--([a-z-]+):\s*([^;]+);', root.group(1)):
        t = t.replace('var(--%s)' % n, v.strip())
pieces = {}
for m in re.finditer(r'<svg data-piece="([^"]+)"((?: data-state="([^"]+)")?)([^>]*)>(.*?)</svg>', t, re.S):
    name, state, attrs, body = m.group(1), m.group(3) or '', m.group(4), m.group(5)
    pieces[(name, state)] = body
texts = {m.group(1) + (':' + m.group(2) if m.group(2) else ''): m.group(0) for m in re.finditer(r'<text data-piece="([^"]+)"(?: data-state="([^"]+)")?[^>]*>[^<]*</text>', t)}
def style(name):
    s = texts.get(name) or (texts.get('button-label') if name=='default-label' else None) or texts.get('label')
    ff = re.search(r'font-family="([^"]+)"', s).group(1); fs = re.search(r'font-size="([^"]+)"', s).group(1)
    fill = re.search(r'fill="([^"]+)"', s).group(1)
    ls = re.search(r'letter-spacing="([^"]+)"', s); tt = 'text-transform="uppercase"' in s
    return f'font-family="\'{ff}\'" font-size="{fs}" fill="{fill}"' + (f' letter-spacing="{ls.group(1)}"' if ls else '') + (' style="text-transform:uppercase"' if tt else '')
def hide(b):
    return b.replace('<circle data-pivot', '<circle visibility="hidden" data-pivot')
def W(name):
    m = re.search(r'<svg data-piece="%s"[^>]*? width="([0-9.]+)"' % name, t); return float(m.group(1))
def H(name):
    m = re.search(r'<svg data-piece="%s"[^>]*? height="([0-9.]+)"' % name, t); return float(m.group(1))
def put(name, x, y, state=''):
    return f'<g transform="translate({x} {y})">{pieces[(name, state)]}</g>'
def words(name, x, y, s, anchor='start'):
    return f'<text x="{x}" y="{y}" {style(name)} text-anchor="{anchor}">{s}</text>'
def frame(name, x, y, w, h, state=''):
    m = re.search(r'<svg data-piece="%s"%s([^>]*?)(?:/>|>(.*?)</svg>)' % (name, (' data-state="%s"' % state) if state else ''), t, re.S)
    attrs, body = m.group(1), m.group(2) or ''
    pw = float(re.search(r' width="([0-9.]+)"', attrs).group(1)); ph = float(re.search(r' height="([0-9.]+)"', attrs).group(1))
    e = re.search(r'data-edges="([0-9.]+) [0-9.]+ ([0-9.]+) [0-9.]+"', attrs)
    L, R = (float(e.group(1)), float(e.group(2))) if e else (0, 0)
    def cut(sx, sw, dx, dw):
        return f'<svg x="{dx}" y="{y}" width="{dw}" height="{h}" viewBox="{sx} 0 {sw} {ph}" preserveAspectRatio="none" overflow="hidden">{body}</svg>'
    return cut(0, L, x, L) + cut(L, pw - L - R, x + L, w - L - R) + cut(pw - R, R, x + w - R, R)
bg = re.search(r'<rect width="[0-9]+" height="[0-9]+" fill="([^"]+)"', t).group(1)
p = []
p.append(f'<rect width="680" height="400" fill="{bg}"/>')
p.append(words('label', 30, 40, 'Output')); p.append(frame('popup', 30, 50, 200, H('popup'))); p.append(words('label', 42, 71, 'Internal speaker'))
p.append(words('label', 360, 40, 'Alert name'))
if '"combo"' in t and 'combo' in sys.argv[5:]:
    p.append(frame('combo', 360, 50, 200, H('combo'))); p.append(words('field-text', 372, 73, 'Chi'))
else:
    p.append(put('field', 360, 50)); p.append(words('field-text', 362, 71, 'Chime'))
p.append(words('label', 30, 130, 'Quality'))
rw=W('radio')
if '"radio-selector"' in t:
    m = re.search(r'<svg data-piece="radio-selector"[^>]*data-turn="([-0-9.]+) ([-0-9.]+)"[^>]*>(.*?)</svg>', t, re.S)
    a0, body = float(m.group(1)), m.group(3)
    pv = re.search(r'<circle data-pivot="" cx="([0-9.]+)" cy="([0-9.]+)"', body)
    p.append(words('label', 30, 154, 'Standard')); p.append(words('label', 158, 154, 'High'))
    p.append(f'<g transform="translate(100 128) rotate({a0} {pv.group(1)} {pv.group(2)})">{hide(body)}</g>')
elif '"radio-set"' in t:
    p.append(frame('radio-set', 30, 136, 240, 36)); p.append(frame('radio-mark', 34, 140, 114, 28))
    p.append(words('label', 97, 159, 'Standard', 'middle')); p.append(words('label', 211, 159, 'High', 'middle'))
else:
    p.append(put('radio', 30, 148-H('radio')/2)); p.append(put('radio-mark', 30, 148-H('radio')/2)); p.append(words('label', 38+rw, 154, 'Standard'))
    p.append(put('radio', 150, 148-H('radio')/2)); p.append(words('label', 158+rw, 154, 'High'))
tw=W('tick'); th=H('tick'); p.append(put('tick', 360, 129-th/2)); p.append(put('tick-mark', 360, 129-th/2)); p.append(words('label', 370+tw, 134, 'Play startup chime'))
p.append(put('tick', 360, 162-th/2)); p.append(words('label', 370+tw, 167, 'Mute alerts'))
def bar(name, x, y, w, amount=None):
    m = re.search(r'<svg data-piece="%s"([^>]*)>(.*?)</svg>' % name, t, re.S)
    attrs, body = m.group(1), m.group(2)
    pw = float(re.search(r' width="([0-9.]+)"', attrs).group(1)); ph = float(re.search(r' height="([0-9.]+)"', attrs).group(1))
    e = re.search(r'data-edges="([0-9.]+) [0-9.]+ ([0-9.]+) [0-9.]+"', attrs)
    L, R = (float(e.group(1)), float(e.group(2))) if e else (0, 0)
    def cut(sx, sw, dx, dw):
        return f'<svg x="{dx}" y="{y}" width="{dw}" height="{ph}" viewBox="{sx} 0 {sw} {ph}" preserveAspectRatio="none" overflow="hidden">{body}</svg>'
    end = x + w if amount is None else x + L + (w - L - R) * amount + R
    out = []
    if 'data-repeat' in attrs:
        out.append(cut(0, L, x, L)); tile = pw - L - R; cx = x + L
        stop = x + w - R if amount is None else x + L + (w - L - R) * amount
        while cx < stop - 0.01:
            tw = min(tile, stop - cx); out.append(cut(L, tw, cx, tw)); cx += tile
        if amount is None: out.append(cut(pw - R, R, x + w - R, R))
    else:
        mid = end - x - L - R
        out.append(cut(0, L, x, L)); out.append(cut(L, pw - L - R, x + L, max(mid, 0))); out.append(cut(pw - R, R, end - R, R))
    return ''.join(out)
if '"progress-needle"' in t:
    p.append(words('label', 30, 196, 'Output level  58%'))
    p.append(put('progress-meter', 30, 204))
    m = re.search(r'<svg data-piece="progress-needle"[^>]*data-turn="([-0-9.]+) ([-0-9.]+)"[^>]*>(.*?)</svg>', t, re.S)
    a0, a1, body = float(m.group(1)), float(m.group(2)), m.group(3)
    pv = re.search(r'<circle data-pivot="" cx="([0-9.]+)" cy="([0-9.]+)"', body)
    ang = a0 + (a1 - a0) * 0.58
    p.append(f'<g transform="translate(30 204) rotate({ang} {pv.group(1)} {pv.group(2)})">{body.replace("<circle data-pivot", "<circle visibility=\"hidden\" data-pivot")}</g>')
    tab_y = 345
else:
    p.append(words('label', 30, 210, 'Copying samples  58%'))
    p.append(bar("progress", 30, 222, 210)); p.append(bar("progress-fill", 30, 222, 210, 0.58))
    mk = re.search(r'<svg data-piece="progress-marker"[^>]*>(.*?)</svg>', t, re.S)
    if mk:
        pv = re.search(r'<circle data-pivot="" cx="([0-9.]+)" cy="([0-9.]+)"', mk.group(1))
        p.append(f'<g transform="translate({30 + 210*0.58 - float(pv.group(1))} {222 - float(pv.group(2))})">{hide(mk.group(1))}</g>')
    tab_y = 260
p.append(put('list', 360, 200)); p.append(f'<clipPath id="cl"><rect x="361" y="200" width="168" height="120"/></clipPath><g clip-path="url(#cl)">{put("highlight", 361, 210)}</g>'); p.append(words('highlight-text', 370, 223, 'Chime'))
p.append(words('field-text', 370, 243, 'Bell')); p.append(words('field-text', 370, 263, 'Pop'))
p.append(put('tab', 30, tab_y)); p.append(put('tab', 120, tab_y, 'on')); p.append(words('label', 75, tab_y+19, 'General', 'middle')); p.append(words('label:on' if 'label:on' in texts else 'label', 165, tab_y+19, 'Sounds', 'middle'))
p.append(put('button', 450, 340)); p.append(words('button-label' if 'button-label' in texts else 'label', 490, 361, 'Cancel', 'middle'))
p.append(put('default-button', 550, 340)); p.append(words('default-label', 590, 361, 'Save', 'middle'))
p.append(put('scroll-pill', 522, 205))
svg = '<svg xmlns="http://www.w3.org/2000/svg" width="680" height="400">' + ''.join(p) + '</svg>'
open(out + '.svg', 'w').write(svg)
subprocess.run(['rsvg-convert', '-z', '2', out + '.svg', '-o', out + '.png'], check=True)
