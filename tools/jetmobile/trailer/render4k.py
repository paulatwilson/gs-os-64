import os, subprocess, sys
os.environ.setdefault('Z', '2.16'); os.environ.setdefault('LAYERS', 'L4k')
import opening as o
a, b, out = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
p = subprocess.Popen(['ffmpeg', '-y', '-loglevel', 'error', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{o.W}x{o.H}', '-r', str(o.FPS), '-i', '-',
    '-vf', 'lenscorrection=k1=-0.05:k2=-0.02,pad=3840:2160:192:0:black,format=yuv420p',
    '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '20', out], stdin=subprocess.PIPE)
for k in range(a, min(b, int(o.END * o.FPS))):
    t = k / o.FPS
    o.R.seed(k)
    p.stdin.write(o.crt(o.frame_at(t, k), t, k).convert('RGB').tobytes())
p.stdin.close(); p.wait()
print('done', a, b)
