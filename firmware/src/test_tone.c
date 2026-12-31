#include "test_tone.h"
#include <math.h>

#define FS_HZ         48000U
#define SINE_STEPS    96U   /* one period of 500 Hz */
#define LEVEL         0.01f
#define FADE_FRAMES   480U  /* 10 ms, avoids clicks */
#define ROUND_FRAMES  (2U * FS_HZ)

static float sine[SINE_STEPS];
static uint32_t frame;

void test_tone_init(void)
{
  for (uint32_t i = 0; i < SINE_STEPS; i++) sine[i] = LEVEL * sinf(6.2831853f * (float)i / SINE_STEPS);
}

void test_tone_restart(void) { frame = 0; }

/* Loudness of a beep that starts at `start`: 0 to 1, with a fade at both ends */
static float beep(uint32_t start, uint32_t length)
{
  if (frame < start || frame >= start + length) return 0.0f;
  uint32_t from_start = frame - start;
  uint32_t to_end = start + length - 1U - frame;
  uint32_t edge = from_start < to_end ? from_start : to_end;
  return edge >= FADE_FRAMES ? 1.0f : (float)edge / FADE_FRAMES;
}

void test_tone_next(float *left, float *right)
{
  *left = beep(0, FS_HZ * 4 / 10) * sine[frame % SINE_STEPS];
  *right = (beep(FS_HZ * 8 / 10, FS_HZ / 5) + beep(FS_HZ * 12 / 10, FS_HZ / 5)) * sine[3U * frame % SINE_STEPS];
  if (++frame == ROUND_FRAMES) frame = 0;
}
