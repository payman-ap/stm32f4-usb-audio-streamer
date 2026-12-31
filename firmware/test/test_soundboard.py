"""Checks src/soundboard.c: decoding against Python, interpolation against SciPy, starting,
stopping and changing. Run by test/run.ps1."""
import ctypes as C
import sys
from pathlib import Path

import numpy as np
from scipy.signal import butter, resample_poly, sosfiltfilt

sys.path.insert(0, str(Path(__file__).parents[1] / "tools"))
import make_sounds as make

FS, BLOCK = 48000, 128


class Sound(C.Structure):
    _fields_ = [("name", C.c_char_p), ("data", C.c_void_p), ("samples", C.c_uint32), ("factor", C.c_uint32)]


dll = C.CDLL(sys.argv[1])
dll.host_sound_info.restype = C.POINTER(Sound)
failures = 0


def check(name, value, low=-np.inf, high=np.inf):
    global failures
    ok = low <= value <= high
    failures += not ok
    print(f"{'ok  ' if ok else 'FAIL'} sound, {name}: {value:.3g}" + (f", at least {low:g}" if low > -np.inf else "")
          + (f", at most {high:g}" if high < np.inf else ""))


def run(seconds):
    y = np.zeros(int(seconds * FS) // BLOCK * BLOCK, np.float32)
    for i in range(0, len(y), BLOCK):
        dll.host_sound_run(C.c_void_p(y[i:].ctypes.data), BLOCK)
    return y.astype(float)


def playing():
    p = C.c_float()
    return dll.host_sound_playing(C.byref(p)), p.value


info = {}
for i in range(dll.host_sound_count()):
    s = dll.host_sound_info(i).contents
    info[s.name.decode()] = i, s.samples, s.factor
check("names fit into the USB report (bytes)", sum(len(n) + 1 for n in info), high=62)

# Up to 70 % of the stored bandwidth; above that, the short filter on the board rolls off
make.rng = np.random.default_rng(1)
for name, sound in (("Ba-dum-tss", make.ba_dum_tss), ("Drum roll", make.drum_roll), ("Crickets", make.crickets)):
    i, n, f = info[name]
    factor, pcm = make.prepare(sound())
    ref = resample_poly(make.encode(pcm)[1] / 32768, factor, 1)
    dll.host_sound_init()
    dll.host_sound_play(i)
    y = run(len(ref) / FS + 0.1)
    first = BLOCK + 6 * factor  # the block of the change, and the filter
    low = butter(8, 0.7 / factor, output="sos")
    a, b = sosfiltfilt(low, ref), sosfiltfilt(low, y)
    error = min(np.std(b[first + d: first + d + len(ref) - 200] - a[:-200]) for d in range(-4, 5)) / np.std(a)
    check(f"{name}: difference to SciPy (dB)", 20 * np.log10(error), high=-30)
    power = np.abs(np.fft.rfft(y)) ** 2
    check(f"{name}: unwanted sound above its band (dB)", 10 * np.log10(power[int(len(power) * 1.25 / factor):].sum() / power.sum()), high=-35)

for name, (i, n, f) in info.items():
    dll.host_sound_init()
    dll.host_sound_play(i)
    y = run(6)
    check(f"{name}: peak", np.abs(y).max(), low=0.2, high=1)
    check(f"{name}: ends by itself (-1)", playing()[0], high=-1)

dll.host_sound_init()
dll.host_sound_play(1)
x = run(0.5)
now, progress = playing()
check("progress after 0.5 s", progress * list(info.values())[1][1] * list(info.values())[1][2] / FS, low=0.49, high=0.51)
steady = np.abs(np.diff(x)).max()
dll.host_sound_play(0)  # change
y = run(0.5)
check("change: number of the sound", playing()[0], low=0, high=0)
check("change: largest step (1 = as before)", np.abs(np.diff(np.concatenate([x[-1:], y[:400]]))).max() / steady, high=1.5)
dll.host_sound_play(0)  # again from the start
run(0.1)
check("again: progress starts over", playing()[1], high=0.1)
x = run(0.5)
dll.host_sound_play(-1)
y = run(0.1)
check("stop: silent after one block", np.abs(y[BLOCK:]).max(), high=0)
check("stop: largest step (1 = as before)", np.abs(np.diff(np.concatenate([x[-1:], y]))).max() / np.abs(np.diff(x)).max(), high=1.5)
dll.host_sound_play(99)
check("a sound that does not exist (-1)", playing()[0], high=-1)

print("FAILED" if failures else "ALL PASSED")
sys.exit(bool(failures))
