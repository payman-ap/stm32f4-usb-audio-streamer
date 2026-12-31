"""Checks src/voice_fx.c and the robot voice in src/noise_reduction.c: against independent
NumPy versions in double precision, and how speech changes. Run by test/run.ps1."""
import ctypes as C
import sys
from pathlib import Path

import numpy as np
from scipy import signal
from scipy.io import wavfile

FS, BLOCK, SPAN = 48000, 128, 1200
NORMAL, ANONYMOUS, DEEP, HIGH, ROBOT, RADIO, CAVE = range(7)
dll = C.CDLL(sys.argv[1])
dll.host_voice_run.argtypes = [C.c_void_p, C.c_int]
dll.host_robot_run.argtypes = [C.c_void_p, C.c_float, C.c_int]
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
        phase = 2 * int((1 - ratio) / SPAN * 2**32) * np.arange(1, len(n) + 1) % 2**32 / 2**32
        v = 0
        for p in (phase, (phase + 0.5) % 1):
            v = v + (1 - np.abs(2 * p - 1)) * np.interp(n - 2 - p * SPAN + 2 * SPAN, np.arange(len(padded)), padded)
        total += gain * np.interp(np.arange(len(x)), np.concatenate([[-1], n]), np.concatenate([[0], v]))
    v = 12 * signal.lfilter(*signal.butter(2, 80, "high", fs=FS), total)
    v = 0.1 * v / (1 + np.abs(v))
    comb = np.zeros(433)
    comb[[0, 432]] = 1, -0.42
    return signal.lfilter(*signal.butter(2, 4500, fs=FS), signal.lfilter([1], comb, v))


def pitched(x, ratio):
    n = np.arange(len(x))
    padded = np.concatenate([np.zeros(2 * SPAN), x])
    phase = int((1 - ratio) / SPAN * 2**32) * (n + 1) % 2**32 / 2**32
    return sum((1 - np.abs(2 * p - 1)) * np.interp(n - 2 - p * SPAN + 2 * SPAN, np.arange(len(padded)), padded)
               for p in (phase, (phase + 0.5) % 1))


def radio(x):
    v = 40 * signal.lfilter(*signal.butter(2, 300, "high", fs=FS), x)
    return signal.lfilter(*signal.butter(2, 3400, fs=FS), 0.06 * v / (1 + np.abs(v)))


def cave(x):
    echo = np.zeros(125 * 128)
    for d, g in ((86, 0.45), (124, 0.33)):
        echo[d * 128] = 0.28 * g
    # low = lowpass(delays * (x + low)), so low / x = E / (A - E)
    a = np.zeros_like(echo)
    a[:2] = 1, -0.72
    low = signal.lfilter(echo, a - echo, x)
    walls = np.zeros(36 * 128 + 1)
    for d, g in ((15, 0.45), (25, -0.38), (36, 0.3)):
        walls[d * 128] = g
    return x + signal.fftconvolve(x + low, walls)[:len(x)] + 1.1 * low


def robot(x):
    """Pulses with the spectrum of every second hop of the noise reduction, from 20 hops on"""
    w = np.sin(np.pi * np.arange(512) / 512)
    sign = np.where(np.arange(257) % 2, -1.0, 1.0)
    sign[[0, -1]] = 0
    x, y = np.concatenate([np.zeros(256), x]), np.zeros(len(x) + 1024)
    for i in range(0, len(x) - 511, 512):
        y[i:i + 512] += np.fft.irfft(sign * np.abs(np.fft.rfft(x[i:i + 512] * w))) * w
    return y[256:]


def firmware_robot(x, reduction_db=0):
    dll.host_noise_init()
    y = np.array(x[:len(x) // BLOCK * BLOCK], np.float32)
    for i in range(0, len(y), BLOCK):
        dll.host_robot_run(y[i:].ctypes.data, 10 ** (-reduction_db / 20), 1)
    return y.astype(float)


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

# Quiet enough not to fill the 16-bit echo memory
x = 0.01 * voice
for name, effect, ref in (("deep", DEEP, pitched(x, 0.75)), ("high", HIGH, pitched(x, 1.4)), ("radio", RADIO, radio(x)), ("cave", CAVE, cave(x))):
    check(f"{name}: difference to NumPy (relative)", np.abs(firmware(x, effect) - ref).max() / np.abs(ref).max(), high=1e-3)
y, ref = firmware_robot(x), robot(x)
part = slice(30 * 256, len(y) - 1024)
check("robot: difference to NumPy (relative)", np.abs(y[part] - np.concatenate([np.zeros(512), ref])[part]).max() / np.abs(ref).max(), high=1e-3)

for name, effect, ratio in (("deep", DEEP, 0.75), ("high", HIGH, 1.4)):
    z = np.abs(np.fft.rfft(firmware(0.01 * np.sin(2 * np.pi * 480 * t), effect)[-FS:] * np.hanning(FS))) ** 2
    check(f"{name}: 480 Hz becomes (Hz)", np.average(np.arange(100, 2000), weights=z[100:2000]), low=480 * ratio * 0.98, high=480 * ratio * 1.02)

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

for name, effect in (("deep", DEEP), ("high", HIGH), ("radio", RADIO), ("cave", CAVE), ("robot", ROBOT)):
    for level in (-40, -20):
        x = 10 ** (level / 20) * voice
        y = firmware_robot(x)[6144:] if effect == ROBOT else firmware(x, effect)
        # Loud speech is made quieter by the distortion of the radio, on purpose
        check(f"{name}, speech at {level} dBFS: change of level (dB)", db(y) - db(x), low=-14 if effect == RADIO else -6, high=6)
        print(f"     peak {np.abs(y).max() / np.abs(x).max():.2f} of the peak before")
    y = np.concatenate([0.02 * voice, np.zeros(14 * FS)])
    y = firmware_robot(y) if effect == ROBOT else firmware(y, effect)
    check(f"{name}: silent after speech", np.abs(y[-FS // 2:]).max(), high=1e-5 if effect == CAVE else 1e-7)

y = firmware(np.concatenate([0.02 * voice, np.zeros(FS)]), ANONYMOUS)
check("silent after speech", np.abs(y[-FS // 2:]).max(), high=1e-7)

# Switching must not click: no steps bigger than the steady effect has
tone = 0.02 * np.sin(2 * np.pi * 200 * t)
steady = np.abs(np.diff(firmware(tone, ANONYMOUS)[FS:], 2)).max()
plan = np.random.default_rng(1).integers(0, 2, len(tone) // BLOCK // 8).repeat(8)
check("click when switching (1 = none)", np.abs(np.diff(firmware(tone[:len(plan) * BLOCK], plan), 2)).max() / steady, high=2)
steady = max(np.abs(np.diff(firmware(tone, e)[FS:], 2)).max() for e in (ANONYMOUS, DEEP, HIGH, RADIO, CAVE))
plan = np.random.default_rng(2).integers(0, 7, len(tone) // BLOCK // 8).repeat(8)
check("click when switching between all effects (1 = none)", np.abs(np.diff(firmware(tone[:len(plan) * BLOCK], plan), 2)).max() / steady, high=2)
# Nothing from before is heard after switching on again
firmware(tone, CAVE)
firmware(np.zeros(FS), NORMAL, fresh=False)
check("cave: nothing old is heard later", np.abs(firmware(np.zeros(FS), CAVE, fresh=False)).max(), high=0)
firmware(tone, ANONYMOUS)
firmware(np.zeros(FS), NORMAL, fresh=False)
check("nothing old is heard later", np.abs(firmware(np.zeros(FS), ANONYMOUS, fresh=False)).max(), high=0)

print("FAILED" if failures else "ALL PASSED")
sys.exit(bool(failures))
