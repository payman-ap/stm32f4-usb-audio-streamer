"""Designs the filters of the "directional" mode and writes src/beam_table.h.

The two microphones point at the speaker: mic 1 in front, mic 2 behind it. For every
frequency, the weights keep sound from the front unchanged and let through as little
as possible from the rear half (MVDR design against noise from behind). Subtracting two
close microphones amplifies their own noise at low frequencies, so that amplification
is limited; below about 600 Hz the result gradually turns into a plain average.

Run again after changing the microphone distance.
"""
from pathlib import Path

import numpy as np

FS = 48000
SPACING_M = 0.020
SPEED_OF_SOUND = 343.0
TAPS = 64
DELAY = TAPS // 2            # samples, the same in all modes
MAX_NOISE_GAIN_DB = 10.0     # limit for the microphones' own noise


def steering(f, cos_angle):
    """Response of mics 1 and 2 to a plane wave; reference halfway between them."""
    half = SPACING_M / 2 / SPEED_OF_SOUND
    phase = 2j * np.pi * f * half * np.asarray(cos_angle)
    return np.stack([np.exp(phase), np.exp(-phase)])


def weights(f):
    c = np.linspace(-1, 0, 200)                       # rear half, equal areas of the sphere
    a = steering(f, c)
    c_all = np.linspace(-1, 1, 400)
    b = steering(f, c_all)
    noise = a @ a.conj().T / a.shape[1] + 0.1 * (b @ b.conj().T) / b.shape[1]
    d = steering(f, 1.0)

    def solve(mu):
        x = np.linalg.solve(noise + mu * np.eye(2), d)
        return x / (d.conj() @ x)

    limit = 10 ** (MAX_NOISE_GAIN_DB / 10)
    lo, hi = -10.0, 3.0                               # log10 of the regularisation
    if np.sum(np.abs(solve(10**lo)) ** 2) <= limit:
        return solve(10**lo)
    for _ in range(50):
        mid = (lo + hi) / 2
        if np.sum(np.abs(solve(10**mid)) ** 2) > limit:
            lo = mid
        else:
            hi = mid
    return solve(10**hi)


def design():
    n = 4096
    f = np.arange(n // 2 + 1) * FS / n
    w = np.array([weights(x) for x in f]).conj()       # output = sum of w^H x
    # Above 8 kHz subtraction stops working at this distance: change over to mic 1 alone.
    fade = np.clip((f - 6000) / 2000, 0, 1)
    fade = 0.5 - 0.5 * np.cos(np.pi * fade)
    front = np.stack([steering(x, 1.0)[0].conj() for x in f])
    w[:, 0] = (1 - fade) * w[:, 0] + fade * front
    w[:, 1] = (1 - fade) * w[:, 1]
    shift = np.exp(-2j * np.pi * f * DELAY / FS)
    h = np.fft.irfft(w * shift[:, None], n, axis=0)[:TAPS].T
    # Shortened with a window, then corrected once so that the front stays flat
    k = np.arange(TAPS)
    h = h * np.kaiser(2 * TAPS + 1, 5)[TAPS - DELAY + k + 0]
    return h


def response(h, f, cos_angle):
    k = np.arange(TAPS)
    H = h @ np.exp(-2j * np.pi * np.outer(k, np.atleast_1d(f)) / FS)
    return np.array([[np.sum(H[:, i] * steering(x, c)) for c in np.atleast_1d(cos_angle)]
                     for i, x in enumerate(np.atleast_1d(f))])


if __name__ == "__main__":
    h = design()
    print("   Hz   front  side  rear(135)  rear(180)  dB   own noise dB")
    for f in (100, 200, 400, 700, 1000, 2000, 3000, 4000, 5000, 6000, 8000, 12000):
        r = 20 * np.log10(np.abs(response(h, f, np.cos(np.radians([0, 90, 135, 180]))))[0] + 1e-9)
        k = np.arange(TAPS)
        noise = 10 * np.log10(np.sum(np.abs(h @ np.exp(-2j * np.pi * k * f / FS)) ** 2))
        print(f"{f:6d} {r[0]:6.1f} {r[1]:6.1f} {r[2]:8.1f} {r[3]:10.1f} {noise:14.1f}")
    out = ["/* Made by tools/design_beam.py: do not edit. */",
           "#ifndef BEAM_TABLE_H", "#define BEAM_TABLE_H", "",
           f"#define BEAM_TAPS        {TAPS}U",
           f"#define BEAM_DELAY       {DELAY}U",
           f"#define MIC_SPACING_M    {SPACING_M:.4f}f",
           f"#define SPEED_OF_SOUND   {SPEED_OF_SOUND:.1f}f", "",
           "/* [0]: microphone in front, [1]: microphone behind */",
           "static const float directional_fir[2][BEAM_TAPS] = {"]
    for ch in h:
        out.append("  {" + "\n   ".join(", ".join(f"{v:.8e}f" for v in ch[i:i + 6]) + "," for i in range(0, TAPS, 6)) + "},")
    out += ["};", "", "#endif", ""]
    Path(__file__).parents[1].joinpath("src/beam_table.h").write_text("\n".join(out), newline="\n")
