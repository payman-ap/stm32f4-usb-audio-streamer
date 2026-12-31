#include "mic_dsp.h"
#include "beam_table.h"
#include "noise_reduction.h"

#include <math.h>
#include <string.h>

#define PI_F         3.14159265f
#define HISTORY      (BEAM_TAPS - 1U)
#define LIMIT        0.891251f /* -1 dBFS */
#define RELEASE      0.99979f  /* limiter recovers with a time constant of 100 ms */

typedef struct
{
  float fir[2][BEAM_TAPS]; /* reversed: [0] belongs to the oldest sample */
  float only_delay[2]; /* not 0: the filter is just a delay of BEAM_DELAY, times this */
  bool use[2]; /* false: all zero */
  bool slow;   /* needs a real filter for both microphones */
  mic_mode_t mode; /* with angle and front: what the filters were made for */
  float angle;
  bool front_mic_2;
  float trim;
  float noise_floor; /* 1 = noise reduction off */
  voice_effect_t voice;
  float eq[EQ_BANDS]; /* targets of the equaliser */
  float gain;
} filters_t;

/* Two sets: one in use, one being prepared. `pending` passes the second one over. */
static filters_t sets[2];
static volatile unsigned active;
static volatile bool pending;
static bool halfway; /* between two slow filters, the plain mean of both microphones is used */

static float history[2][HISTORY + DSP_BLOCK];
static float highpass_state[2][2];
static float limiter;

/* 80 Hz Butterworth high-pass at 48 kHz: scipy.signal.butter(2, 80, 'high', fs=48000) */
static const float HP_B0 = 0.99262254f;
static const float HP_A1 = -1.98519066f, HP_A2 = 0.98529951f;

static float db_to_gain(float db) { return powf(10.0f, db / 20.0f); }

/* A delay of BEAM_DELAY + extra samples, extra between -4 and 4: windowed sinc */
static void delay_filter(float *reversed, float extra, float scale)
{
  float sum = 0.0f;
  for (unsigned k = 0; k < BEAM_TAPS; k++) {
    float t = (float)k - (float)BEAM_DELAY - extra;
    float sinc = fabsf(t) < 1e-4f ? 1.0f : sinf(PI_F * t) / (PI_F * t);
    float c = cosf(0.5f * PI_F * t / (float)(BEAM_DELAY + 4U));
    float h = sinc * c * c; /* Hann window that moves with the delay */
    reversed[BEAM_TAPS - 1U - k] = h;
    sum += h;
  }
  for (unsigned k = 0; k < BEAM_TAPS; k++) reversed[k] *= scale / sum;
}

static void prepare(filters_t *f, const mic_config_t *c)
{
  memset(f, 0, sizeof(*f));
  f->trim = db_to_gain(c->trim_db);
  f->noise_floor = c->noise_db > 0.0f ? db_to_gain(-c->noise_db) : 1.0f;
  f->voice = c->voice;
  for (unsigned i = 0; i < EQ_BANDS; i++) f->eq[i] = equaliser_target(c->eq_db[i]);
  f->mode = c->mode;
  f->angle = c->angle_deg;
  f->front_mic_2 = c->front_mic_2;
  f->gain = c->mute ? 0.0f : db_to_gain(c->gain_db);

  f->use[0] = c->mode != MIC_MODE_2;
  f->use[1] = c->mode != MIC_MODE_1;

  switch (c->mode) {
    case MIC_MODE_2:
      f->only_delay[1] = 1.0f;
      break;
    case MIC_MODE_BEAM: {
      /* Sound from the side of mic 1 reaches it first: delay mic 1 until mic 2 has it */
      if (c->angle_deg == 0.0f) {
        f->only_delay[0] = f->only_delay[1] = 0.5f;
        break;
      }
      float half = 0.5f * MIC_SPACING_M / SPEED_OF_SOUND * DSP_FS_HZ * sinf(c->angle_deg * PI_F / 180.0f);
      delay_filter(f->fir[0], half, 0.5f);
      delay_filter(f->fir[1], -half, 0.5f);
      f->slow = true;
      break;
    }
    case MIC_MODE_DIRECTIONAL:
      for (unsigned m = 0; m < 2U; m++) {
        const float *table = directional_fir[c->front_mic_2 ? 1U - m : m];
        for (unsigned k = 0; k < BEAM_TAPS; k++) f->fir[m][BEAM_TAPS - 1U - k] = table[k];
      }
      f->slow = true;
      break;
    case MIC_MODE_1:
    default:
      f->only_delay[0] = 1.0f;
      break;
  }
}

void mic_dsp_init(void)
{
  static const mic_config_t start = {.mode = MIC_MODE_1};
  memset(history, 0, sizeof(history));
  memset(highpass_state, 0, sizeof(highpass_state));
  limiter = 1.0f;
  noise_reduction_init();
  voice_fx_init();
  equaliser_init();
  active = 0;
  pending = halfway = false;
  prepare(&sets[0], &start);
}

bool mic_dsp_configure(const mic_config_t *config)
{
  if (pending) return false;
  prepare(&sets[1U - active], config);
  pending = true;
  return true;
}

/* Smooth change from 0 to 1 over one block, without corners that would click */
static float fade(unsigned n)
{
  float w = (float)(n + 1U) / (float)DSP_BLOCK;
  return w * w * (3.0f - 2.0f * w);
}

static void highpass(float *x, float *state)
{
  float s0 = state[0], s1 = state[1];
  for (unsigned n = 0; n < DSP_BLOCK; n++) {
    float in = x[n];
    float y = HP_B0 * in + s0;
    s0 = -2.0f * HP_B0 * in - HP_A1 * y + s1;
    s1 = HP_B0 * in - HP_A2 * y;
    x[n] = y;
  }
  state[0] = s0;
  state[1] = s1;
}

/* Adds the filtered signal to y. Four outputs at a time, so that each sample is loaded
 * from memory only once per four multiplications. Products and sums are separate steps on
 * purpose: on the Cortex-M4 that is faster than its multiply-and-add instruction. */
#if defined(__ARM_ARCH_7EM__)
/* The same as the C version below, to the last bit, but a fifth faster: it loads four values
 * per instruction. s0-s3: sums, s4-s10: samples, s11-s14: coefficients, s16-s19: products. */
static void fir_add(const float *x, const float *h, float *y)
{
#define STEP(c, xa, xb, xc, xd)                                                        \
  "vmul.f32 s16, " c ", " xa "\n vmul.f32 s17, " c ", " xb "\n"                         \
  "vmul.f32 s18, " c ", " xc "\n vmul.f32 s19, " c ", " xd "\n"                         \
  "vadd.f32 s0, s0, s16\n vadd.f32 s1, s1, s17\n vadd.f32 s2, s2, s18\n vadd.f32 s3, s3, s19\n"

  for (unsigned n = 0; n < DSP_BLOCK; n += 4U) {
    const float *p = x + n, *c = h;
    float *out = y + n;
    unsigned left = BEAM_TAPS / 4U;
    __asm__ volatile(
      "vmov s0, %[zero]\n vmov.f32 s1, s0\n vmov.f32 s2, s0\n vmov.f32 s3, s0\n"
      "vldmia %[p]!, {s4-s6}\n"
      ".p2align 3\n"
      "1:\n"
      "vldmia %[p]!, {s7-s10}\n"
      "vldmia %[c]!, {s11-s14}\n"
      STEP("s11", "s4", "s5", "s6", "s7")
      STEP("s12", "s5", "s6", "s7", "s8")
      STEP("s13", "s6", "s7", "s8", "s9")
      STEP("s14", "s7", "s8", "s9", "s10")
      "vmov.f32 s4, s8\n vmov.f32 s5, s9\n vmov.f32 s6, s10\n"
      "subs %[left], #1\n"
      "bne 1b\n"
      "vldmia %[out], {s4-s7}\n"
      "vadd.f32 s4, s4, s0\n vadd.f32 s5, s5, s1\n vadd.f32 s6, s6, s2\n vadd.f32 s7, s7, s3\n"
      "vstmia %[out], {s4-s7}\n"
      : [p] "+r"(p), [c] "+r"(c), [left] "+r"(left)
      : [out] "r"(out), [zero] "r"(0)
      : "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s16", "s17",
        "s18", "s19", "cc", "memory");
  }
#undef STEP
}
#else
static void fir_add(const float *x, const float *h, float *y)
{
#define STEP(k, xa, xb, xc, xd)                                   \
  c = h[k]; xd = p[k];                                            \
  m0 = c * xa; m1 = c * xb; m2 = c * xc; m3 = c * xd;             \
  a0 += m0; a1 += m1; a2 += m2; a3 += m3;

  for (unsigned n = 0; n < DSP_BLOCK; n += 4U) {
    const float *p = x + n;
    float a0 = 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float x0 = p[0], x1 = p[1], x2 = p[2], x3;
    float c, m0, m1, m2, m3;
    p += 3;
    for (unsigned k = 0; k < BEAM_TAPS; k += 4U) {
      STEP(k, x0, x1, x2, x3)
      STEP(k + 1U, x1, x2, x3, x0)
      STEP(k + 2U, x2, x3, x0, x1)
      STEP(k + 3U, x3, x0, x1, x2)
    }
    y[n] += a0;
    y[n + 1U] += a1;
    y[n + 2U] += a2;
    y[n + 3U] += a3;
  }
#undef STEP
}
#endif

static bool same_filters(const filters_t *a, const filters_t *b)
{
  return a->mode == b->mode && a->angle == b->angle && a->front_mic_2 == b->front_mic_2;
}

/* mean: not the filters of f, but the plain mean of both microphones */
static void filter_and_sum(const filters_t *f, bool mean, float *y)
{
  for (unsigned n = 0; n < DSP_BLOCK; n++) y[n] = 0.0f;
  for (unsigned m = 0; m < 2U; m++) {
    const float scale = mean ? 0.5f : f->only_delay[m];
    if (scale != 0.0f) {
      const float *x = &history[m][HISTORY - BEAM_DELAY];
      for (unsigned n = 0; n < DSP_BLOCK; n++) y[n] += scale * x[n];
    } else if (f->use[m]) {
      fir_add(history[m], f->fir[m], y);
    }
  }
}

static float mean_power(const float *x)
{
  float sum = 0.0f;
  for (unsigned n = 0; n < DSP_BLOCK; n++) sum += x[n] * x[n];
  return sum / (float)DSP_BLOCK;
}

void mic_dsp_run(float *mic1, float *mic2, float *out, const float *extra, mic_levels_t *levels)
{
  float *mics[2] = {mic1, mic2};
  const filters_t *now = &sets[active];
  /* A change takes longer to compute, so it waits for a block with time to spare */
  const filters_t *next = pending && !noise_reduction_busy_next() ? &sets[1U - active] : now;

  /* Two slow filters in one block would take too long. So such a change is made in two steps,
   * with the mean of the microphones, which costs almost nothing, in between. */
  const bool was_halfway = halfway;
  const bool new_filters = next != now && !same_filters(next, now);
  if (new_filters && now->slow && next->slow && !was_halfway) {
    halfway = true;
    next = now;
  } else if (next != now) {
    halfway = false;
  }

  for (unsigned m = 0; m < 2U; m++) {
    highpass(mics[m], highpass_state[m]);
    if (m == 1U) {
      float change = next->trim - now->trim;
      for (unsigned n = 0; n < DSP_BLOCK; n++) mics[m][n] *= now->trim + (next != now ? change * fade(n) : 0.0f);
    }
    levels->mic_power[m] = mean_power(mics[m]);
    /* Loops, because memcpy and memset of the small C library work byte by byte */
    float *h = history[m];
    for (unsigned n = 0; n < HISTORY; n++) h[n] = h[n + DSP_BLOCK];
    for (unsigned n = 0; n < DSP_BLOCK; n++) h[n + HISTORY] = mics[m][n];
  }

  filter_and_sum(now, was_halfway, out);
  if (new_filters) {
    float *other = mic1; /* no longer needed */
    filter_and_sum(next, halfway, other);
    for (unsigned n = 0; n < DSP_BLOCK; n++) out[n] += fade(n) * (other[n] - out[n]);
  }

  noise_reduction_run(out, next->noise_floor, next->voice == VOICE_ROBOT);
  voice_fx_run(out, next->voice);
  equaliser_run(out, next->eq);

  float gain_change = next->gain - now->gain;
  float g = limiter;
  float sum = 0.0f;
  for (unsigned n = 0; n < DSP_BLOCK; n++) {
    float v = out[n] * (next != now ? now->gain + gain_change * fade(n) : now->gain);
    if (extra != NULL) v += extra[n];
    g = 1.0f - RELEASE * (1.0f - g);
    float size = fabsf(v);
    if (size * g > LIMIT) g = LIMIT / size;
    v *= g;
    out[n] = v;
    sum += v * v;
  }
  limiter = g;
  levels->out_power = sum / (float)DSP_BLOCK;
  levels->limiter_gain = g;

  if (next != now) {
    active = 1U - active;
    pending = false;
  }
}
