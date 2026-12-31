/* Two INMP441 microphones on I2S2, recorded continuously into a ring buffer. */
#ifndef MIC_INPUT_H
#define MIC_INPUT_H

#include <stdint.h>

#define MIC_SAMPLE_RATE_HZ    48000U
#define MIC_CHANNELS          2U
#define MIC_BYTES_PER_SAMPLE  3U    /* 24-bit signed, little-endian */
#define MIC_BYTES_PER_FRAME   (MIC_CHANNELS * MIC_BYTES_PER_SAMPLE)
#define MIC_RING_FRAMES       1024U /* 21 ms; must be a power of two */

/* Starts the clocks and the recording. Returns 0 on success. */
int mic_start(void);

/* Total frames recorded since the start (wraps at 2^32).
 * Call only from interrupts at MIC_IRQ_PRIORITY, so that calls cannot interrupt each other. */
#define MIC_IRQ_PRIORITY 6U
uint32_t mic_frames_captured(void);

/* Copies frames [first_frame, first_frame + frames) as interleaved left/right samples.
 * The frames must still be in the ring buffer. */
void mic_copy(uint8_t *dst, uint32_t first_frame, uint32_t frames);

#endif
