#include "equaliser.h"

#include <math.h>

/* Bell filter with the gain G at its centre frequency w0, A = sqrt(G), g = tan(w0 / 2):
 *   H = 1 + (A^2 - 1) k g s' / (s'^2 + k g s' + g^2), k = 1 / (Q A), s' = (z - 1) / (z + 1)
 * It has the same response as the bell of the Audio EQ Cookbook. This form, a state variable
 * filter (A. Simper, 2013), stays accurate at low frequencies in single precision, and its
 * state stays valid while the gain changes. */
#define STEP 1.014495f /* of A: 0.25 dB of the gain */
#define REST 30U       /* calls until a band at 0 dB has faded away: 80 ms */

typedef struct
{
  float g;
  float a;       /* 1 = 0 dB */
  float a1, m;   /* for this gain */
  float z[2];
  unsigned rest; /* calls left to run at 0 dB */
} band_t;
static band_t bands[EQ_BANDS];

void equaliser_init(void)
{
  static const float hz[EQ_BANDS] = EQ_BAND_HZ;
  for (unsigned i = 0; i < EQ_BANDS; i++) {
    bands[i] = (band_t){.g = tanf(3.14159265f * hz[i] / 48000.0f), .a = 1.0f};
  }
}

float equaliser_target(float gain_db) { return gain_db == 0.0f ? 1.0f : powf(10.0f, gain_db / 40.0f); }

static void move(band_t *b, float target)
{
  if (b->a < target) b->a = b->a * STEP < target ? b->a * STEP : target;
  else b->a = b->a > target * STEP ? b->a / STEP : target;

  const float k = 1.0f / (EQ_Q * b->a);
  b->a1 = 1.0f / (1.0f + b->g * (b->g + k));
  b->m = k * (b->a * b->a - 1.0f);
  b->rest = REST;
}

/* One sample through one band. m moves in small steps, which makes a change smooth. */
#define BAND(v, g, a1, g2, m, step, z0, z1, x) \
  v = a1 * (z0 + g * (x - z1)); /* band-pass */ \
  m += step;                                    \
  z0 = v + v - z0;                              \
  z1 += g2 * v;                                 \
  x += m * v

typedef struct
{
  band_t *band;
  float m; /* at the start of the block; at its end it is band->m */
} job_t;

/* Two bands in one pass, four samples per round: over a quarter faster than one by one */
static void filter_two(const job_t *p, const job_t *q, float *x)
{
  const float pg = p->band->g, pa = p->band->a1, pg2 = 2.0f * pg;
  const float qg = q->band->g, qa = q->band->a1, qg2 = 2.0f * qg;
  const float ps = (p->band->m - p->m) * (1.0f / (float)EQ_BLOCK), qs = (q->band->m - q->m) * (1.0f / (float)EQ_BLOCK);
  float pm = p->m, p0 = p->band->z[0], p1 = p->band->z[1];
  float qm = q->m, q0 = q->band->z[0], q1 = q->band->z[1];
  for (const float *end = x + EQ_BLOCK; x != end; x += 4) {
#define SAMPLE(n)                                 \
  do {                                            \
    float s = x[n], v;                            \
    BAND(v, pg, pa, pg2, pm, ps, p0, p1, s);      \
    BAND(v, qg, qa, qg2, qm, qs, q0, q1, s);      \
    x[n] = s;                                     \
  } while (0)
    SAMPLE(0);
    SAMPLE(1);
    SAMPLE(2);
    SAMPLE(3);
#undef SAMPLE
  }
  p->band->z[0] = p0;
  p->band->z[1] = p1;
  q->band->z[0] = q0;
  q->band->z[1] = q1;
}

static void filter_one(const job_t *p, float *x)
{
  const float g = p->band->g, a1 = p->band->a1, g2 = 2.0f * g;
  const float step = (p->band->m - p->m) * (1.0f / (float)EQ_BLOCK);
  float m = p->m, z0 = p->band->z[0], z1 = p->band->z[1];
  for (unsigned n = 0; n < EQ_BLOCK; n++) {
    float s = x[n], v;
    BAND(v, g, a1, g2, m, step, z0, z1, s);
    x[n] = s;
  }
  p->band->z[0] = z0;
  p->band->z[1] = z1;
}

void equaliser_run(float *x, const float targets[EQ_BANDS])
{
  job_t jobs[EQ_BANDS];
  unsigned count = 0;
  for (unsigned i = 0; i < EQ_BANDS; i++) {
    band_t *b = &bands[i];
    const float m = b->m;
    if (b->a != targets[i]) {
      move(b, targets[i]);
    } else if (b->a == 1.0f) {
      if (b->rest == 0U) continue;
      if (--b->rest == 0U) {
        b->z[0] = b->z[1] = 0.0f;
        continue;
      }
    }
    jobs[count++] = (job_t){b, m};
  }
  unsigned i = 0;
  for (; i + 1U < count; i += 2U) filter_two(&jobs[i], &jobs[i + 1U], x);
  if (i < count) filter_one(&jobs[i], x);
}
