#include "noise_reduction.h"
#include "noise_table.h"

#include "arm_common_tables.h"
#include "arm_math.h"
#include <math.h>
#include <stdbool.h>
#include <string.h>

#define N             512U
#define HOP           (N / 2U)
/* Up to 8 kHz every bin (94 Hz) has its own gain, above it two bins share one */
#define SINGLE_BINS   85U
#define BANDS         (SINGLE_BINS + (N / 2U - 1U - SINGLE_BINS) / 2U)
#define FIRST_BANDS   110U     /* done in the first of two calls; makes both equally long */
#define START_HOPS    20U      /* taken as noise, to begin with */
#define SETTLE_HOPS   3U       /* until the result can be heard */
#define NOISE_RATE    0.04f    /* per hop: the noise estimate follows with 0.13 s */
#define PRESENCE_RATE 0.02f
#define SMOOTHING     0.95f    /* of the signal-to-noise ratio; avoids "musical" noise */
#define RATIO_MIN     0.00316f /* -25 dB */
#define TINY          1e-16f   /* -160 dB, avoids division by zero in silence */

static arm_rfft_fast_instance_f32 fft;
/* Copies of the FFT's tables: the flash is slow, because its cache holds only 128 bytes of data */
static float twiddle[N], twiddle_real[N];
static uint16_t bit_reversal[ARMBITREVINDEXTABLE_256_TABLE_LENGTH];

static float window[N]; /* square root of a periodic Hann window, used before and after */

static float input[N];  /* the last N samples */
static float tail[HOP]; /* second half of the previous result, to be overlapped */
static float ready[HOP];
static float work[N], spectrum[N];

static float noise[BANDS];    /* power */
static float presence[BANDS]; /* smoothed probability of speech */
static float clean[BANDS];    /* power of the voice in the previous hop */

static bool running;    /* the filter is working, though maybe not heard yet */
static bool heard;
static unsigned second; /* 1 in every second call, when a hop is complete */
static uint32_t hops;

/* The robot voice uses only every second hop; the others are left out */
static enum { WHOLE, PULSE, NOTHING } frame;

void noise_reduction_init(void)
{
  arm_rfft_fast_init_f32(&fft, N);
  memcpy(twiddle, fft.Sint.pTwiddle, sizeof(twiddle));
  memcpy(twiddle_real, fft.pTwiddleRFFT, sizeof(twiddle_real));
  memcpy(bit_reversal, fft.Sint.pBitRevTable, sizeof(bit_reversal));
  fft.Sint.pTwiddle = twiddle;
  fft.pTwiddleRFFT = twiddle_real;
  fft.Sint.pBitRevTable = bit_reversal;
  for (unsigned n = 0; n < N; n++) window[n] = sinf(3.14159265f * (float)n / (float)N);
  running = heard = false;
}

/* fminf and fmaxf are slow library calls on this processor */
static inline float smaller(float a, float b) { return a < b ? a : b; }
static inline float larger(float a, float b) { return a > b ? a : b; }

static void start(void)
{
  for (unsigned n = 0; n < N; n++) input[n] = 0.0f;
  for (unsigned n = 0; n < HOP; n++) tail[n] = ready[n] = 0.0f;
  for (unsigned b = 0; b < BANDS; b++) noise[b] = presence[b] = clean[b] = 0.0f;
  second = 0;
  hops = 0;
  running = true;
  heard = false;
}

/* x is in table steps and not above the last entry but one */
static float look_up(const float *table, float x)
{
  uint32_t i = (uint32_t)x;
  return table[i] + (x - (float)i) * (table[i + 1U] - table[i]);
}

/* Learns the noise of one band and returns the gain: 1 = voice, near 0 = only noise */
static float band_gain(unsigned b, float power)
{
  const float per_noise = 1.0f / (noise[b] + TINY);
  const float ratio = power * per_noise;

  float p = look_up(speech_table, smaller(ratio, SPEECH_MAX) * (float)TABLE_STEPS);
  presence[b] += PRESENCE_RATE * (p - presence[b]);
  /* If "speech" never pauses, it is noise that has become louder: keep learning a little */
  if (presence[b] > 0.99f && p > 0.97f) p = 0.97f;
  noise[b] += NOISE_RATE * (1.0f - p) * (power - noise[b]);

  /* Signal-to-noise ratio of the voice, mostly from the previous hop */
  const float gamma = smaller(ratio, 1000.0f);
  float xi = SMOOTHING * clean[b] * per_noise + (1.0f - SMOOTHING) * larger(gamma - 1.0f, 0.0f);
  xi = larger(xi, RATIO_MIN);
  const float wiener = xi / (1.0f + xi);
  const float v = wiener * gamma;
  float gain = wiener;
  if (v < LSA_MAX) gain = smaller(wiener * look_up(lsa_table, v * (float)TABLE_STEPS) / sqrtf(v + 1e-9f), 1.0f);
  clean[b] = gain * gain * power;
  return gain;
}

/* Without phases, all frequencies meet in one pulse in the middle of the block */
static void make_pulse(void)
{
  spectrum[0] = spectrum[1] = 0.0f;
  for (unsigned k = 1; k < N / 2U; k++) {
    float *s = &spectrum[2U * k];
    const float size = sqrtf(s[0] * s[0] + s[1] * s[1]);
    s[0] = k % 2U ? -size : size;
    s[1] = 0.0f;
  }
}

/* What the second half of a hop needs to know from the first */
static struct
{
  float floor;
  bool only_noise;
} hop;

/* Learns the noise in bands from .. to - 1 and applies the gains */
static void process_bands(unsigned from, unsigned to)
{
  const float share = 1.0f / (float)hops; /* while learning */
  float gain = 1.0f;
  for (unsigned b = from; b < to; b++) {
    const bool pair = b >= SINGLE_BINS;
    float *s = &spectrum[pair ? 2U * (2U * b - SINGLE_BINS + 1U) : 2U * (b + 1U)];
    float power = s[0] * s[0] + s[1] * s[1];
    if (pair) power = 0.5f * (power + s[2] * s[2] + s[3] * s[3]);
    if (hop.only_noise) {
      noise[b] += (power - noise[b]) * share;
      continue;
    }
    gain = larger(band_gain(b, power), hop.floor);
    s[0] *= gain;
    s[1] *= gain;
    if (pair) {
      s[2] *= gain;
      s[3] *= gain;
    }
    /* [0] is 0 Hz. It must not be removed: with these short blocks it holds a part of
     * everything up to 140 Hz, where the pitch of low voices is. */
    if (b == 0U) spectrum[0] *= gain;
  }
  if (to == BANDS) spectrum[1] *= gain; /* 24 kHz */
}

/* The work for one hop is done in two calls, to spread the load. This is the first half. */
static void analyse(float floor, bool robot)
{
  for (unsigned n = 0; n < N; n++) work[n] = input[n] * window[n];
  for (unsigned n = 0; n < HOP; n++) input[n] = input[n + HOP];
  arm_rfft_fast_f32(&fft, work, spectrum, 0);

  hop.floor = floor;
  hop.only_noise = hops < START_HOPS;
  if (hops < START_HOPS + SETTLE_HOPS) hops++;
  process_bands(0, FIRST_BANDS);
  frame = !robot ? WHOLE : frame == PULSE ? NOTHING : PULSE;
}

/* The second half: back to samples */
static void synthesize(void)
{
  if (hops > 0U) process_bands(FIRST_BANDS, BANDS);
  if (frame == PULSE) make_pulse();
  if (frame == NOTHING) {
    for (unsigned n = 0; n < HOP; n++) {
      ready[n] = tail[n];
      tail[n] = 0.0f;
    }
    return;
  }
  arm_rfft_fast_f32(&fft, spectrum, work, 1);
  for (unsigned n = 0; n < HOP; n++) {
    ready[n] = tail[n] + work[n] * window[n];
    tail[n] = work[n + HOP] * window[n + HOP];
  }
}

bool noise_reduction_busy_next(void) { return running && second != 0U; }

void noise_reduction_run(float *x, float floor, bool robot)
{
  const bool on = floor < 1.0f || robot;
  if (on && !running) start();
  if (!running) return;

  float *in = &input[HOP + second * NOISE_BLOCK];
  for (unsigned n = 0; n < NOISE_BLOCK; n++) in[n] = x[n];
  if (second) analyse(on ? floor : 1.0f, robot);
  else synthesize();
  const float *out = &ready[second * NOISE_BLOCK];
  second ^= 1U;

  const bool hear = on && hops == START_HOPS + SETTLE_HOPS;
  if (hear && heard) {
    for (unsigned n = 0; n < NOISE_BLOCK; n++) x[n] = out[n];
  } else if (hear != heard) { /* fade over one block */
    for (unsigned n = 0; n < NOISE_BLOCK; n++) {
      float w = (float)(n + 1U) / (float)NOISE_BLOCK;
      w = w * w * (3.0f - 2.0f * w);
      if (!hear) w = 1.0f - w;
      x[n] += w * (out[n] - x[n]);
    }
    heard = hear;
  }
  if (!on) running = false;
}
