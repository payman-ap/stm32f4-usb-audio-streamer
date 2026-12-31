/* Every 1 ms the PC collects one packet of audio. The mics run from the board's crystal
 * and USB from the PC's clock, so the two drift slowly apart. Packets normally hold 48
 * frames; sending 47 or 49 now and then keeps up with the drift without losing sound. */
#include "usb_mic.h"
#include "audio_io.h"
#include "usb_control.h"
#include "usbd_core.h"
#include "usbd_ctlreq.h"

#define EP_AUDIO        0x81U
#define EP_CONTROL      0x82U /* required for HID, but never sends anything */
#define ITF_AUDIO       0U
#define ITF_STREAMING   1U
#define ITF_HID         2U

#define FRAMES_PER_PACKET  (AUDIO_FS_HZ / 1000U)
#define MAX_PACKET_FRAMES  (FRAMES_PER_PACKET + 1U)
#define MAX_PACKET_BYTES   (MAX_PACKET_FRAMES * AUDIO_BYTES_PER_FRAME)
#define TARGET_FRAMES      256U  /* wanted delay between recording and sending: 5.3 ms.
                                    One block to collect, less than one to process it. */
#define TOLERANCE_FRAMES   24U

#define W16(x) LOBYTE(x), HIBYTE(x)
#define CONFIG_BYTES 133U
#define HID_OFFSET   (CONFIG_BYTES - 16U)

__ALIGN_BEGIN static uint8_t config_desc[CONFIG_BYTES] __ALIGN_END = {
  /* Configuration: 3 interfaces, powered by the bus, 100 mA */
  9, USB_DESC_TYPE_CONFIGURATION, W16(CONFIG_BYTES), 3, 1, 0, 0x80, 50,

  /* Interfaces 0 and 1 belong together: audio */
  8, 0x0B, ITF_AUDIO, 2, 0x01, 0x00, 0x00, 0,

  /* Interface 0: audio control */
  9, USB_DESC_TYPE_INTERFACE, ITF_AUDIO, 0, 0, 0x01, 0x01, 0x00, 0,
  9, 0x24, 0x01, W16(0x0100), W16(9 + 12 + 9), 1, ITF_STREAMING,
  /*   input terminal 1: microphone, one channel */
  12, 0x24, 0x02, 1, W16(0x0201), 0, 1, W16(0x0000), 0, 0,
  /*   output terminal 2: to the PC, fed by terminal 1 */
  9, 0x24, 0x03, 2, W16(0x0101), 0, 1, 0,

  /* Interface 1, setting 0: not streaming */
  9, USB_DESC_TYPE_INTERFACE, ITF_STREAMING, 0, 0, 0x01, 0x02, 0x00, 0,
  /* Interface 1, setting 1: streaming PCM from terminal 2 */
  9, USB_DESC_TYPE_INTERFACE, ITF_STREAMING, 1, 1, 0x01, 0x02, 0x00, 0,
  7, 0x24, 0x01, 2, 1, W16(0x0001),
  11, 0x24, 0x02, 1, 1, AUDIO_BYTES_PER_FRAME, 8 * AUDIO_BYTES_PER_FRAME, 1,
  W16(AUDIO_FS_HZ & 0xFFFF), AUDIO_FS_HZ >> 16,
  /*   endpoint: isochronous, asynchronous, every 1 ms */
  9, USB_DESC_TYPE_ENDPOINT, EP_AUDIO, 0x05, W16(MAX_PACKET_BYTES), 1, 0, 0,
  7, 0x25, 0x01, 0x00, 0, W16(0),

  /* Interface 2: settings and status, see usb_control.h */
  9, USB_DESC_TYPE_INTERFACE, ITF_HID, 0, 1, 0x03, 0x00, 0x00, 0,
  9, 0x21, W16(0x0111), 0, 1, 0x22, W16(CONTROL_HID_DESC_BYTES),
  7, USB_DESC_TYPE_ENDPOINT, EP_CONTROL, 0x03, W16(8), 10,
};

__ALIGN_BEGIN static uint8_t packet[MAX_PACKET_BYTES] __ALIGN_END;
static uint32_t packet_bytes;
static uint32_t read_frame;
static uint8_t alt_setting;

volatile uint32_t usb_packets_sent;
volatile uint32_t usb_packets_missed; /* the PC did not collect a packet; it is sent again */
volatile uint32_t usb_resyncs;        /* sound was lost because the PC fell too far behind */

int usb_mic_streaming(void) { return alt_setting != 0; }

static void send_next_packet(USBD_HandleTypeDef *pdev)
{
  uint32_t captured = audio_frames_captured();
  uint32_t waiting = captured - read_frame;

  int32_t ready = (int32_t)(audio_frames_ready() - read_frame);

  if (ready < (int32_t)MAX_PACKET_FRAMES || waiting > AUDIO_RING_FRAMES - AUDIO_BLOCK_FRAMES) {
    usb_resyncs++;
    read_frame = captured - TARGET_FRAMES;
    waiting = TARGET_FRAMES;
  }

  uint32_t frames = FRAMES_PER_PACKET;
  if (waiting > TARGET_FRAMES + TOLERANCE_FRAMES) frames++;
  if (waiting < TARGET_FRAMES - TOLERANCE_FRAMES) frames--;

  audio_copy(packet, read_frame, frames);
  read_frame += frames;
  packet_bytes = frames * AUDIO_BYTES_PER_FRAME;
  USBD_LL_Transmit(pdev, EP_AUDIO, packet, packet_bytes);
}

static void set_streaming(USBD_HandleTypeDef *pdev, uint8_t alt)
{
  if (alt_setting) {
    USBD_LL_FlushEP(pdev, EP_AUDIO);
    USBD_LL_CloseEP(pdev, EP_AUDIO);
  }
  alt_setting = alt;
  if (alt) {
    USBD_LL_OpenEP(pdev, EP_AUDIO, USBD_EP_TYPE_ISOC, MAX_PACKET_BYTES);
    read_frame = audio_frames_captured() - TARGET_FRAMES;
    send_next_packet(pdev);
  }
}

static uint8_t init(USBD_HandleTypeDef *pdev, uint8_t cfg)
{
  (void)cfg;
  alt_setting = 0;
  USBD_LL_OpenEP(pdev, EP_CONTROL, USBD_EP_TYPE_INTR, 8);
  return USBD_OK;
}

static uint8_t deinit(USBD_HandleTypeDef *pdev, uint8_t cfg)
{
  (void)cfg;
  set_streaming(pdev, 0);
  USBD_LL_CloseEP(pdev, EP_CONTROL);
  return USBD_OK;
}

static uint8_t setup(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req)
{
  static uint8_t reply[2];
  uint8_t itf = LOBYTE(req->wIndex);

  if ((req->bmRequest & 0x1FU) == USB_REQ_RECIPIENT_INTERFACE && itf == ITF_HID &&
      control_setup(pdev, req, &config_desc[HID_OFFSET])) return USBD_OK;

  if ((req->bmRequest & USB_REQ_TYPE_MASK) == USB_REQ_TYPE_STANDARD) {
    switch (req->bRequest) {
      case USB_REQ_GET_STATUS:
        reply[0] = reply[1] = 0;
        USBD_CtlSendData(pdev, reply, 2);
        return USBD_OK;
      case USB_REQ_GET_INTERFACE:
        reply[0] = itf == ITF_STREAMING ? alt_setting : 0;
        USBD_CtlSendData(pdev, reply, 1);
        return USBD_OK;
      case USB_REQ_SET_INTERFACE:
        if (itf == ITF_STREAMING && req->wValue <= 1) {
          set_streaming(pdev, (uint8_t)req->wValue);
          return USBD_OK;
        }
        if (itf != ITF_STREAMING && req->wValue == 0) return USBD_OK;
        break;
      case USB_REQ_CLEAR_FEATURE:
        return USBD_OK;
      default:
        break;
    }
  }
  /* There are no audio controls: one fixed sample rate, volume is handled by the PC. */
  USBD_CtlError(pdev, req);
  return USBD_FAIL;
}

static uint8_t control_received(USBD_HandleTypeDef *pdev)
{
  (void)pdev;
  control_data_received();
  return USBD_OK;
}

static uint8_t data_in(USBD_HandleTypeDef *pdev, uint8_t ep)
{
  if (ep == (EP_AUDIO & 0x0F) && alt_setting) {
    usb_packets_sent++;
    send_next_packet(pdev);
  }
  return USBD_OK;
}

static uint8_t iso_in_incomplete(USBD_HandleTypeDef *pdev, uint8_t ep)
{
  (void)ep;
  if (alt_setting) {
    usb_packets_missed++;
    USBD_LL_Transmit(pdev, EP_AUDIO, packet, packet_bytes);
  }
  return USBD_OK;
}

static uint8_t *get_config_desc(uint16_t *len)
{
  *len = sizeof(config_desc);
  return config_desc;
}

USBD_ClassTypeDef usb_mic_class = {
  .Init = init,
  .DeInit = deinit,
  .Setup = setup,
  .EP0_RxReady = control_received,
  .DataIn = data_in,
  .IsoINIncomplete = iso_in_incomplete,
  .GetHSConfigDescriptor = get_config_desc,
  .GetFSConfigDescriptor = get_config_desc,
  .GetOtherSpeedConfigDescriptor = get_config_desc,
};
