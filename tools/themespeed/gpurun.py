#!/usr/bin/env python3
"""Boot a throwaway GS/OS disk on the Mac's 3D QEMU, set it up on the
serial line (paul / pass, CLI mode), run each test command in turn, and
save their lines (each test's lines start with its two letters: TT for
themetest, SC for svgcheck; it ends with "XX END"). No extra Python
packages needed.

    gpurun.py QEMU LOADER DISK RESULTS COMMAND:XX ...
"""
import os, re, select, socket, subprocess, sys, time

qemu, loader, disk, results = sys.argv[1:5]
tests = [a.split(':') for a in sys.argv[5:]] or [['themetest', 'TT']]
SERIAL, QMP = '/tmp/gsos-tt-serial.sock', '/tmp/gsos-tt-qmp.sock'   # under 104 bytes
for p in (SERIAL, QMP):
    if os.path.exists(p):
        os.remove(p)

args = [qemu, '-M', 'virt', '-accel', 'hvf', '-cpu', 'host', '-m', '512M',
        '-global', 'virtio-mmio.force-legacy=false',
        '-drive', f'file={disk},format=raw,if=none,id=hd0', '-device', 'virtio-blk-device,drive=hd0',
        '-device', 'virtio-rng-device',
        '-device', 'virtio-gpu-gl-device,xres=1280,yres=720',
        '-device', 'virtio-keyboard-device', '-device', 'virtio-tablet-device',
        '-display', 'sdl,gl=core', '-fw_cfg', 'name=opt/gsos/dots-per-point,string=2',
        '-serial', f'unix:{SERIAL},server=on,wait=on', '-monitor', 'none',
        '-qmp', f'unix:{QMP},server=on,wait=off', '-bios', loader]
log = open(results + '.log', 'wb')
q = subprocess.Popen(args, stdout=log, stderr=log)

s = None
for _ in range(100):
    try:
        s = socket.socket(socket.AF_UNIX); s.connect(SERIAL); break
    except OSError:
        s = None; time.sleep(0.1)
if not s:
    sys.exit('QEMU never opened its serial line: see ' + results + '.log')

raw = ''             # everything QEMU said
seen = ''            # the same, escape codes taken out (worked out from all of it,
                     # as a code can arrive split across two reads)
ESCAPES = re.compile(r'\x1b\[[0-9;?]*[A-Za-z]|\x1b\][^\x07\x1b]*(\x07|\x1b\\)')
def pump(wait):
    global raw, seen
    r, _, _ = select.select([s], [], [], wait)
    if not r:
        return False
    data = s.recv(65536)
    if not data:
        raise SystemExit('QEMU stopped')
    log.write(data); log.flush()
    if b'\x1b[6n' in data:                  # where's the cursor? say a 120 by 40 terminal
        s.sendall(b'\x1b[40;120R')
    raw += data.decode(errors='replace')
    seen = ESCAPES.sub('', raw).replace('\r', '')
    return True

def send(text):
    for ch in (text + '\r').encode():
        s.send(bytes([ch])); time.sleep(0.01)

# Each question, and its answer. Only the question GS/OS is waiting on
# now is answered: the one at the very end, once the line is quiet.
answers = [('Press Return here', ''), ('User name:', 'paul'), ('User:', 'paul'), ('Password:', 'pass'),
           ('Type it again:', 'pass'), ('Return for', '')]
done_at, quiet_since, next_test = 0, time.time(), 0
end = time.time() + 1800
try:
    while time.time() < end:
        if pump(0.2):
            quiet_since = time.time()
            continue
        if next_test and tests[next_test - 1][1] + ' END' not in seen[done_at:]:
            continue                           # the test running hasn't finished
        if next_test == len(tests):
            break
        if time.time() - quiet_since < 1.0:
            continue
        tail = seen[done_at:]
        lines = tail.rstrip().splitlines()
        last = lines[-1] if lines else ''
        waiting = None
        for want, reply in answers:
            if want in last:
                waiting = reply
                break
        if waiting is not None and not next_test:
            done_at = len(seen)
            send(waiting)
        elif last.rstrip().endswith(']'):          # the shell's prompt
            done_at = len(seen)
            send(tests[next_test][0])
            next_test += 1
except KeyboardInterrupt:
    print('Stopped.')
time.sleep(0.5)
lines = [l for l in seen.splitlines() if any(l.startswith(t[1] + ' ') for t in tests)]
open(results, 'w').write('\n'.join(lines) + '\n')
print('\n'.join(lines) if lines else 'No results: the serial line is in ' + results + '.log')
try:
    c = socket.socket(socket.AF_UNIX); c.connect(QMP); c.recv(4096)
    c.sendall(b'{"execute":"qmp_capabilities"}\n'); c.recv(4096)
    c.sendall(b'{"execute":"quit"}\n')
except OSError:
    q.terminate()
q.wait(10)
