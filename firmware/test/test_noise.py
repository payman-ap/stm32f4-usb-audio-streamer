"""Checks src/noise_reduction.c: against an independent NumPy version (double precision,
no tables), and how well it separates spoken sentences from noise. Run by test/run.ps1."""
import ctypes as C
import sys
from pathlib import Path

import numpy as np
from scipy import signal
from scipy.io import wavfile

sys.path.insert(0, str(Path(__file__).parents[1] / "tools"))
from make_noise_tables import lsa, speech

FS, BLOCK, N, HOP, DELAY = 48000, 128, 512, 256, 512
START, SINGLE = 20, 85
SETTLED = 24 * HOP  # samples until it is heard
dll = C.CDLL(sys.argv[1])
dll.host_noise_run.argtypes = [C.c_void_p, C.c_float]
failures = 0


def check(name, value, low=-np.inf, high=np.inf):
    global failures
    ok = low <= value <= high
    failures += not ok
    print(f"{'ok  ' if ok else 'FAIL'} {name}: {value:.3g}" + (f", at least {low:g}" if low > -np.inf else "")
          + (f", at most {high:g}" if high < np.inf else ""))


def firmware(x, reduction_db, fresh=True):
    if fresh:
        dll.host_noise_init()
    y = np.array(x, np.float32)
    floor = 10 ** (-reduction_db / 20) if reduction_db else 1.0
    for i in range(0, len(y), BLOCK):
        dll.host_noise_run(y[i:].ctypes.data, floor)
    return y.astype(float)


def reference(x, reduction_db):
    floor, w = 10 ** (-reduction_db / 20), np.sin(np.pi * np.arange(N) / N)
    bands = [np.array([k]) for k in range(1, SINGLE + 1)] + [np.array([k, k + 1]) for k in range(SINGLE + 1, 256, 2)]
    average = np.zeros((len(bands), N // 2 + 1))
    for b, k in enumerate(bands):
        average[b, k] = 1 / len(k)
    spread = (average > 0).astype(float)
    spread[0, 0] = spread[-1, -1] = 1  # 0 Hz and 24 kHz follow their neighbours
    noise, presence, clean = (np.zeros(len(bands)) for _ in range(3))
    x = np.concatenate([np.zeros(HOP), x])
    y = np.zeros(len(x) + N)
    for h in range((len(x) - N) // HOP + 1):
        s = np.fft.rfft(x[h * HOP:h * HOP + N] * w)
        power = average @ np.abs(s) ** 2
        if h < START:
            noise += (power - noise) / (h + 1)
        else:
            ratio = power / noise
            p = speech(np.minimum(ratio, 16))
            presence += 0.02 * (p - presence)
            p = np.where(presence > 0.99, np.minimum(p, 0.97), p)
            old = noise.copy()
            noise += 0.04 * (1 - p) * (power - noise)
            gamma = np.minimum(ratio, 1000)
            xi = np.maximum(0.95 * clean / old + 0.05 * np.maximum(gamma - 1, 0), 0.00316)
            wiener = xi / (1 + xi)
            v = wiener * gamma
            gain = np.where(v < 8, np.minimum(wiener * lsa(v) / np.sqrt(v), 1), wiener)
            clean = gain ** 2 * power
            s *= np.maximum(gain, floor) @ spread
        y[h * HOP:h * HOP + N] += np.fft.irfft(s) * w
    return y[HOP:]


def db(x):
    return 10 * np.log10(np.mean(np.square(x)) + 1e-20)


rate, voice = wavfile.read(Path(sys.argv[1]).with_name("speech.wav"))
voice = signal.resample_poly(voice / 32768, FS, rate)
voice *= 0.05 / np.std(voice)
voice = np.concatenate([np.zeros(FS), voice, np.zeros(FS)])
voice = voice[:len(voice) // BLOCK * BLOCK]
rng = np.random.default_rng(1)
white = rng.standard_normal(len(voice))
t = np.arange(len(voice)) / FS
fan = signal.lfilter(*signal.butter(1, 400, fs=FS), white) + 0.02 * np.sin(2 * np.pi * 1000 * t)

# Off: not touched
check("off changes nothing", np.abs(firmware(0.1 * white, 0) - (0.1 * white).astype(np.float32)).max(), high=0)

# The same as NumPy
noisy = voice + 0.005 * white
y, ref = firmware(noisy, 15), reference(noisy, 15)
part = slice(SETTLED + DELAY, len(y) - N)
moved = np.concatenate([np.zeros(DELAY), ref])[:len(y)]
check("difference to NumPy (dB below the signal)", db(y[part]) - db(y[part] - moved[part]), low=50)

# Without any noise, the voice stays as it is
y = firmware(voice, 15)
k = slice(SETTLED, len(y) - DELAY)
check("clean voice: error (dB below it)", db(voice[k]) - db(y[SETTLED + DELAY:] - voice[k]), low=30)


def evaluate(name, noise, snr, reduction, improvement):
    """The gains are found from the mixture; quality is measured on voice and noise together."""
    noise = noise * np.std(voice[FS:-FS]) / np.std(noise) * 10 ** (-snr / 20)
    x = voice + noise
    y = firmware(x, reduction)[DELAY:]
    x, s, n = (a[:len(y)] for a in (x, voice, noise))
    pause = slice(FS // 2, FS - 2000)
    frames = [slice(i, i + 960) for i in range(FS, len(y) - FS, 960)]
    active = [f for f in frames if db(s[f]) > db(s[FS:-FS]) - 20]
    seg = lambda e: np.mean([np.clip(db(s[f]) - db(e[f]), -10, 35) for f in active])
    check(f"{name}, {snr} dB: noise lowered in pauses (dB)", db(x[pause]) - db(y[pause]), low=reduction - 2.5, high=reduction + 1)
    check(f"{name}, {snr} dB: better voice-to-error ratio (dB)", seg(y - s) - seg(n), low=improvement)
    check(f"{name}, {snr} dB: change of voice level (dB)", np.mean([db(y[f]) - db(x[f]) for f in active if db(s[f]) - db(n[f]) > 10] or [0]), low=-2, high=0.5)


# A fan is hardest: its noise is at the same frequencies as the voice, and fluctuates more
for name, noise, limits in (("hiss", white, (7, 5, 3)), ("fan", fan, (1.5, 0.5, -0.5))):
    for snr, limit in zip((5, 15, 25), limits):
        evaluate(name, noise, snr, 15, limit)

# Noise that becomes louder is learned again
step = 0.002 * white * np.where(t < 2, 1, 5)
y = firmware(step, 15)
check("noise jumps by 14 dB: lowered again after 4 s (dB)", db(step[-FS // 2:]) - db(y[-FS // 2:]), low=12)

# Switching on and off must not click
tone = 0.1 * np.sin(2 * np.pi * 375 * t[:FS])  # 512 samples are 4 periods: the delay is not visible
parts = [firmware(tone[:FS // 4], 0), firmware(tone[FS // 4:FS // 2 - 96], 15, False), firmware(tone[FS // 2 - 96:-32], 0, False)]
steps = np.abs(np.diff(np.concatenate(parts), 2)).max() / np.abs(np.diff(tone, 2)).max()
check("click when switching on and off (1 = none)", steps, high=3)

print("FAILED" if failures else "ALL PASSED")
sys.exit(bool(failures))
