/* Voice effects. One channel, 48 kHz, float, plain C. */
#ifndef VOICE_FX_H
#define VOICE_FX_H

#define VOICE_BLOCK 128U /* samples per call */

typedef enum
{
  VOICE_NORMAL,
  VOICE_ANONYMOUS, /* three lower copies, distorted, with a short metallic echo */
  VOICE_DEEP,      /* 25 % lower */
  VOICE_HIGH,      /* 40 % higher */
  VOICE_ROBOT,     /* always the same pitch, 94 Hz; made by noise_reduction.c */
  VOICE_RADIO,     /* 300 to 3400 Hz with distortion */
  VOICE_CAVE,      /* repeating echoes that get duller */
  VOICE_COUNT
} voice_effect_t;

void voice_fx_init(void);

/* Changes x in place; VOICE_NORMAL and VOICE_ROBOT leave it as it is. A new effect fades in
 * over one block, after the old one has faded out. Deep, High and Anonymous delay the voice
 * by up to 25 ms, 13 ms on average. */
void voice_fx_run(float *x, voice_effect_t effect);

#endif
