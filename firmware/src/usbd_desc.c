/* What the device tells the PC about itself: IDs, names and serial number. */
#include "usbd_desc.h"
#include "usbd_core.h"

/* ST's IDs for its USB audio example. Fine for testing, not for a product. */
#define VID 0x0483
#define PID 0x5730

__ALIGN_BEGIN static uint8_t device_desc[USB_LEN_DEV_DESC] __ALIGN_END = {
  USB_LEN_DEV_DESC, USB_DESC_TYPE_DEVICE,
  0x00, 0x02,             /* USB 2.0 */
  0xEF, 0x02, 0x01,       /* class is given per group of interfaces */
  USB_MAX_EP0_SIZE,
  LOBYTE(VID), HIBYTE(VID),
  LOBYTE(PID), HIBYTE(PID),
  0x00, 0x04,             /* device version; new descriptors need a new one */
  USBD_IDX_MFC_STR, USBD_IDX_PRODUCT_STR, USBD_IDX_SERIAL_STR,
  USBD_MAX_NUM_CONFIGURATION};

__ALIGN_BEGIN static uint8_t langid_desc[USB_LEN_LANGID_STR_DESC] __ALIGN_END = {
  USB_LEN_LANGID_STR_DESC, USB_DESC_TYPE_STRING, 0x09, 0x04}; /* US English */

__ALIGN_BEGIN static uint8_t str_desc[USBD_MAX_STR_DESC_SIZ] __ALIGN_END;

static uint8_t *string(const char *s, uint16_t *len)
{
  USBD_GetString((uint8_t *)s, str_desc, len);
  return str_desc;
}

static uint8_t *get_device(USBD_SpeedTypeDef speed, uint16_t *len)
{
  (void)speed;
  *len = sizeof(device_desc);
  return device_desc;
}

static uint8_t *get_langid(USBD_SpeedTypeDef speed, uint16_t *len)
{
  (void)speed;
  *len = sizeof(langid_desc);
  return langid_desc;
}

/* 12 hex digits built from the chip's unique ID, the same way ST's bootloader does it. */
static uint8_t *get_serial(USBD_SpeedTypeDef speed, uint16_t *len)
{
  (void)speed;
  static const char hex[] = "0123456789ABCDEF";
  uint32_t a = HAL_GetUIDw0() + HAL_GetUIDw2();
  uint32_t b = HAL_GetUIDw1();
  char s[13];
  for (int i = 0; i < 8; i++) s[i] = hex[(a >> (28 - 4 * i)) & 0xF];
  for (int i = 0; i < 4; i++) s[8 + i] = hex[(b >> (28 - 4 * i)) & 0xF];
  s[12] = '\0';
  return string(s, len);
}

static uint8_t *get_manufacturer(USBD_SpeedTypeDef speed, uint16_t *len) { (void)speed; return string("payman-ap", len); }
static uint8_t *get_product(USBD_SpeedTypeDef speed, uint16_t *len) { (void)speed; return string("STM32F4 Audio Streamer", len); }
static uint8_t *get_config(USBD_SpeedTypeDef speed, uint16_t *len) { (void)speed; return string("Audio config", len); }
static uint8_t *get_interface(USBD_SpeedTypeDef speed, uint16_t *len) { (void)speed; return string("Audio interface", len); }

USBD_DescriptorsTypeDef usb_descriptors = {
  get_device, get_langid, get_manufacturer, get_product, get_serial, get_config, get_interface};
