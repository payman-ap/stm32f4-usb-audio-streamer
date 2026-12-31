"""Checks src/voice_fx.c: against an independent NumPy version in double precision, and
how speech changes. Run by test/run.ps1."""
import ctypes as C
import sys
from pathlib import Path

import numpy as np
from scipy import signal
from scipy.io import wavfile

FS, BLOCK, SPAN = 48000, 128, 1200
NORMAL, ANONYMOUS = 0, 1
dll = C.CDLL(sys.argv[1])
dll.host_voice_run.argtypes = [C.c_void_p, C.c_int]
failures = 0


def check(name, value, low=-np.inf, high=np.inf):
    global failures
    ok = low <= value <= high
    failures += not ok
    print(f"{'ok  ' if ok else 'FAIL'} {name}: {value:.3g}" + (f", at least {low:g}" if low > -np.inf else "")
          + (f", at most {high:g}" if high < np.inf else ""))


def firmware(x, effect, fresh=True):
    """effect: a number, or one per block"""
    if fresh:
        dll.host_voice_init()
    y = np.array(x[:len(x) // BLOCK * BLOCK], np.float32)
    effects = np.broadcast_to(effect, len(y) // BLOCK)
    for i, e in enumerate(effects):
        dll.host_voice_run(y[i * BLOCK:].ctypes.data, int(e))
    return y.astype(float)


def reference(x):
    """Whole signal at once; the start must be silent"""
    n = np.arange(1, len(x), 2)
    padded = np.concatenate([np.zeros(2 * SPAN), x])
    total = np.zeros(len(x))
    for gain, ratio in ((1, 0.7), (0.7, 0.735), (0.6, 0.5)):
        phase = int(2 * (1 - ratio) / SPAN * 2**32) * np.arange(1, len(n) + 1) % 2**32 / 2**32
        v = 0
        for p in (phase, (phase + 0.5) % 1):
            v = v + (1 - np.abs(2 * p - 1)) * np.interp(n - 2 - p * SPAN + 2 * SPAN, np.arange(len(padded)), padded)
        total += gain * np.interp(np.arange(len(x)), np.concatenate([[-1], n]), np.concatenate([[0], v]))
    v = 12 * signal.lfilter(*signal.butter(2, 80, "high", fs=FS), total)
    v = 0.1 * v / (1 + np.abs(v))
    comb = np.zeros(433)
    comb[[0, 432]] = 1, -0.42
    return signal.lfilter(*signal.butter(2, 4500, fs=FS), signal.lfilter([1], comb, v))


def db(x):
    return 10 * np.log10(np.mean(np.square(x)) + 1e-20)


rate, voice = wavfile.read(Path(sys.argv[1]).with_name("speech.wav"))
voice = signal.resample_poly(voice / 32768, FS, rate)
voice = np.concatenate([np.zeros(BLOCK), voice])
voice = voice[:len(voice) // BLOCK * BLOCK]
voice /= np.std(voice)
t = np.arange(3 * FS) / FS

check("normal changes nothing", np.abs(firmware(voice, NORMAL) - voice.astype(np.float32)).max(), high=0)

x = 0.02 * voice
y, ref = firmware(x, ANONYMOUS), reference(x)
check("difference to NumPy (relative)", np.abs(y - ref).max() / np.abs(ref).max(), high=1e-3)

# A tone becomes three lower ones; nothing is left of the original
z = np.abs(np.fft.rfft(firmware(0.001 * np.sin(2 * np.pi * 240 * t), ANONYMOUS)[-FS:] * np.hanning(FS))) ** 2
for f in (120, 168, 176):
    check(f"240 Hz becomes {f} Hz (dB below the strongest)", 10 * np.log10(z.max() / z[f - 1:f + 2].max()), high=15)
check("240 Hz itself (dB below the strongest)", 10 * np.log10(z.max() / z[239:242].max()), low=20)

# Speech from quiet to loud: about as loud as before, never too loud
for level in (-50, -40, -30, -20):
    x = 10 ** (level / 20) * voice
    y = firmware(x, ANONYMOUS)
    check(f"speech at {level} dBFS: change of level (dB)", db(y) - db(x), low=-10, high=8)
    check(f"speech at {level} dBFS: highest sample", np.abs(y).max(), high=0.18)

y = firmware(np.concatenate([0.02 * voice, np.zeros(FS)]), ANONYMOUS)
check("silent after speech", np.abs(y[-FS // 2:]).max(), high=1e-7)

# Switching must not click: no steps bigger than the steady effect has
tone = 0.02 * np.sin(2 * np.pi * 200 * t)
steady = np.abs(np.diff(firmware(tone, ANONYMOUS)[FS:], 2)).max()
plan = np.random.default_rng(1).integers(0, 2, len(tone) // BLOCK // 8).repeat(8)
check("click when switching (1 = none)", np.abs(np.diff(firmware(tone[:len(plan) * BLOCK], plan), 2)).max() / steady, high=2)
# Nothing from before is heard after switching on again
firmware(tone, ANONYMOUS)
firmware(np.zeros(FS), NORMAL, fresh=False)
check("nothing old is heard later", np.abs(firmware(np.zeros(FS), ANONYMOUS, fresh=False)).max(), high=0)

print("FAILED" if failures else "ALL PASSED")
sys.exit(bool(failures))
