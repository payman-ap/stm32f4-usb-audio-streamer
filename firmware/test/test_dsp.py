"""Checks src/mic_dsp.c against NumPy and SciPy. Run test/run.ps1, which builds it first."""
import ctypes as C
import sys
from pathlib import Path

import numpy as np
from scipy import signal

sys.path.insert(0, str(Path(__file__).parents[1] / "tools"))
import design_beam as db

FS, BLOCK, TAPS, DELAY = 48000, 128, db.TAPS, db.DELAY
MIC1, MIC2, BEAM, DIRECTIONAL = range(4)
dll = C.CDLL(sys.argv[1])
dll.host_configure.argtypes = [C.c_int, C.c_float, C.c_int, C.c_float, C.c_float, C.c_int, C.c_float, C.c_int]
SOS = signal.butter(2, 80, "high", fs=FS, output="sos")
failures = 0


def check(name, value, limit):
    global failures
    ok = value <= limit
    failures += not ok
    print(f"{'ok  ' if ok else 'FAIL'} {name}: {value:.3g} (limit {limit:g})")


def configure(mode, angle=0.0, front2=0, trim=0.0, gain=0.0, mute=0, noise=0.0, voice=0):
    assert dll.host_configure(mode, angle, front2, trim, gain, mute, noise, voice)


def run(x, extra=None):
    """x: (2, frames), frames a multiple of BLOCK. Returns output and levels per block."""
    ptr = C.POINTER(C.c_float)
    y, levels = [], []
    for i in range(0, x.shape[1], BLOCK):
        a, b = (np.ascontiguousarray(x[m, i:i + BLOCK], np.float32).copy() for m in (0, 1))
        out, lev = np.zeros(BLOCK, np.float32), np.zeros(4, np.float32)
        extra_block = None if extra is None else np.ascontiguousarray(extra[i:i + BLOCK], np.float32)
        a, b, out_p, lev_p = (v.ctypes.data_as(ptr) for v in (a, b, out, lev))
        dll.host_run(a, b, out_p, None if extra is None else extra_block.ctypes.data_as(ptr), lev_p)
        y.append(out)
        levels.append(lev)
    return np.concatenate(y), np.array(levels)


def start(**kw):
    """Fresh state with the settings already faded in."""
    dll.host_init()
    configure(**kw)
    run(np.zeros((2, BLOCK)))


def rel(y, ref):
    return np.max(np.abs(y - ref)) / np.max(np.abs(ref))


def plane_wave(f, angle_deg, frames):
    """Tone from the given angle; 90 = side of mic 1."""
    t = np.arange(frames) / FS
    tau = db.SPACING_M / 2 / db.SPEED_OF_SOUND * np.sin(np.radians(angle_deg))
    return 0.1 * np.stack([np.sin(2 * np.pi * f * (t + tau)), np.sin(2 * np.pi * f * (t - tau))])


def gain_db(f, angle_deg):
    y, _ = run(plane_wave(f, angle_deg, 9600 // BLOCK * BLOCK))
    y = y[-4800:]
    k = np.arange(4800)
    return 20 * np.log10(2 * abs(np.mean(y * np.exp(-2j * np.pi * f * k / FS))) / 0.1 + 1e-9)


rng = np.random.default_rng(1)
noise = 0.1 * rng.standard_normal((2, 200 * BLOCK))
hp = signal.sosfilt(SOS, noise, axis=1)

# Single microphones: high-pass and a pure delay. The float biquad limits the accuracy.
for mode, m in ((MIC1, 0), (MIC2, 1)):
    start(mode=mode)
    y, lev = run(noise)
    check(f"mic {m + 1} alone equals SciPy", rel(y[DELAY:], hp[m, :-DELAY]), 1e-4)
check("mic power", abs(lev[:, 1].mean() / np.mean(hp[1] ** 2) - 1), 1e-3)

# Directional: the same as NumPy with the designed filters, also with the mics swapped
h = db.design()
for front2 in (0, 1):
    start(mode=DIRECTIONAL, front2=front2, trim=1.5)
    y, _ = run(noise)
    x = hp * np.array([[1], [10 ** (1.5 / 20)]])
    ref = sum(np.convolve(x[m], h[m ^ front2])[:y.size] for m in (0, 1))
    check(f"directional equals NumPy, front mic {front2 + 1}", rel(y, ref), 1e-4)

# Beam: steered to an angle, sound from there is unchanged (high-pass taken out)
def hp_db(f):
    return 20 * np.log10(abs(signal.sosfreqz(SOS, [f], fs=FS)[1][0]))
for angle in (-90, -40, 0, 25, 90):
    start(mode=BEAM, angle=angle)
    err = max(abs(gain_db(f, angle) - hp_db(f)) for f in (200, 1000, 5000, 12000, 16000))
    check(f"beam to {angle} deg is flat there (dB)", err, 0.1)
start(mode=BEAM, angle=0)
tau = db.SPACING_M / db.SPEED_OF_SOUND
check("beam to 0 deg, 6 kHz from the side, against theory (dB)",
      abs(gain_db(6000, 90) - 20 * np.log10(abs(np.cos(np.pi * 6000 * tau)))), 0.1)

# Directional: front kept, rear lowered
start(mode=DIRECTIONAL)
for f in (700, 1000, 2000, 4000):
    check(f"directional front change at {f} Hz (dB)", abs(gain_db(f, 90)), 1.0)
    check(f"directional rear at {f} Hz (dB)", gain_db(f, -90), -7.0)

# Gain, mute, limiter
start(mode=MIC1, gain=12)
y, _ = run(noise * 0.1)
check("gain of 12 dB", rel(y[DELAY:], hp[0, :-DELAY] * 0.1 * 10 ** (12 / 20)), 1e-4)
start(mode=MIC1, gain=40)
y, lev = run(noise)
check("limiter peak", np.abs(y).max(), 0.8913)
start(mode=MIC1, mute=1)
check("mute", np.abs(run(noise)[0]).max(), 0.0)
other = 0.3 * np.sin(np.arange(noise.shape[1]) / 7)
check("muted: other sound is still heard, unchanged", np.abs(run(noise, other)[0] - other).max(), 1e-6)
start(mode=MIC1, gain=20)
check("microphone and other sound together: limiter peak", np.abs(run(noise / np.abs(noise).max(), 3 * other)[0]).max(), 0.8913)

# Switching between modes must not click: compare the steepest step of a 300 Hz tone
start(mode=MIC1)
tone = plane_wave(300, 0, 40 * BLOCK)
steady = np.abs(np.diff(run(tone)[0][BLOCK * 20:], 2)).max()
start(mode=MIC1)
parts = []
for i, (mode, gain) in enumerate(((BEAM, 0), (DIRECTIONAL, 0), (MIC2, 6), (MIC1, 0))):
    parts.append(run(tone[:, i * 10 * BLOCK:(i + 1) * 10 * BLOCK])[0])
    configure(mode, gain=gain)
y = np.concatenate(parts)
check("click when switching (1 = none)", np.abs(np.diff(y[BLOCK * 5:], 2)).max() / steady, 3.0)

# From one slow filter to another, in two steps: also without a click, and ends exactly there
x = plane_wave(300, 30, 40 * BLOCK)
after = slice(20 * BLOCK, None)
targets = [dict(mode=DIRECTIONAL), dict(mode=BEAM, angle=40), dict(mode=BEAM, angle=-60), dict(mode=DIRECTIONAL, front2=1)]
for old, new in zip(targets, targets[1:] + targets[:1]):
    start(**new)
    ref = run(x)[0]
    start(**old)
    before = run(x[:, :10 * BLOCK])[0]
    configure(**new)
    y = np.concatenate([before, run(x[:, 10 * BLOCK:])[0]])
    check(f"{old} to {new}: difference afterwards", np.abs(y[after] - ref[after]).max(), 1e-6)
    check("  click (1 = none)", np.abs(np.diff(y[BLOCK * 5:], 2)).max() / np.abs(np.diff(tone[0], 2)).max(), 3.0)

print("FAILED" if failures else "ALL PASSED")
sys.exit(bool(failures))
