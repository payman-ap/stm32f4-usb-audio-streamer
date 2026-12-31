/* Wiring of the GY-PCM5102 module (its audio jack is a line output, not for headphones):
 *   VIN = 5V, GND = GND, SCK = GND, BCK = PB13, LCK = PB12, DIN = PB14
 *   XSMT = A3V3 of the module (not muted); FMT, FLT, DEMP = GND.
 * The last four can also be set with the solder jumpers on the back. */
#include "audio_out.h"
#include <math.h>
#include <string.h>

#define FS_HZ          48000U
#define HALF_FRAMES    (AUDIO_OUT_RING_FRAMES / 2U)
#define SINE_STEPS     96U    /* one period of 500 Hz */
#define TONE_LEVEL     0.01f  /* -40 dBFS: quiet, in case headphones are connected */
#define FADE_FRAMES    480U   /* 10 ms, avoids clicks */
#define ROUND_FRAMES   (2U * FS_HZ)

static DMA_HandleTypeDef hdma_tx;
static uint16_t ring[AUDIO_OUT_RING_FRAMES][2][2]; /* frame, channel, high/low half */
static float sine[SINE_STEPS];
static uint32_t tone_frame;

/* Number of test rounds still to play; set it with play_tone.ps1.
 * One round, 2 s: one 500 Hz beep on the left, then two 1500 Hz beeps on the right. */
volatile uint32_t audio_test_rounds;

int audio_out_init(I2S_HandleTypeDef *h)
{
  for (uint32_t i = 0; i < SINE_STEPS; i++) sine[i] = TONE_LEVEL * sinf(6.2831853f * (float)i / SINE_STEPS);

  GPIO_InitTypeDef io = {0};
  io.Pin = GPIO_PIN_14;
  io.Mode = GPIO_MODE_AF_PP;
  io.Speed = GPIO_SPEED_FREQ_MEDIUM;
  io.Alternate = GPIO_AF6_I2S2ext;
  HAL_GPIO_Init(GPIOB, &io);

  hdma_tx.Instance = DMA1_Stream4;
  hdma_tx.Init.Channel = DMA_CHANNEL_2;
  hdma_tx.Init.Direction = DMA_MEMORY_TO_PERIPH;
  hdma_tx.Init.PeriphInc = DMA_PINC_DISABLE;
  hdma_tx.Init.MemInc = DMA_MINC_ENABLE;
  hdma_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
  hdma_tx.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
  hdma_tx.Init.Mode = DMA_CIRCULAR;
  hdma_tx.Init.Priority = DMA_PRIORITY_VERY_HIGH;
  hdma_tx.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
  if (HAL_DMA_Init(&hdma_tx) != HAL_OK) return -1;
  __HAL_LINKDMA(h, hdmatx, hdma_tx);
  return 0;
}

uint16_t *audio_out_buffer(void) { return &ring[0][0][0]; }

/* Loudness of a beep that starts at `start`: 0 to 1, with a fade at both ends */
static float beep(uint32_t frame, uint32_t start, uint32_t length)
{
  if (frame < start || frame >= start + length) return 0.0f;
  uint32_t from_start = frame - start;
  uint32_t to_end = start + length - 1U - frame;
  uint32_t edge = from_start < to_end ? from_start : to_end;
  return edge >= FADE_FRAMES ? 1.0f : (float)edge / FADE_FRAMES;
}

static void store(uint16_t *dst, float x)
{
  int32_t v = (int32_t)(x * 2147483647.0f);
  dst[0] = (uint16_t)((uint32_t)v >> 16);
  dst[1] = (uint16_t)v;
}

void audio_out_fill(uint32_t half)
{
  uint16_t (*out)[2][2] = &ring[half * HALF_FRAMES];

  if (audio_test_rounds == 0) {
    memset(out, 0, sizeof(ring) / 2U);
    tone_frame = 0;
    return;
  }
  for (uint32_t i = 0; i < HALF_FRAMES; i++) {
    float left = beep(tone_frame, 0, FS_HZ * 4 / 10) * sine[tone_frame % SINE_STEPS];
    float right = (beep(tone_frame, FS_HZ * 8 / 10, FS_HZ / 5) + beep(tone_frame, FS_HZ * 12 / 10, FS_HZ / 5)) *
                  sine[3U * tone_frame % SINE_STEPS];
    store(out[i][0], left);
    store(out[i][1], right);
    if (++tone_frame == ROUND_FRAMES) {
      tone_frame = 0;
      if (audio_test_rounds) audio_test_rounds--;
    }
  }
}
