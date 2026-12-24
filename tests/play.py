# The files the tests made, read by ffmpeg: is everything where it should be there too?
import subprocess, sys
import numpy as np
from imageio_ffmpeg import get_ffmpeg_exe
F, D = get_ffmpeg_exe(), sys.argv[1]
bad = 0
def sound(f, n): return np.frombuffer(subprocess.run([F, '-v', 'error', '-i', f'{D}/{f}', '-map', f'0:a:{n}', '-f', 's16le', '-ac', '1', '-ar', '48000', '-'], capture_output=True).stdout, np.int16)
def ok(what, yes):
    global bad
    print(('fine: ' if yes else 'NOT SO: ') + what); bad += not yes
for n in (0, 1):
    s = np.abs(sound('made.mp4', n).astype(int)); at = int(np.argmax(s > 5000)); ok(f'sound {n} starts {(at - 48000 * (n + 1)) / 48:.1f} ms from where it should', abs(at - 48000 * (n + 1)) < 600)
for f in ('made.mp4', 'tall.mp4', 'clip.mp4', 'roll.mp4'):
    r = subprocess.run([F, '-v', 'warning', '-i', f'{D}/{f}', '-map', '0', '-f', 'null', '-'], capture_output=True, text=True); ok(f'{f} plays without a word {r.stderr[:300]}', r.returncode == 0 and not r.stderr.strip())
sys.exit(bad > 0)
