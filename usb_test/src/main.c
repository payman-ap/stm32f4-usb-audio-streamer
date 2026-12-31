/* USB test for the STM32F411 Black Pill.
 *
 * Shows up in Windows as a serial (COM) port and echoes back every byte it receives.
 * LED on PC13: slow blink = connected to the PC, fast blink = waiting for USB,
 * steady on = clock or USB setup failed. */
#include "stm32f4xx_hal.h"
#include "usbd_cdc.h"
#include "usbd_core.h"
#include "usbd_desc.h"

extern PCD_HandleTypeDef hpcd;

static USBD_HandleTypeDef usb;
static uint8_t packet[CDC_DATA_FS_MAX_PACKET_SIZE];
static USBD_CDC_LineCodingTypeDef line_coding = {115200, 0, 0, 8};

/* Read these with the debugger to see what the device handled. */
volatile uint32_t rx_bytes;
volatile uint32_t tx_bytes;

static void fail(void)
{
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_RESET);
  while (1) { }
}

/* ---- USB serial callbacks (called from the USB interrupt) ---- */

static int8_t cdc_init(void)
{
  USBD_CDC_SetTxBuffer(&usb, packet, 0);
  USBD_CDC_SetRxBuffer(&usb, packet);
  return USBD_OK;
}

static int8_t cdc_deinit(void) { return USBD_OK; }

static int8_t cdc_control(uint8_t cmd, uint8_t *buf, uint16_t len)
{
  /* The baud rate has no meaning here, but Windows expects to read back what it set. */
  if (cmd == CDC_SET_LINE_CODING && len >= 7) {
    line_coding.bitrate = buf[0] | (buf[1] << 8) | (buf[2] << 16) | ((uint32_t)buf[3] << 24);
    line_coding.format = buf[4];
    line_coding.paritytype = buf[5];
    line_coding.datatype = buf[6];
  } else if (cmd == CDC_GET_LINE_CODING) {
    buf[0] = line_coding.bitrate;
    buf[1] = line_coding.bitrate >> 8;
    buf[2] = line_coding.bitrate >> 16;
    buf[3] = line_coding.bitrate >> 24;
    buf[4] = line_coding.format;
    buf[5] = line_coding.paritytype;
    buf[6] = line_coding.datatype;
  }
  return USBD_OK;
}

/* Send the packet straight back. The next one is accepted only after this one has
 * left, so the PC is slowed down instead of data being lost. */
static int8_t cdc_receive(uint8_t *buf, uint32_t *len)
{
  rx_bytes += *len;
  if (*len == 0) {
    USBD_CDC_ReceivePacket(&usb);
    return USBD_OK;
  }
  USBD_CDC_SetTxBuffer(&usb, buf, *len);
  USBD_CDC_TransmitPacket(&usb);
  return USBD_OK;
}

static int8_t cdc_transmit_done(uint8_t *buf, uint32_t *len, uint8_t ep)
{
  (void)buf;
  (void)ep;
  tx_bytes += *len;
  USBD_CDC_ReceivePacket(&usb);
  return USBD_OK;
}

static USBD_CDC_ItfTypeDef cdc_ops = {
  cdc_init, cdc_deinit, cdc_control, cdc_receive, cdc_transmit_done};

/* ---- Setup ---- */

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

  if (USBD_Init(&usb, &usb_descriptors, 0) != USBD_OK) fail();
  if (USBD_RegisterClass(&usb, USBD_CDC_CLASS) != USBD_OK) fail();
  if (USBD_CDC_RegisterInterface(&usb, &cdc_ops) != USBD_OK) fail();
  if (USBD_Start(&usb) != USBD_OK) fail();

  while (1) {
    HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
    HAL_Delay(usb.dev_state == USBD_STATE_CONFIGURED ? 500 : 100);
  }
}

void SysTick_Handler(void) { HAL_IncTick(); }
void OTG_FS_IRQHandler(void) { HAL_PCD_IRQHandler(&hpcd); }
