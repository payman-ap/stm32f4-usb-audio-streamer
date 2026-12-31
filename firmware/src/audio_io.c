/* Wiring: PB13 = bit clock, PB12 = left/right clock (all modules), PB15 = data from both
 * microphones, PB14 = data to the DAC.
 *   Microphones: L/R pin to GND = mic 1 (left), to 3.3V = mic 2 (right).
 *   GY-PCM5102 module (its jack is a line output, not for headphones): VIN = 5V, GND and
 *   SCK = GND, XSMT = A3V3 of the module (not muted), FMT, FLT and DEMP = GND. The last
 *   four can also be set with the solder jumpers on the back. */
#include "audio_io.h"
#include "mic_dsp.h"
#include "settings.h"
#include "soundboard.h"
#include "stm32f4xx_hal.h"
#include "test_tone.h"
#include <string.h>

_Static_assert(AUDIO_BLOCK_FRAMES == DSP_BLOCK, "the DMA delivers the blocks that mic_dsp works on");

#define DMA_FRAMES  (2U * AUDIO_BLOCK_FRAMES)
#define DMA_WORDS   (DMA_FRAMES * 2U)
#define FULL_SCALE  8388608.0f /* 2^23 */

static I2S_HandleTypeDef hi2s;
static DMA_HandleTypeDef hdma_rx, hdma_tx;

/* 32 bits per sample. The I2S port moves 16 bits at a time, high half first, so the two
 * halves are swapped compared with a normal 32-bit number. */
static volatile uint32_t rx[DMA_FRAMES][2];
static volatile uint32_t tx[DMA_FRAMES][2];

static uint32_t frames_captured, last_pos;
static volatile uint32_t blocks_captured, blocks_done;

static volatile int32_t ring[AUDIO_RING_FRAMES];
static audio_stats_t stats = {.limiter_gain = 1.0f};

/* PC sound. The USB interrupt writes, process() reads. The counts wrap at 2^32. */
static volatile int32_t play_ring[AUDIO_RING_FRAMES][2];
static volatile uint32_t play_written, play_session, play_session_start;
static volatile bool play_open;    /* the PC is sending */
static volatile bool play_running; /* process() is reading */
static volatile uint32_t play_offset; /* read position minus captured frames, while running */
static uint32_t play_read;
static volatile float play_gain;

static uint32_t swap_halves(uint32_t v) { return (v << 16) | (v >> 16); }

static int32_t to_24_bit(float x)
{
  x *= FULL_SCALE;
  if (x > FULL_SCALE - 1.0f) x = FULL_SCALE - 1.0f;
  if (x < -FULL_SCALE) x = -FULL_SCALE;
  return (int32_t)(x + (x < 0.0f ? -0.5f : 0.5f));
}

/* ---- Hardware setup ---- */

int audio_start(void)
{
  mic_dsp_init();
  soundboard_init();
  test_tone_init();

  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; /* cycle counter, to measure the load */
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  HAL_NVIC_SetPriority(PendSV_IRQn, AUDIO_DSP_PRIORITY, 0);

  hi2s.Instance = SPI2;
  hi2s.Init.Mode = I2S_MODE_MASTER_RX;
  hi2s.Init.Standard = I2S_STANDARD_PHILIPS;
  hi2s.Init.DataFormat = I2S_DATAFORMAT_24B; /* 24 bits in a 32-bit slot */
  hi2s.Init.MCLKOutput = I2S_MCLKOUTPUT_DISABLE;
  hi2s.Init.AudioFreq = AUDIO_FS_HZ;
  hi2s.Init.CPOL = I2S_CPOL_LOW;
  hi2s.Init.ClockSource = I2S_CLOCK_PLL;
  hi2s.Init.FullDuplexMode = I2S_FULLDUPLEXMODE_ENABLE;
  if (HAL_I2S_Init(&hi2s) != HAL_OK) return -1;
  if (hi2s.hdmarx == NULL || hi2s.hdmatx == NULL) return -1; /* setup below failed */

  if (HAL_I2SEx_TransmitReceive_DMA(&hi2s, (uint16_t *)tx, (uint16_t *)rx, DMA_WORDS) != HAL_OK) return -1;
  return 0;
}

static int dma_init(DMA_HandleTypeDef *dma, DMA_Stream_TypeDef *stream, uint32_t channel, uint32_t direction)
{
  dma->Instance = stream;
  dma->Init.Channel = channel;
  dma->Init.Direction = direction;
  dma->Init.PeriphInc = DMA_PINC_DISABLE;
  dma->Init.MemInc = DMA_MINC_ENABLE;
  dma->Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
  dma->Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
  dma->Init.Mode = DMA_CIRCULAR;
  dma->Init.Priority = DMA_PRIORITY_VERY_HIGH;
  dma->Init.FIFOMode = DMA_FIFOMODE_DISABLE;
  return HAL_DMA_Init(dma) == HAL_OK ? 0 : -1;
}

void HAL_I2S_MspInit(I2S_HandleTypeDef *h)
{
  /* 25 MHz / 25 * 384 / 5 = 76.8 MHz = 25 * 64 * 48 kHz, so the sample rate is exact. */
  RCC_PeriphCLKInitTypeDef clk = {0};
  clk.PeriphClockSelection = RCC_PERIPHCLK_I2S;
  clk.PLLI2S.PLLI2SM = 25;
  clk.PLLI2S.PLLI2SN = 384;
  clk.PLLI2S.PLLI2SR = 5;
  if (HAL_RCCEx_PeriphCLKConfig(&clk) != HAL_OK) return;

  __HAL_RCC_SPI2_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_DMA1_CLK_ENABLE();

  GPIO_InitTypeDef io = {0};
  io.Mode = GPIO_MODE_AF_PP;
  io.Speed = GPIO_SPEED_FREQ_MEDIUM;
  io.Alternate = GPIO_AF5_SPI2;
  io.Pin = GPIO_PIN_12 | GPIO_PIN_13;
  HAL_GPIO_Init(GPIOB, &io);
  io.Pin = GPIO_PIN_14;
  io.Alternate = GPIO_AF6_I2S2ext;
  HAL_GPIO_Init(GPIOB, &io);
  io.Pin = GPIO_PIN_15;
  io.Alternate = GPIO_AF5_SPI2;
  io.Pull = GPIO_PULLDOWN; /* the mics release the line after their 24 bits */
  HAL_GPIO_Init(GPIOB, &io);

  if (dma_init(&hdma_rx, DMA1_Stream3, DMA_CHANNEL_0, DMA_PERIPH_TO_MEMORY) != 0) return;
  if (dma_init(&hdma_tx, DMA1_Stream4, DMA_CHANNEL_2, DMA_MEMORY_TO_PERIPH) != 0) return;
  __HAL_LINKDMA(h, hdmarx, hdma_rx);
  __HAL_LINKDMA(h, hdmatx, hdma_tx);
  HAL_NVIC_SetPriority(DMA1_Stream3_IRQn, AUDIO_IRQ_PRIORITY, 0);
  HAL_NVIC_EnableIRQ(DMA1_Stream3_IRQn);
}

/* ---- Sound from the PC ---- */

/* Fills one block. `first` is the number of the first frame of the captured block. */
static void read_play_block(float *left, float *right, uint32_t first)
{
  static uint32_t session;
  static float gain;
  uint32_t available = play_written - play_read;

  if (session != play_session) { /* the PC started again */
    session = play_session;
    play_running = false;
  }
  if (play_running && (available < AUDIO_BLOCK_FRAMES || available > AUDIO_RING_FRAMES - AUDIO_BLOCK_FRAMES)) {
    play_running = false;
    if (play_open) {
      stats.play_dropouts++;
      play_session_start = play_written; /* collect again */
    }
  }
  /* The processing time varies. What arrived during it counts as extra, so that a later,
   * faster block still finds enough. */
  __disable_irq();
  const uint32_t wanted = PLAY_TARGET + audio_frames_captured() - (first + AUDIO_BLOCK_FRAMES);
  __enable_irq();
  if (!play_running && play_open && play_written - play_session_start >= wanted) {
    play_read = play_written - wanted;
    play_offset = play_read - (first + AUDIO_BLOCK_FRAMES);
    play_running = true;
  }

  if (!play_running) {
    for (uint32_t i = 0; i < AUDIO_BLOCK_FRAMES; i++) left[i] = right[i] = 0.0f;
    gain = play_gain;
    return;
  }
  const float step = (play_gain - gain) / (float)AUDIO_BLOCK_FRAMES;
  for (uint32_t i = 0; i < AUDIO_BLOCK_FRAMES; i++) {
    const volatile int32_t *frame = play_ring[(play_read + i) % AUDIO_RING_FRAMES];
    const float g = (gain + step * (float)i) * (1.0f / FULL_SCALE);
    left[i] = (float)frame[0] * g;
    right[i] = (float)frame[1] * g;
  }
  play_read += AUDIO_BLOCK_FRAMES;
  gain = play_gain;
}

void audio_play_start(void)
{
  play_session_start = play_written;
  play_session++;
  play_open = true;
}

void audio_play_stop(void) { play_open = false; }

void audio_play_write(const uint8_t *p, uint32_t frames)
{
  uint32_t w = play_written;
  for (uint32_t i = 0; i < frames; i++, w++, p += 6) {
    volatile int32_t *frame = play_ring[w % AUDIO_RING_FRAMES];
    frame[0] = (int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) >> 8;
    frame[1] = (int32_t)((uint32_t)p[3] << 8 | (uint32_t)p[4] << 16 | (uint32_t)p[5] << 24) >> 8;
  }
  play_written = w;
}

uint32_t audio_play_feedback(void)
{
  int32_t correction = 0;
  if (play_running) {
    /* A frame too few in the buffer asks for 1/512 frame more per ms, so errors shrink with
     * a time constant of 0.5 s and the clock difference shifts the level by a few frames. */
    int32_t waiting = (int32_t)(play_written - (audio_frames_captured() + play_offset));
    correction = ((int32_t)PLAY_TARGET - waiting) * 32;
    if (correction > 8192) correction = 8192; /* half a frame */
    if (correction < -8192) correction = -8192;
  }
  return (uint32_t)((int32_t)((AUDIO_FS_HZ / 1000U) << 14) + correction);
}

void audio_play_set_gain(float gain) { play_gain = gain; }

/* ---- One block ---- */

static void process(uint32_t block)
{
  static float mic1[AUDIO_BLOCK_FRAMES], mic2[AUDIO_BLOCK_FRAMES], out[AUDIO_BLOCK_FRAMES];
  static float play[2][AUDIO_BLOCK_FRAMES];
  static bool tone_on;
  const uint32_t half = (block & 1U) * AUDIO_BLOCK_FRAMES;
  const uint32_t first = block * AUDIO_BLOCK_FRAMES;
  const int test = settings[SET_TEST];

  for (uint32_t i = 0; i < AUDIO_BLOCK_FRAMES; i++) {
    /* The lowest 8 bits are not part of the sample */
    mic1[i] = (float)(int32_t)(swap_halves(rx[half + i][0]) & 0xFFFFFF00U) * (1.0f / 2147483648.0f);
    mic2[i] = (float)(int32_t)(swap_halves(rx[half + i][1]) & 0xFFFFFF00U) * (1.0f / 2147483648.0f);
  }

  static float sound[AUDIO_BLOCK_FRAMES], sound_gain;
  const float new_gain = (float)settings[SET_SOUNDS] * 0.01f;
  const bool sound_on = soundboard_run(sound, AUDIO_BLOCK_FRAMES);
  if (sound_on) {
    const float step = (new_gain - sound_gain) / (float)AUDIO_BLOCK_FRAMES;
    for (uint32_t i = 0; i < AUDIO_BLOCK_FRAMES; i++) sound[i] *= sound_gain + step * (float)i;
  }
  sound_gain = new_gain;

  mic_levels_t levels;
  mic_dsp_run(mic1, mic2, out, sound_on ? sound : NULL, &levels);

  read_play_block(play[0], play[1], first);

  const bool loop = test == TEST_LOOP_LEFT || test == TEST_LOOP_RIGHT;
  const float *to_pc = loop ? play[test - TEST_LOOP_LEFT] : out;
  for (uint32_t i = 0; i < AUDIO_BLOCK_FRAMES; i++) {
    uint32_t frame = first + i;
    ring[frame % AUDIO_RING_FRAMES] = test == TEST_COUNTER ? (int32_t)(frame & 0x3FFFFFU) : to_24_bit(to_pc[i]);
  }

  if (test == TEST_TONE && !tone_on) test_tone_restart();
  tone_on = test == TEST_TONE;
  const float monitor = (float)settings[SET_MONITOR] * 0.01f;
  if (loop || (monitor == 0.0f && !tone_on && !play_running && !sound_on)) { /* the loop test signals are noise */
    for (uint32_t i = 0; i < AUDIO_BLOCK_FRAMES; i++) tx[half + i][0] = tx[half + i][1] = 0;
  } else {
    /* The soundboard follows the volume of the PC sound. The monitored microphone already
     * contains it, so only the missing part is added. */
    const float volume = play_gain;
    const float missing = sound_on && volume > monitor ? volume - monitor : 0.0f;
    for (uint32_t i = 0; i < AUDIO_BLOCK_FRAMES; i++) {
      float left = out[i] * monitor + sound[i] * missing, right = left;
      if (tone_on) test_tone_next(&left, &right);
      left += play[0][i];
      right += play[1][i];
      tx[half + i][0] = swap_halves((uint32_t)to_24_bit(left) << 8);
      tx[half + i][1] = swap_halves((uint32_t)to_24_bit(right) << 8);
    }
  }

  const float a = 0.01f; /* 128 / 48000 / 0.27 s */
  for (int m = 0; m < 2; m++) stats.mic_power[m] += a * (levels.mic_power[m] - stats.mic_power[m]);
  stats.out_power += a * (levels.out_power - stats.out_power);
  stats.limiter_gain = levels.limiter_gain;
  stats.play_waiting = play_running ? play_written - play_read : 0U;
  for (int c = 0; c < 2; c++) {
    float sum = 0.0f;
    for (uint32_t i = 0; i < AUDIO_BLOCK_FRAMES; i++) sum += play[c][i] * play[c][i];
    stats.play_power[c] += a * (sum / (float)AUDIO_BLOCK_FRAMES - stats.play_power[c]);
  }
}

void PendSV_Handler(void)
{
  while (blocks_done != blocks_captured) {
    uint32_t start = DWT->CYCCNT;
    uint32_t block = blocks_done;
    uint32_t behind = blocks_captured - block;
    if (behind > 1U) { /* older blocks are being overwritten already */
      stats.late_blocks += behind - 1U;
      block += behind - 1U;
    }
    process(block);
    __DMB();
    blocks_done = block + 1U;

    float load = (float)(DWT->CYCCNT - start) * ((float)AUDIO_FS_HZ / (float)AUDIO_BLOCK_FRAMES) / (float)SystemCoreClock;
    stats.load += 0.01f * (load - stats.load);
    if (load > stats.peak_load) stats.peak_load = load;
  }
}

static void block_captured(void)
{
  audio_frames_captured();
  blocks_captured++;
  SCB->ICSR = SCB_ICSR_PENDSVSET_Msk;
}

void HAL_I2SEx_TxRxHalfCpltCallback(I2S_HandleTypeDef *h) { (void)h; block_captured(); }
void HAL_I2SEx_TxRxCpltCallback(I2S_HandleTypeDef *h) { (void)h; block_captured(); }
void DMA1_Stream3_IRQHandler(void) { HAL_DMA_IRQHandler(&hdma_rx); }

/* ---- For USB and the main loop ---- */

uint32_t audio_frames_captured(void)
{
  uint32_t halfwords = 2U * DMA_WORDS - __HAL_DMA_GET_COUNTER(&hdma_rx);
  uint32_t pos = halfwords / 4U;
  frames_captured += (pos - last_pos) % DMA_FRAMES;
  last_pos = pos;
  return frames_captured;
}

uint32_t audio_frames_ready(void) { return blocks_done * AUDIO_BLOCK_FRAMES; }

void audio_copy(uint8_t *dst, uint32_t first_frame, uint32_t frames)
{
  for (uint32_t f = first_frame; f != first_frame + frames; f++) {
    uint32_t v = (uint32_t)ring[f % AUDIO_RING_FRAMES];
    *dst++ = (uint8_t)v;
    *dst++ = (uint8_t)(v >> 8);
    *dst++ = (uint8_t)(v >> 16);
  }
}

void audio_get_stats(audio_stats_t *s)
{
  __disable_irq();
  *s = stats;
  stats.peak_load = 0.0f;
  __enable_irq();
}
