/* Wiring: PB13 = SCK, PB12 = WS, PB15 = SD (shared by both mics).
 * The same port also plays sound: PB14 = data to the PCM5102 DAC, see audio_out.c.
 * L/R pin to GND = left channel, L/R pin to 3.3V = right channel. */
#include "mic_input.h"
#include "audio_out.h"
#include "stm32f4xx_hal.h"

static I2S_HandleTypeDef hi2s;
static DMA_HandleTypeDef hdma;

_Static_assert(MIC_RING_FRAMES == AUDIO_OUT_RING_FRAMES, "recording and playback must run in step");

/* The hardware delivers each 32-bit slot as two 16-bit halves, high half first. */
static volatile uint16_t ring[MIC_RING_FRAMES][MIC_CHANNELS][2];
static uint32_t frames_captured;
static uint32_t last_pos_frames;

/* Debug aid: set to 1 with the debugger to send a frame counter instead of sound
 * (left = counter, right = -counter). Lost or repeated frames then show up exactly. */
volatile uint32_t mic_test_signal;

int mic_start(void)
{
  hi2s.Instance = SPI2;
  hi2s.Init.Mode = I2S_MODE_MASTER_RX;
  hi2s.Init.Standard = I2S_STANDARD_PHILIPS;
  hi2s.Init.DataFormat = I2S_DATAFORMAT_24B; /* 24 bits in a 32-bit slot */
  hi2s.Init.MCLKOutput = I2S_MCLKOUTPUT_DISABLE;
  hi2s.Init.AudioFreq = MIC_SAMPLE_RATE_HZ;
  hi2s.Init.CPOL = I2S_CPOL_LOW;
  hi2s.Init.ClockSource = I2S_CLOCK_PLL;
  hi2s.Init.FullDuplexMode = I2S_FULLDUPLEXMODE_ENABLE;
  if (HAL_I2S_Init(&hi2s) != HAL_OK) return -1;

  if (hi2s.hdmarx == NULL || hi2s.hdmatx == NULL) return -1; /* setup below failed */
  if (HAL_I2SEx_TransmitReceive_DMA(&hi2s, audio_out_buffer(), (uint16_t *)ring,
                                    MIC_RING_FRAMES * MIC_CHANNELS) != HAL_OK) return -1;
  return 0;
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
  io.Pin = GPIO_PIN_15;
  io.Pull = GPIO_PULLDOWN; /* the mics release the line after their 24 bits */
  HAL_GPIO_Init(GPIOB, &io);

  hdma.Instance = DMA1_Stream3;
  hdma.Init.Channel = DMA_CHANNEL_0;
  hdma.Init.Direction = DMA_PERIPH_TO_MEMORY;
  hdma.Init.PeriphInc = DMA_PINC_DISABLE;
  hdma.Init.MemInc = DMA_MINC_ENABLE;
  hdma.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
  hdma.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
  hdma.Init.Mode = DMA_CIRCULAR;
  hdma.Init.Priority = DMA_PRIORITY_VERY_HIGH;
  hdma.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
  if (HAL_DMA_Init(&hdma) != HAL_OK) return;
  __HAL_LINKDMA(h, hdmarx, hdma);
  if (audio_out_init(h) != 0) return;
  HAL_NVIC_SetPriority(DMA1_Stream3_IRQn, MIC_IRQ_PRIORITY, 0);
  HAL_NVIC_EnableIRQ(DMA1_Stream3_IRQn);
}

uint32_t mic_frames_captured(void)
{
  uint32_t halfwords = sizeof(ring) / 2 - __HAL_DMA_GET_COUNTER(&hdma);
  uint32_t pos_frames = halfwords / (MIC_CHANNELS * 2);
  frames_captured += (pos_frames - last_pos_frames) & (MIC_RING_FRAMES - 1);
  last_pos_frames = pos_frames;
  return frames_captured;
}

void mic_copy(uint8_t *dst, uint32_t first_frame, uint32_t frames)
{
  for (uint32_t f = first_frame; f != first_frame + frames; f++) {
    for (uint32_t ch = 0; ch < MIC_CHANNELS; ch++) {
      volatile uint16_t *s = ring[f & (MIC_RING_FRAMES - 1)][ch];
      uint32_t v = ((uint32_t)s[0] << 8) | (s[1] >> 8);
      if (mic_test_signal) {
        uint32_t count = f & 0x3FFFFF;
        v = ch == 0 ? count : 0U - count;
      }
      *dst++ = (uint8_t)v;
      *dst++ = (uint8_t)(v >> 8);
      *dst++ = (uint8_t)(v >> 16);
    }
  }
}

/* Twice per ring buffer: keeps the frame count right while the PC is not recording,
 * and refills the half that has just been played. */
void HAL_I2SEx_TxRxHalfCpltCallback(I2S_HandleTypeDef *h)
{
  (void)h;
  mic_frames_captured();
  audio_out_fill(0);
}

void HAL_I2SEx_TxRxCpltCallback(I2S_HandleTypeDef *h)
{
  (void)h;
  mic_frames_captured();
  audio_out_fill(1);
}

void DMA1_Stream3_IRQHandler(void) { HAL_DMA_IRQHandler(&hdma); }
