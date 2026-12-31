#include "soundboard.h"

#include <math.h>
#include <stddef.h>

/* Interpolation filter: windowed sinc, TAPS stored samples per output sample */
#define TAPS       12U /* a multiple of 4 */
#define FACTOR_MAX 4U
static float taps[2][FACTOR_MAX][TAPS]; /* for factor 3 and 4 */

static struct
{
  uint32_t request; /* the one being played */
  const sound_t *sound;
  uint32_t next; /* stored sample to decode */
  uint32_t part; /* output samples since the last decoded one */
  int32_t value, index;
  float past[2U * TAPS]; /* the last TAPS samples, twice, so they are always in one piece */
  uint32_t past_pos;
} player;

/* One word, so that it is never seen half changed: a counter, and in the lowest 8 bits the
 * sound + 1. The counter makes the same sound start again. */
static volatile uint32_t request;
static volatile uint32_t finished; /* last request that played to the end */

void soundboard_init(void)
{
  player.sound = NULL;
  player.request = request = finished = 0;
  for (uint32_t f = 3; f <= FACTOR_MAX; f++) {
    for (uint32_t p = 0; p < f; p++) {
      float *h = taps[f - 3U][p];
      float sum = 0.0f;
      for (uint32_t k = 0; k < TAPS; k++) {
        /* Distance to the wanted moment in stored samples; k = 0 is the oldest */
        const float d = (float)k - 5.0f - (float)p / (float)f;
        const float a = 3.14159265f * d * 0.92f;
        const float w = cosf(3.14159265f * d / (float)TAPS);
        h[k] = (fabsf(a) < 1e-4f ? 1.0f : sinf(a) / a) * w * w;
        sum += h[k];
      }
      for (uint32_t k = 0; k < TAPS; k++) h[k] /= sum;
    }
  }
}

void soundboard_play(int sound)
{
  const uint32_t count = (request >> 8) + 1U;
  request = count << 8 | (sound < 0 || (uint32_t)sound >= sound_count ? 0U : (uint32_t)sound + 1U);
}

int soundboard_playing(float *progress)
{
  const uint32_t now = request;
  const int sound = (int)(now & 0xFFU) - 1;
  *progress = 0.0f;
  if (sound < 0 || finished == now) return -1;
  if (player.request == now) *progress = fminf((float)player.next / (float)sounds[sound].samples, 1.0f);
  return sound;
}

static float decode(void)
{
  static const int16_t steps[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
    118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767};
  static const int8_t change[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
  const uint32_t code = player.sound->data[player.next / 2U] >> (4U * (player.next % 2U)) & 15U;
  const int32_t step = steps[player.index];
  int32_t d = step >> 3;
  if (code & 4U) d += step;
  if (code & 2U) d += step >> 1;
  if (code & 1U) d += step >> 2;
  int32_t v = player.value + (code & 8U ? -d : d);
  player.value = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
  v = player.index + change[code & 7U];
  player.index = v < 0 ? 0 : v > 88 ? 88 : v;
  return (float)player.value * (1.0f / 32768.0f);
}

static void next_sample(void)
{
  const float x = player.next < player.sound->samples ? decode() : 0.0f;
  player.past[player.past_pos] = player.past[player.past_pos + TAPS] = x;
  player.past_pos = player.past_pos + 1U == TAPS ? 0U : player.past_pos + 1U;
  player.next++;
}

static void render(float *y, uint32_t samples)
{
  const uint32_t factor = player.sound->factor;
  uint32_t part = player.part;
  const float *x = &player.past[player.past_pos];
  for (uint32_t i = 0; i < samples; i++) {
    if (part == 0U) {
      next_sample();
      x = &player.past[player.past_pos];
    }
    const float *h = taps[factor - 3U][part];
    /* Several sums at a time: the processor needs a few cycles until a sum can be used again */
    float a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f;
    for (uint32_t k = 0; k < TAPS; k += 4U) {
      a += h[k] * x[k];
      b += h[k + 1U] * x[k + 1U];
      c += h[k + 2U] * x[k + 2U];
      d += h[k + 3U] * x[k + 3U];
    }
    y[i] = a + b + (c + d);
    if (++part == factor) part = 0;
  }
  player.part = part;
}

bool soundboard_run(float *y, uint32_t samples)
{
  const uint32_t now = request;
  const bool change = now != player.request;
  const bool active = player.sound != NULL;
  if (active) {
    render(y, samples);
    if (change) for (uint32_t i = 0; i < samples; i++) y[i] *= 1.0f - (float)(i + 1U) / (float)samples;
    /* The filter needs samples after the wanted moment, so the sound ends TAPS later */
    if (player.next >= player.sound->samples + TAPS) {
      player.sound = NULL;
      finished = player.request;
    }
  }
  if (change) { /* the new sound starts with the next call */
    const uint32_t sound = now & 0xFFU;
    player.next = player.part = player.past_pos = 0;
    player.value = player.index = 0;
    for (uint32_t k = 0; k < 2U * TAPS; k++) player.past[k] = 0.0f;
    player.request = now;
    player.sound = sound > 0U ? &sounds[sound - 1U] : NULL;
  }
  return active;
}
