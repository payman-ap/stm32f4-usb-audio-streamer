"""Writes src/noise_table.h: two functions of the noise reduction that are too slow to
calculate on the board. See src/noise_reduction.c."""
from pathlib import Path

import numpy as np
from scipy.special import exp1

STEPS = 16  # table entries per unit
LSA_MAX, SPEECH_MAX = 8, 16
PRIOR = 10 ** 1.5  # signal-to-noise ratio assumed where there is speech: 15 dB


def lsa(v):
    """sqrt(v) * exp(E1(v) / 2); the factor sqrt(v) keeps it finite at 0."""
    v = np.asarray(v, float)
    return np.where(v > 0, np.sqrt(v) * np.exp(0.5 * exp1(np.maximum(v, 1e-30))), np.exp(-0.5 * np.euler_gamma))


def speech(gamma):
    """Probability of speech in a bin whose power is gamma times the noise power."""
    return 1 / (1 + (1 + PRIOR) * np.exp(-np.asarray(gamma) * PRIOR / (1 + PRIOR)))


def c_table(name, comment, values):
    rows = [", ".join(f"{v:.8f}f" for v in values[i:i + 8]) for i in range(0, len(values), 8)]
    return f"/* {comment} */\nstatic float {name}[{len(values)}] = {{\n  " + ",\n  ".join(rows) + "};\n"


if __name__ == "__main__":
    text = "/* Made by tools/make_noise_tables.py, do not edit. Not const: RAM is faster than flash. */\n#ifndef NOISE_TABLE_H\n#define NOISE_TABLE_H\n\n"
    text += f"#define TABLE_STEPS {STEPS}U /* entries per unit */\n#define LSA_MAX {LSA_MAX}.0f\n#define SPEECH_MAX {SPEECH_MAX}.0f\n\n"
    # One more entry than needed, for the interpolation at the end
    text += c_table("lsa_table", "sqrt(v) * exp(E1(v) / 2), v = 0 to LSA_MAX", lsa(np.arange(LSA_MAX * STEPS + 2) / STEPS))
    text += c_table("speech_table", "probability of speech for power / noise = 0 to SPEECH_MAX",
                    speech(np.arange(SPEECH_MAX * STEPS + 2) / STEPS))
    text += "\n#endif\n"
    (Path(__file__).parents[1] / "src" / "noise_table.h").write_text(text, newline="\n")
