/* Lowers steady background noise, such as fans, hiss and hum. One channel, 48 kHz, float.
 * Plain C (with ARM's CMSIS-DSP for the FFT, which also runs on the PC).
 *
 * Every 256 samples, the last 512 are split into frequency bands. For each one it learns the
 * noise level while nobody speaks, and lowers it by the gain that is the best estimate of
 * the voice (log-spectral amplitude, Ephraim and Malah 1985; noise estimate after Gerkmann
 * and Hendriks 2012). Delay: NOISE_DELAY samples while it is on, none while it is off. */
#ifndef NOISE_REDUCTION_H
#define NOISE_REDUCTION_H

#include <stdbool.h>

#define NOISE_BLOCK 128U /* samples per call */
#define NOISE_DELAY 512U /* 10.7 ms */

void noise_reduction_init(void);

/* Changes x in place. robot: gives the voice a constant pitch, by one pulse with the
 * spectrum of the voice every 512 samples; also works without noise reduction.
 * floor: how far noise may be lowered, as a factor: 0.1 = 20 dB,
 * 1 = off. Switching on takes 0.13 s, in which it learns the noise. */
void noise_reduction_run(float *x, float floor, bool robot);

/* True if the next call is the longer one of two: a bad moment for other extra work. */
bool noise_reduction_busy_next(void);

#endif
