#include "voice_fx.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#define N    VOICE_BLOCK
#define LINE 2048U /* power of two, more than PITCH_SPAN + N + 3 */
#define ROOM 432U  /* 9 ms */

static float line[LINE]; /* the last samples of the voice */
static uint32_t line_pos;

static float room[ROOM];
static uint32_t room_pos;

/* Pitch change with two read positions that move through the delay line. Each one fades out
 * before it jumps back, while the other one is at full level. */
#define PITCH_SPAN 1200.0f /* 25 ms */
typedef struct
{
  uint32_t phase; /* 2^32 = one trip through the span; the overflow is the jump back */
  float last;
} copy_t;
static copy_t copies[3];

typedef struct
{
  float b0, b1, b2, a1, a2;
} section_t;
/* scipy.signal.butter(2, 80, 'high', fs=48000) and butter(2, 4500, fs=48000) */
static const section_t high_pass = {0.992622543f, -1.985245086f, 0.992622543f, -1.985190658f, 0.985299513f};
static const section_t low_pass = {0.060498508f, 0.120997015f, 0.060498508f, -1.193913368f, 0.435907398f};
static float high_state[2], low_state[2];

static voice_effect_t current;

static void clear(void)
{
  for (unsigned n = 0; n < LINE; n++) line[n] = 0.0f;
  for (unsigned n = 0; n < ROOM; n++) room[n] = 0.0f;
  for (unsigned i = 0; i < 3U; i++) copies[i] = (copy_t){0U, 0.0f};
  for (unsigned i = 0; i < 2U; i++) high_state[i] = low_state[i] = 0.0f;
  line_pos = room_pos = 0;
}

void voice_fx_init(void)
{
  clear();
  current = VOICE_NORMAL;
}

/* Smooth change from 0 to 1 over one block */
static float fade(unsigned n)
{
  const float w = (float)(n + 1U) / (float)N;
  return w * w * (3.0f - 2.0f * w);
}

static inline float filter(const section_t *s, float x, float *z)
{
  const float y = s->b0 * x + z[0];
  z[0] = s->b1 * x - s->a1 * y + z[1];
  z[1] = s->b2 * x - s->a2 * y;
  return y;
}

static inline float line_between(uint32_t newest, float delay)
{
  const uint32_t whole = (uint32_t)delay;
  const float a = line[(newest - whole) % LINE], b = line[(newest - whole - 1U) % LINE];
  return a + (delay - (float)whole) * (b - a);
}

/* Movement of the read positions per two samples, for a frequency ratio below 1 */
#define PITCH_STEP(ratio) ((uint32_t)(2.0 * (1.0 - (ratio)) / (double)PITCH_SPAN * 4294967296.0))

/* Adds a copy with another pitch to y; the block is already in the delay line. Only every
 * second sample is calculated, the others are interpolated: the result needs a low-pass
 * well below 12 kHz. */
static void add_pitched(float *y, float gain, uint32_t step, copy_t *c)
{
  const float to_delay = PITCH_SPAN / 4294967296.0f, to_fade = 1.0f / 2147483648.0f;
  const uint32_t start = line_pos - N;
  uint32_t phase = c->phase;
  float last = c->last;
  for (unsigned n = 1; n < N; n += 2U) {
    phase += step;
    const float w = fabsf((float)(int32_t)phase) * to_fade; /* 0 at the jump, 1 half-way */
    const float first = line_between(start + n, 2.0f + (float)phase * to_delay);
    const float second = line_between(start + n, 2.0f + (float)(phase + 0x80000000U) * to_delay);
    const float v = gain * (second + w * (first - second));
    y[n - 1U] += 0.5f * (last + v);
    y[n] += v;
    last = v;
  }
  c->phase = phase;
  c->last = last;
}

static void anonymous(const float *x, float *y, bool starting)
{
  for (unsigned n = 0; n < N; n++) {
    line[(line_pos + n) % LINE] = starting ? x[n] * fade(n) : x[n];
    y[n] = 0.0f;
  }
  line_pos += N;

  /* The voice 30 % lower, the same slightly out of tune, and an octave lower */
  add_pitched(y, 1.0f, PITCH_STEP(0.70), &copies[0]);
  add_pitched(y, 0.7f, PITCH_STEP(0.735), &copies[1]);
  add_pitched(y, 0.6f, PITCH_STEP(0.50), &copies[2]);

  for (unsigned n = 0; n < N; n++) {
    const float v = 12.0f * filter(&high_pass, y[n], high_state);
    const float dirty = 0.1f * v / (1.0f + fabsf(v)); /* soft clipping */
    /* A short echo that repeats: the sound of a small hard room */
    const float echo = dirty + 0.42f * room[room_pos];
    room[room_pos] = echo;
    if (++room_pos == ROOM) room_pos = 0;
    y[n] = filter(&low_pass, echo, low_state);
  }
}

void voice_fx_run(float *x, voice_effect_t effect)
{
  static float y[N];
  const bool change = effect != current;
  if (effect == VOICE_NORMAL && !change) return;

  if (change && effect == VOICE_ANONYMOUS) clear();
  anonymous(x, y, change && effect == VOICE_ANONYMOUS);

  if (!change) {
    for (unsigned n = 0; n < N; n++) x[n] = y[n];
  } else {
    for (unsigned n = 0; n < N; n++) {
      const float w = effect == VOICE_NORMAL ? 1.0f - fade(n) : fade(n);
      x[n] += w * (y[n] - x[n]);
    }
  }
  current = effect;
}
