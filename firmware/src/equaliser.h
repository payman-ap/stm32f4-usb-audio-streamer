/* Equaliser: EQ_BANDS bell filters, one octave apart. One channel, 48 kHz, float, plain C.
 * No delay. A band at 0 dB costs nothing. */
#ifndef EQUALISER_H
#define EQUALISER_H

#define EQ_BLOCK  128U /* samples per call */
#define EQ_BANDS  9U
#define EQ_MAX_DB 12
#define EQ_Q      1.41f /* about one octave wide */
#define EQ_BAND_HZ {62.5f, 125.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 8000.0f, 16000.0f}

void equaliser_init(void);

/* What equaliser_run needs for a gain in dB. Slow: not for the sound processing. */
float equaliser_target(float gain_db);

/* Changes x in place. targets: one per band. The bands move there by 0.25 dB per call (94 dB
 * per second), so that nothing clicks. */
void equaliser_run(float *x, const float targets[EQ_BANDS]);

#endif
