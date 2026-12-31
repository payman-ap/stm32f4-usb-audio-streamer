/* Two microphones in, one channel out. Plain C without hardware access, so that
 * test/test_dsp.py can check the same code on the PC.
 *
 * 48 kHz, float, full scale = 1. Blocks of DSP_BLOCK frames. Order:
 *   1. 80 Hz high-pass on each microphone (2nd-order Butterworth)
 *   2. gain correction for mic 2, so that both are equally sensitive
 *   3. one FIR filter per microphone; their sum is the selected mode
 *   4. noise reduction (noise_reduction.c), if it is on
 *   5. voice effect (voice_fx.c), if one is chosen
 *   6. equaliser (equaliser.c)
 *   7. gain, mute, other sound, and a peak limiter at -1 dBFS
 *
 * The modes only differ in the filter coefficients, so all delay the sound by BEAM_DELAY
 * samples (0.67 ms); the noise reduction adds NOISE_DELAY. Changes fade over one block,
 * which takes longer to compute. */
#ifndef MIC_DSP_H
#define MIC_DSP_H

#include "equaliser.h"
#include "voice_fx.h"

#include <stdbool.h>

#define DSP_FS_HZ  48000.0f
#define DSP_BLOCK  128U /* frames; a multiple of 4 */

typedef enum
{
  MIC_MODE_1,           /* microphone 1 only */
  MIC_MODE_2,           /* microphone 2 only */
  MIC_MODE_BEAM,        /* delay-and-sum, steered to angle_deg */
  MIC_MODE_DIRECTIONAL, /* lowers sound from behind, see tools/design_beam.py */
  MIC_MODES
} mic_mode_t;

typedef struct
{
  mic_mode_t mode;
  float angle_deg;  /* beam: 0 = straight ahead, 90 = from the side of mic 1, -90 = mic 2 */
  bool front_mic_2; /* directional: mic 2 points at the speaker instead of mic 1 */
  float trim_db;    /* added to mic 2 */
  float noise_db;   /* how far noise may be lowered; 0 = noise reduction off */
  voice_effect_t voice;
  float gain_db;    /* output */
  bool mute;
  float eq_db[EQ_BANDS]; /* equaliser */
} mic_config_t;

/* Mean power (not dB) of the last block, and the gain of the limiter (1 = not active) */
typedef struct
{
  float mic_power[2]; /* after high-pass and correction */
  float out_power;
  float limiter_gain;
} mic_levels_t;

void mic_dsp_init(void);

/* Prepares new settings; the next mic_dsp_run uses them. May be interrupted by
 * mic_dsp_run. Returns false, and changes nothing, if the previous change is still
 * waiting: try again later. */
bool mic_dsp_configure(const mic_config_t *config);

/* mic1, mic2: DSP_BLOCK samples each, changed in place. out: DSP_BLOCK samples.
 * extra: DSP_BLOCK samples of other sound, mixed in before the limiter and heard even while
 * muted, or NULL. */
void mic_dsp_run(float *mic1, float *mic2, float *out, const float *extra, mic_levels_t *levels);

#endif
