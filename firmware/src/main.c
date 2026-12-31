/* STM32F4 Audio Streamer: two I2S microphones as a USB microphone (48 kHz, 24-bit, stereo).
 *
 * LED on PC13: steady on = the PC is recording, slow blink = connected to the PC,
 * fast blink = waiting for USB, off = setup failed. */
#include "mic_input.h"
#include "stm32f4xx_hal.h"
#include "usb_mic.h"
#include "usbd_core.h"
#include "usbd_desc.h"

extern PCD_HandleTypeDef hpcd;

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

int main(void)
{
  HAL_Init();
  led_init();
  clock_init();

  if (mic_start() != 0) fail();
  if (USBD_Init(&usb, &usb_descriptors, 0) != USBD_OK) fail();
  if (USBD_RegisterClass(&usb, &usb_mic_class) != USBD_OK) fail();
  if (USBD_Start(&usb) != USBD_OK) fail();

  while (1) {
    if (usb_mic_streaming()) {
      HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_RESET);
      HAL_Delay(50);
    } else {
      HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
      HAL_Delay(usb.dev_state == USBD_STATE_CONFIGURED ? 500 : 100);
    }
  }
}

void SysTick_Handler(void) { HAL_IncTick(); }
void OTG_FS_IRQHandler(void) { HAL_PCD_IRQHandler(&hpcd); }
