"""Checks src/equaliser.c against SciPy in double precision. Run by test/run.ps1."""
import ctypes as C
import sys

import numpy as np
from scipy import signal

FS, BLOCK, Q = 48000, 128, 1.41
BANDS = 62.5 * 2.0 ** np.arange(9)
dll = C.CDLL(sys.argv[1])
failures = 0


def check(name, value, low=-np.inf, high=np.inf):
    global failures
    ok = low <= value <= high
    failures += not ok
    print(f"{'ok  ' if ok else 'FAIL'} equaliser, {name}: {value:.3g}" + (f", at least {low:g}" if low > -np.inf else "")
          + (f", at most {high:g}" if high < np.inf else ""))


def firmware(x, gains, fresh=True):
    """gains: dB per band, or one row per block"""
    if fresh:
        dll.host_eq_init()
    y = np.array(x[:len(x) // BLOCK * BLOCK], np.float32)
    rows = np.ascontiguousarray(np.broadcast_to(np.asarray(gains, np.float32), (len(y) // BLOCK, len(BANDS))))
    for i in range(len(rows)):
        dll.host_eq_run(C.c_void_p(y[i * BLOCK:].ctypes.data), C.c_void_p(rows[i].ctypes.data))
    return y.astype(float)


def reference(gains):
    sos = []
    for hz, db in zip(BANDS, gains):
        w, a = 2 * np.pi * hz / FS, 10 ** (db / 40)
        alpha = np.sin(w) / (2 * Q)
        b = np.array([1 + alpha * a, -2 * np.cos(w), 1 - alpha * a, 1 + alpha / a, -2 * np.cos(w), 1 - alpha / a])
        sos.append(b / b[3])
    return np.array(sos)


rng = np.random.default_rng(1)
settle = 100 * BLOCK  # the bands need up to 48 calls to arrive
flat = np.zeros(9)
x = 0.1 * rng.standard_normal(3 * FS // BLOCK * BLOCK)
check("all at 0 dB changes nothing", np.abs(firmware(x, flat) - x.astype(np.float32)).max(), high=0)

plans = {"up and down": [12, -12, 6, -6, 3, -3, 12, -12, 5], "all +12 dB": [12] * 9, "all -12 dB": [-12] * 9,
         "warm voice": [0, 3, 2, 0, 0, 1, 3, 2, 0]}
for name, gains in plans.items():
    quiet = np.concatenate([np.zeros(settle), x])  # arrives while it is silent
    y, ref = firmware(quiet, gains), signal.sosfilt(reference(gains), quiet)
    check(f"{name}: difference to SciPy (relative)", np.abs(y - ref).max() / np.abs(ref).max(), high=1e-4)

for i, hz in enumerate(BANDS):  # one tone per band, at its centre
    tone = 0.01 * np.sin(2 * np.pi * hz * np.arange(FS) / FS)
    gains = flat.copy()
    gains[i] = 12
    y = firmware(tone, gains)[FS // 2:]
    k = slice(0, FS // 4 // BLOCK * BLOCK)
    check(f"{hz:g} Hz at +12 dB (dB)", 20 * np.log10(np.std(y[k]) / np.std(tone[FS // 2:][k])), low=11.95, high=12.05)
# The gain is reached at the right speed: 12 dB in 48 calls
gains = flat.copy()
gains[4] = 12
y = firmware(0.01 * np.sin(2 * np.pi * 1000 * np.arange(FS) / FS), gains)
level = [20 * np.log10(np.abs(y[i:i + 48]).max() / 0.01) for i in range(0, FS // 4, 48)]
check("time to +12 dB (ms)", int(np.argmax(np.array(level) > 11.9)), low=110, high=150)

# Moving the sliders must not click: the curvature stays below that of the loudest steady tone,
# or at least 60 dB below the tone itself, which is the stricter limit only for high tones
for hz in (60, 200, 1000):
    tone = 0.1 * np.sin(2 * np.pi * hz * np.arange(4 * FS) / FS)
    tone = tone[:len(tone) // BLOCK * BLOCK]
    plan = rng.integers(-12, 13, (len(tone) // BLOCK // 20 + 1, 9)).repeat(20, 0)[:len(tone) // BLOCK]
    plan[len(plan) // 2:] *= rng.integers(0, 2, len(plan) // 20 + 1).repeat(20)[:len(plan) - len(plan) // 2, None]
    loudest = np.abs(signal.sosfreqz(reference([12] * 9), [hz], fs=FS)[1][0])
    y = firmware(tone, plan)
    limit = max(1.1 * np.abs(np.diff(tone, 2)).max() * loudest, 0.001 * 0.1)
    check(f"click while moving, {hz} Hz tone (1 = limit)", np.abs(np.diff(y, 2)).max() / limit, high=1)

# Back to 0 dB: untouched again
firmware(x, plans["up and down"])
firmware(x, flat, fresh=False)
check("back at 0 dB changes nothing", np.abs(firmware(x, flat, fresh=False) - x.astype(np.float32)).max(), high=0)

# In the whole microphone path: equaliser before the limiter
C_FLOATS = C.c_float * 9
dll.host_configure.argtypes = [C.c_int, C.c_float, C.c_int, C.c_float, C.c_float, C.c_int, C.c_float, C.c_int]


def whole(gains, amplitude):
    dll.host_set_eq(C_FLOATS(*gains))
    dll.host_init()
    dll.host_configure(0, 0, 0, 0, 0, 0, 0, 0)
    tone = amplitude * np.sin(2 * np.pi * 1000 * np.arange(FS) / FS)
    out = np.zeros(FS // BLOCK * BLOCK, np.float32)
    for i in range(0, len(out), BLOCK):
        a = np.ascontiguousarray(tone[i:i + BLOCK], np.float32).copy()
        b, levels = np.zeros(BLOCK, np.float32), np.zeros(4, np.float32)
        dll.host_run(*(C.c_void_p(v) for v in (a.ctypes.data, b.ctypes.data, out[i:].ctypes.data, None, levels.ctypes.data)))
    return np.abs(out[-4800:]).max()


one = [0, 0, 0, 0, 12, 0, 0, 0, 0]
check("in the microphone path (dB)", 20 * np.log10(whole(one, 0.01) / whole(flat, 0.01)), low=11.95, high=12.05)
check("never too loud: highest sample", whole(one, 0.9), high=0.8913)

print("FAILED" if failures else "ALL PASSED")
sys.exit(bool(failures))
