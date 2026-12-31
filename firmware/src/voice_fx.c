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
/* The same for 300 and 3400 Hz */
static const section_t radio_high = {0.972613898f, -1.945227797f, 0.972613898f, -1.944477658f, 0.945977936f};
static const section_t radio_low = {0.037340318f, 0.074680637f, 0.037340318f, -1.383890375f, 0.533251649f};
static float high_state[2], low_state[2];

/* Echoes of the cave, 341 ms. 16 bits to save memory: at 1/4 of full scale it is full, which
 * is loud before the gain, and its noise is at -110 dBFS. All delays are whole blocks. */
#define ECHO       16384U
#define ECHO_SCALE 131068.0f
static int16_t echoes[ECHO];
static uint32_t echo_pos, echo_filled;
static float echo_low;

static voice_effect_t current; /* never VOICE_ROBOT */

static void clear(void)
{
  for (unsigned n = 0; n < LINE; n++) line[n] = 0.0f;
  for (unsigned n = 0; n < ROOM; n++) room[n] = 0.0f;
  for (unsigned i = 0; i < 3U; i++) copies[i] = (copy_t){0U, 0.0f};
  for (unsigned i = 0; i < 2U; i++) high_state[i] = low_state[i] = 0.0f;
  line_pos = room_pos = 0;
  echo_filled = 0; /* takes less time than clearing the echoes */
  echo_low = 0.0f;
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

/* Movement of the read positions per sample for a frequency ratio */
#define PITCH_STEP(ratio) ((uint32_t)(int32_t)((1.0 - (ratio)) / (double)PITCH_SPAN * 4294967296.0))

static void line_write(const float *x)
{
  for (unsigned n = 0; n < N; n++) line[(line_pos + n) % LINE] = x[n];
  line_pos += N;
}

static const float to_delay = PITCH_SPAN / 4294967296.0f, to_fade = 1.0f / 2147483648.0f;

static inline float pitched(uint32_t newest, uint32_t phase)
{
  const float w = fabsf((float)(int32_t)phase) * to_fade; /* 0 at the jump, 1 half-way */
  const float first = line_between(newest, 2.0f + (float)phase * to_delay);
  const float second = line_between(newest, 2.0f + (float)(phase + 0x80000000U) * to_delay);
  return second + w * (first - second);
}

static void change_pitch(const float *x, float *y, uint32_t step)
{
  line_write(x);
  const uint32_t start = line_pos - N;
  uint32_t phase = copies[0].phase;
  for (unsigned n = 0; n < N; n++) {
    phase += step;
    y[n] = pitched(start + n, phase);
  }
  copies[0].phase = phase;
}

/* Adds a copy with another pitch to y; the block is already in the delay line. Only every
 * second sample is calculated, the others are interpolated: the result needs a low-pass
 * well below 12 kHz. */
static void add_pitched(float *y, float gain, uint32_t step, copy_t *c)
{
  const uint32_t start = line_pos - N;
  uint32_t phase = c->phase;
  float last = c->last;
  for (unsigned n = 1; n < N; n += 2U) {
    phase += 2U * step;
    const float v = gain * pitched(start + n, phase);
    y[n - 1U] += 0.5f * (last + v);
    y[n] += v;
    last = v;
  }
  c->phase = phase;
  c->last = last;
}

static inline float soft_clip(float x) { return x / (1.0f + fabsf(x)); }

static void anonymous(const float *x, float *y)
{
  line_write(x);
  for (unsigned n = 0; n < N; n++) y[n] = 0.0f;

  /* The voice 30 % lower, the same slightly out of tune, and an octave lower */
  add_pitched(y, 1.0f, PITCH_STEP(0.70), &copies[0]);
  add_pitched(y, 0.7f, PITCH_STEP(0.735), &copies[1]);
  add_pitched(y, 0.6f, PITCH_STEP(0.50), &copies[2]);

  for (unsigned n = 0; n < N; n++) {
    const float dirty = 0.1f * soft_clip(12.0f * filter(&high_pass, y[n], high_state));
    /* A short echo that repeats: the sound of a small hard room */
    const float echo = dirty + 0.42f * room[room_pos];
    room[room_pos] = echo;
    if (++room_pos == ROOM) room_pos = 0;
    y[n] = filter(&low_pass, echo, low_state);
  }
}

/* Narrow band and distortion */
static void radio(const float *x, float *y)
{
  for (unsigned n = 0; n < N; n++) {
    const float v = filter(&radio_high, x[n], high_state);
    y[n] = filter(&radio_low, 0.06f * soft_clip(40.0f * v), low_state);
  }
}

/* The block of `delay` samples ago; silence if that was before the effect started */
static const int16_t *echo_block(uint32_t delay)
{
  static const int16_t silence[N];
  return delay <= echo_filled ? &echoes[(echo_pos - delay) % ECHO] : silence;
}

static void cave(const float *x, float *y)
{
  /* First reflections of the walls: 40, 67 and 96 ms */
  const int16_t *w1 = echo_block(15U * N), *w2 = echo_block(25U * N), *w3 = echo_block(36U * N);
  /* The long echoes go round again, each time with less treble: 229 and 331 ms */
  const int16_t *e1 = echo_block(86U * N), *e2 = echo_block(124U * N);
  int16_t *now = &echoes[echo_pos % ECHO];
  const float unit = 1.0f / ECHO_SCALE;
  for (unsigned n = 0; n < N; n++) {
    const float back = unit * (0.45f * (float)e1[n] + 0.33f * (float)e2[n]);
    const float walls = unit * (0.45f * (float)w1[n] - 0.38f * (float)w2[n] + 0.3f * (float)w3[n]);
    echo_low += 0.28f * (back - echo_low); /* 2.5 kHz */
    float v = ECHO_SCALE * (x[n] + echo_low);
    v = v > 32767.0f ? 32767.0f : v < -32767.0f ? -32767.0f : v;
    now[n] = (int16_t)v; /* towards zero, so that the echoes do end */
    y[n] = x[n] + walls + 1.1f * echo_low;
  }
  echo_pos += N;
  if (echo_filled < ECHO) echo_filled += N;
}

static void run(voice_effect_t effect, const float *x, float *y)
{
  switch (effect) {
    case VOICE_DEEP: change_pitch(x, y, PITCH_STEP(0.75)); break;
    case VOICE_HIGH: change_pitch(x, y, PITCH_STEP(1.4)); break;
    case VOICE_RADIO: radio(x, y); break;
    case VOICE_CAVE: cave(x, y); break;
    case VOICE_ANONYMOUS: anonymous(x, y); break;
    default: break;
  }
}

void voice_fx_run(float *x, voice_effect_t effect)
{
  static float in[N], y[N];
  if (effect == VOICE_ROBOT) effect = VOICE_NORMAL; /* done by the noise reduction */

  if (effect == current) {
    if (effect == VOICE_NORMAL) return;
    run(effect, x, y);
    for (unsigned n = 0; n < N; n++) x[n] = y[n];
  } else if (current == VOICE_NORMAL) { /* start */
    clear();
    for (unsigned n = 0; n < N; n++) in[n] = x[n] * fade(n);
    run(effect, in, y);
    for (unsigned n = 0; n < N; n++) x[n] += fade(n) * (y[n] - x[n]);
    current = effect;
  } else { /* back to normal; another effect starts with the next block */
    run(current, x, y);
    for (unsigned n = 0; n < N; n++) x[n] = y[n] + fade(n) * (x[n] - y[n]);
    current = VOICE_NORMAL;
  }
}
