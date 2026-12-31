/* Sound in and out: two INMP441 microphones and a PCM5102 DAC on I2S2.
 *
 * The DMA fills blocks of 128 frames (2.7 ms). Each block is processed in the PendSV
 * interrupt, which USB may interrupt, and ends up in a ring buffer for USB. */
#ifndef AUDIO_IO_H
#define AUDIO_IO_H

#include <stdint.h>

#define AUDIO_FS_HZ            48000U
#define AUDIO_BLOCK_FRAMES     128U
#define AUDIO_RING_FRAMES      1024U /* processed sound for USB, 21 ms; a power of two */
#define AUDIO_BYTES_PER_FRAME  3U    /* one channel, 24-bit signed, little-endian */

#define PLAY_BYTES_PER_FRAME   6U    /* PC sound: left and right, 24-bit signed, little-endian */
#define PLAY_TARGET            256U  /* frames of PC sound kept waiting, 5.3 ms */

#define AUDIO_IRQ_PRIORITY  6U  /* DMA and USB: same level, so they cannot interrupt each other */
#define AUDIO_DSP_PRIORITY  14U

/* Values of SET_TEST */
enum { TEST_OFF, TEST_COUNTER, TEST_TONE, TEST_LOOP_LEFT, TEST_LOOP_RIGHT };

/* Starts the clocks, the recording and the playback. Returns 0 on success. */
int audio_start(void);

/* Frames recorded since the start, and frames ready for audio_copy; both wrap at 2^32.
 * Call audio_frames_captured only from interrupts at AUDIO_IRQ_PRIORITY. */
uint32_t audio_frames_captured(void);
uint32_t audio_frames_ready(void);

/* Copies processed frames for USB. They must be ready and not older than the ring buffer. */
void audio_copy(uint8_t *dst, uint32_t first_frame, uint32_t frames);

/* Sound from the PC. Call these only from interrupts at AUDIO_IRQ_PRIORITY. */
void audio_play_start(void);
void audio_play_stop(void); /* what is waiting is still played */
void audio_play_write(const uint8_t *data, uint32_t frames);
uint32_t audio_play_feedback(void); /* wanted frames per millisecond, times 2^14 */

/* Main loop: volume of the PC sound, 0 to 1. Changes fade over one block. */
void audio_play_set_gain(float gain);

/* Smoothed over about 0.3 s, except the peak, which restarts with every call. Main loop only. */
typedef struct
{
  float mic_power[2], out_power; /* mean power, full scale = 1 */
  float limiter_gain;            /* 1 = not active */
  float load, peak_load;         /* time for one block: 1 = the whole 2.7 ms */
  float play_power[2];           /* PC sound, after the volume */
  uint32_t play_waiting;         /* frames */
  uint32_t play_dropouts;
  uint32_t late_blocks;          /* blocks lost because processing took too long */
} audio_stats_t;
void audio_get_stats(audio_stats_t *stats);

#endif
