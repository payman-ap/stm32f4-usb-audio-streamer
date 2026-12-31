#include "usb_control.h"
#include "settings.h"
#include "soundboard.h"
#include "stm32f4xx_hal.h"
#include "usbd_core.h"
#include "usbd_ioreq.h"
#include <string.h>

#define REPORT_BYTES     64U
#define HID_GET_REPORT   0x01U
#define HID_SET_REPORT   0x09U
#define HID_SET_IDLE     0x0AU
#define DESC_HID         0x21U
#define DESC_HID_REPORT  0x22U

const uint8_t control_hid_desc[] = {
  0x06, 0x00, 0xFF, 0x09, 0x01, 0xA1, 0x01,          /* vendor page, collection */
  0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x3F, /* 63 bytes */
  0x85, 0x01, 0x09, 0x01, 0xB1, 0x02,                /* feature reports 1 to 4 */
  0x85, 0x02, 0x09, 0x02, 0xB1, 0x02,
  0x85, 0x03, 0x09, 0x03, 0xB1, 0x02,
  0x85, 0x04, 0x09, 0x04, 0xB1, 0x02,
  0xC0};
_Static_assert(sizeof(control_hid_desc) == CONTROL_HID_DESC_BYTES, "Windows refuses a wrong length");

__ALIGN_BEGIN static uint8_t reply[REPORT_BYTES] __ALIGN_END;
__ALIGN_BEGIN static uint8_t received[REPORT_BYTES] __ALIGN_END;
static uint32_t receiving;
static status_report_t status = {.report = 3};

void control_set_status(const status_report_t *s)
{
  __disable_irq();
  status = *s;
  status.report = 3;
  __enable_irq();
}

static void send(USBD_HandleTypeDef *pdev, const USBD_SetupReqTypedef *req, const uint8_t *data, uint32_t bytes)
{
  USBD_CtlSendData(pdev, (uint8_t *)data, MIN(bytes, req->wLength));
}

bool control_setup(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req, const uint8_t *hid_descriptor)
{
  const uint8_t low = LOBYTE(req->wValue), high = HIBYTE(req->wValue);

  if ((req->bmRequest & USB_REQ_TYPE_MASK) == USB_REQ_TYPE_STANDARD) {
    if (req->bRequest != USB_REQ_GET_DESCRIPTOR) return false;
    if (high == DESC_HID) send(pdev, req, hid_descriptor, hid_descriptor[0]);
    else if (high == DESC_HID_REPORT) send(pdev, req, control_hid_desc, sizeof(control_hid_desc));
    else return false;
    return true;
  }

  switch (req->bRequest) {
    case HID_SET_IDLE:
      return true;
    case HID_SET_REPORT:
      if (low != 1U || req->wLength < 4U || req->wLength > REPORT_BYTES) return false;
      receiving = req->wLength;
      USBD_CtlPrepareRx(pdev, received, receiving);
      return true;
    case HID_GET_REPORT:
      memset(reply, 0, sizeof(reply));
      reply[0] = low;
      if (low == 2U) {
        reply[1] = CONTROL_PROTOCOL_VERSION;
        reply[2] = SET_COUNT;
        for (unsigned i = 0; i < SET_COUNT; i++) {
          reply[3U + 2U * i] = (uint8_t)settings[i];
          reply[4U + 2U * i] = (uint8_t)((uint16_t)settings[i] >> 8);
        }
      } else if (low == 3U) {
        memcpy(reply, &status, sizeof(status));
      } else if (low == 4U) {
        uint32_t used = 2;
        for (uint32_t i = 0; i < sound_count; i++) {
          const uint32_t bytes = strlen(sounds[i].name) + 1U;
          if (used + bytes > sizeof(reply)) break;
          memcpy(&reply[used], sounds[i].name, bytes);
          used += bytes;
          reply[1]++;
        }
      } else {
        return false;
      }
      send(pdev, req, reply, sizeof(reply));
      return true;
    default:
      return false;
  }
}

void control_data_received(void)
{
  if (receiving >= 4U && received[0] == 1U) {
    const int16_t value = (int16_t)(received[2] | (received[3] << 8));
    if (received[1] == CONTROL_PLAY) soundboard_play(value);
    else settings_set(received[1], value);
  }
  receiving = 0;
}
