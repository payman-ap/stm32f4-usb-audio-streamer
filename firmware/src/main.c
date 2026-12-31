/* STM32F4 Audio Streamer: two microphones, combined into one USB microphone,
 * and a USB speaker for the PCM5102 (both 48 kHz, 24-bit), with settings over USB.
 *
 * LED on PC13: steady on = the PC is recording or playing, slow blink = connected to the PC,
 * fast blink = waiting for USB, off = setup failed. */
#include "audio_io.h"
#include "mic_dsp.h"
#include "presets.h"
#include "settings.h"
#include "soundboard.h"
#include "stm32f4xx_hal.h"
#include "usb_audio.h"
#include "usb_control.h"
#include "usbd_core.h"
#include "usbd_desc.h"
#include <math.h>
#include <string.h>

static USBD_HandleTypeDef usb;

static void fail(void)
{
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);
  while (1) { }
}

/* 25 MHz crystal -> 96 MHz CPU, 48 MHz USB */
static void clock_init(void)
{
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  RCC_OscInitTypeDef osc = {0};
  osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  osc.HSEState = RCC_HSE_ON;
  osc.PLL.PLLState = RCC_PLL_ON;
  osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  osc.PLL.PLLM = 25;
  osc.PLL.PLLN = 192;
  osc.PLL.PLLP = RCC_PLLP_DIV2;
  osc.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&osc) != HAL_OK) fail();

  RCC_ClkInitTypeDef clk = {0};
  clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
  clk.APB1CLKDivider = RCC_HCLK_DIV2;
  clk.APB2CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_3) != HAL_OK) fail();
}

static void led_init(void)
{
  __HAL_RCC_GPIOC_CLK_ENABLE();
  GPIO_InitTypeDef io = {0};
  io.Pin = GPIO_PIN_13;
  io.Mode = GPIO_MODE_OUTPUT_PP;
  io.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET); /* LED is active low */
  HAL_GPIO_Init(GPIOC, &io);
}

/* Hands changed settings to the sound processing. */
static void apply_settings(void)
{
  static mic_config_t used;
  static bool first = true;
  mic_config_t c;
  memset(&c, 0, sizeof(c)); /* also the padding, for memcmp */
  c.mode = (mic_mode_t)settings[SET_MODE];
  c.angle_deg = settings[SET_ANGLE];
  c.front_mic_2 = settings[SET_FRONT] != 0;
  c.trim_db = settings[SET_TRIM] * 0.1f;
  c.noise_db = settings[SET_NOISE];
  c.voice = (voice_effect_t)settings[SET_VOICE];
  for (unsigned i = 0; i < EQ_BANDS; i++) c.eq_db[i] = settings[SET_EQ_ON] ? settings[SET_EQ + i] : 0;
  c.gain_db = settings[SET_GAIN];
  c.mute = settings[SET_MUTE] != 0;
  if (!first && memcmp(&c, &used, sizeof(c)) == 0) return;
  if (mic_dsp_configure(&c)) {
    memcpy(&used, &c, sizeof(c));
    first = false;
  }
}

/* The volume that the PC sets; the lowest value counts as silent. */
static void apply_volume(void)
{
  static int16_t used = 1; /* never a valid volume */
  int16_t v = usb_audio_muted() || usb_audio_volume() <= -60 * 256 ? INT16_MIN : usb_audio_volume();
  if (v == used) return;
  used = v;
  audio_play_set_gain(v == INT16_MIN ? 0.0f : v == 0 ? 1.0f : powf(10.0f, (float)v / (256.0f * 20.0f)));
}

static int16_t power_to_cdb(float power) { return (int16_t)(1000.0f * log10f(power + 1e-13f)); }

static void update_status(float cpu_load)
{
  audio_stats_t a;
  audio_get_stats(&a);
  status_report_t s = {0};
  s.streaming = usb_audio_recording();
  s.mic_cdb[0] = power_to_cdb(a.mic_power[0]);
  s.mic_cdb[1] = power_to_cdb(a.mic_power[1]);
  s.out_cdb = power_to_cdb(a.out_power);
  s.limiter_cdb = power_to_cdb(a.limiter_gain * a.limiter_gain);
  s.dsp_permille = (uint16_t)(1000.0f * a.load);
  s.dsp_peak_permille = (uint16_t)(1000.0f * a.peak_load);
  s.cpu_permille = (uint16_t)(1000.0f * cpu_load);
  s.late_blocks = a.late_blocks;
  s.usb_resyncs = usb_resyncs;
  s.usb_missed = usb_packets_missed;
  s.playing = usb_audio_playing();
  s.muted = usb_audio_muted();
  s.volume_cdb = (int16_t)(usb_audio_volume() * 100 / 256);
  s.play_cdb[0] = power_to_cdb(a.play_power[0]);
  s.play_cdb[1] = power_to_cdb(a.play_power[1]);
  s.play_waiting = (uint16_t)a.play_waiting;
  s.play_dropouts = a.play_dropouts;
  float progress;
  s.sound = (int8_t)soundboard_playing(&progress);
  s.sound_percent = (uint8_t)(100.0f * progress);
  control_set_status(&s);
}

static void update_led(uint32_t now_ms)
{
  uint32_t half_period = usb.dev_state == USBD_STATE_CONFIGURED ? 500U : 100U;
  bool on = usb_audio_recording() || usb_audio_playing() || (now_ms / half_period) % 2U == 0U;
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, on ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

int main(void)
{
  HAL_Init();
  led_init();
  clock_init();
  settings_load();

  if (audio_start() != 0) fail();
  if (USBD_Init(&usb, &usb_descriptors, 0) != USBD_OK) fail();
  if (USBD_RegisterClass(&usb, &usb_audio_class) != USBD_OK) fail();
  if (USBD_Start(&usb) != USBD_OK) fail();

  /* The processor load is measured by what is left: this loop normally takes a few cycles
   * per turn, and a longer turn means that something else was running. */
  uint32_t last = DWT->CYCCNT, window_start = last, idle = 0;
  uint32_t last_ms = HAL_GetTick();
  while (1) {
    uint32_t now = DWT->CYCCNT;
    if (now - last < 60U) idle += now - last;
    last = now;

    uint32_t now_ms = HAL_GetTick();
    if (now_ms == last_ms) continue;
    last_ms = now_ms;

    apply_settings();
    apply_volume();
    settings_poll(now_ms);
    presets_poll();
    if (now_ms % 50U == 0U) {
      update_led(now_ms);
      uint32_t window = DWT->CYCCNT - window_start;
      update_status(1.0f - (float)idle / (float)window);
      window_start += window;
      idle = 0;
    }
  }
}

void SysTick_Handler(void) { HAL_IncTick(); }
