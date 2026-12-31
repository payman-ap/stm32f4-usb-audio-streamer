/* Voice effects. One channel, 48 kHz, float, plain C. */
#ifndef VOICE_FX_H
#define VOICE_FX_H

#define VOICE_BLOCK 128U /* samples per call */

typedef enum
{
  VOICE_NORMAL,
  VOICE_ANONYMOUS, /* three lower copies, distorted, with a short metallic echo */
  VOICE_COUNT
} voice_effect_t;

void voice_fx_init(void);

/* Changes x in place; VOICE_NORMAL leaves it as it is. A new effect fades in over one block.
 * Anonymous delays the voice by up to 25 ms, 13 ms on average. */
void voice_fx_run(float *x, voice_effect_t effect);

#endif
