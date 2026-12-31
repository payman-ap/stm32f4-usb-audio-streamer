/* Stereo sound output to a PCM5102 DAC on PB14, on the same clocks as the microphones. */
#ifndef AUDIO_OUT_H
#define AUDIO_OUT_H

#include "stm32f4xx_hal.h"

#define AUDIO_OUT_RING_FRAMES 1024U /* must equal MIC_RING_FRAMES: both DMAs run in step */

/* Sets up the pin and the DMA. Call from HAL_I2S_MspInit. Returns 0 on success. */
int audio_out_init(I2S_HandleTypeDef *h);

/* The buffer to hand to the I2S driver. */
uint16_t *audio_out_buffer(void);

/* Fills one half (0 or 1) of the ring buffer while the other half is playing. */
void audio_out_fill(uint32_t half);

#endif
