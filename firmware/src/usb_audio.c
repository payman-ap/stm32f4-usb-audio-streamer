/* Every 1 ms the PC collects one packet from the microphone and sends one for the speaker.
 * The sound runs from the board's crystal and USB from the PC's clock, so the two drift
 * slowly apart. Nothing is lost, because the packet sizes follow the board:
 *   Microphone: packets normally hold 48 frames; the board sends 47 or 49 now and then.
 *   Speaker: a feedback endpoint tells the PC how many frames to send. */
#include "usb_audio.h"
#include "audio_io.h"
#include "usb_control.h"
#include "usbd_core.h"
#include "usbd_ctlreq.h"

#define EP_MIC          0x81U
#define EP_CONTROL      0x82U /* required for HID, but never sends anything */
#define EP_FEEDBACK     0x83U
#define EP_SPEAKER      0x01U

enum { ITF_AUDIO, ITF_MIC, ITF_SPEAKER, ITF_HID, ITF_COUNT };
enum { MIC_IN = 1, MIC_TO_PC, PC_IN, SPEAKER_CONTROL, SPEAKER_OUT }; /* audio entities */

#define FRAMES_PER_PACKET  (AUDIO_FS_HZ / 1000U)
#define MAX_PACKET_FRAMES  (FRAMES_PER_PACKET + 1U)
#define MIC_PACKET_BYTES   (MAX_PACKET_FRAMES * AUDIO_BYTES_PER_FRAME)
#define SPK_PACKET_BYTES   (MAX_PACKET_FRAMES * PLAY_BYTES_PER_FRAME)
/* Wanted delay between recording and sending: 7 ms. One block to collect, up to one to
 * process it, one packet and the tolerance: 128 + 128 + 49 + 24 = 329 frames. */
#define TARGET_FRAMES      336U
#define TOLERANCE_FRAMES   24U
_Static_assert(TARGET_FRAMES >= 2U * AUDIO_BLOCK_FRAMES + MAX_PACKET_FRAMES + TOLERANCE_FRAMES, "too little time to process");
#define FEEDBACK_REFRESH   3U    /* the PC asks every 2^3 = 8 ms */

/* Volume in 1/256 dB */
#define VOLUME_MIN    (-60 * 256)
#define VOLUME_MAX    0
#define VOLUME_STEP   64
#define VOLUME_START  (-30 * 256) /* until the PC sets it; quiet, in case of headphones */

#define W16(x) LOBYTE(x), HIBYTE(x)
#define CONTROL_BYTES  (10U + 12U + 9U + 12U + 10U + 9U)
#define CONFIG_BYTES   (9U + 8U + 9U + CONTROL_BYTES + 52U + 61U + 25U)
#define HID_OFFSET     (CONFIG_BYTES - 16U)

/* The two interfaces for sound have the same structure */
#define STREAM_INTERFACE(itf, endpoints, terminal, channels)                              \
  9, USB_DESC_TYPE_INTERFACE, itf, 0, 0, 0x01, 0x02, 0x00, 0,         /* not streaming */ \
  9, USB_DESC_TYPE_INTERFACE, itf, 1, endpoints, 0x01, 0x02, 0x00, 0, /* streaming */     \
  7, 0x24, 0x01, terminal, 1, W16(0x0001),                            /* PCM */           \
  11, 0x24, 0x02, 1, channels, 3, 24, 1, W16(AUDIO_FS_HZ & 0xFFFF), AUDIO_FS_HZ >> 16

__ALIGN_BEGIN static uint8_t config_desc[] __ALIGN_END = {
  /* Configuration: powered by the bus, 100 mA */
  9, USB_DESC_TYPE_CONFIGURATION, W16(CONFIG_BYTES), ITF_COUNT, 1, 0, 0x80, 50,

  /* Interfaces 0 to 2 belong together: audio */
  8, 0x0B, ITF_AUDIO, 3, 0x01, 0x00, 0x00, 0,

  /* Interface 0: audio control */
  9, USB_DESC_TYPE_INTERFACE, ITF_AUDIO, 0, 0, 0x01, 0x01, 0x00, 0,
  10, 0x24, 0x01, W16(0x0100), W16(CONTROL_BYTES), 2, ITF_MIC, ITF_SPEAKER,
  /*   microphone, one channel -> PC */
  12, 0x24, 0x02, MIC_IN, W16(0x0201), 0, 1, W16(0x0000), 0, 0,
  9, 0x24, 0x03, MIC_TO_PC, W16(0x0101), 0, MIC_IN, 0,
  /*   PC, left and right -> mute and volume -> speaker */
  12, 0x24, 0x02, PC_IN, W16(0x0101), 0, 2, W16(0x0003), 0, 0,
  10, 0x24, 0x06, SPEAKER_CONTROL, PC_IN, 1, 0x03, 0, 0, 0,
  9, 0x24, 0x03, SPEAKER_OUT, W16(0x0301), 0, SPEAKER_CONTROL, 0,

  /* Interface 1: microphone; isochronous, asynchronous, every 1 ms */
  STREAM_INTERFACE(ITF_MIC, 1, MIC_TO_PC, 1),
  9, USB_DESC_TYPE_ENDPOINT, EP_MIC, 0x05, W16(MIC_PACKET_BYTES), 1, 0, 0,
  7, 0x25, 0x01, 0x00, 0, W16(0),

  /* Interface 2: speaker, with its feedback endpoint (see send_feedback) */
  STREAM_INTERFACE(ITF_SPEAKER, 2, PC_IN, 2),
  9, USB_DESC_TYPE_ENDPOINT, EP_SPEAKER, 0x05, W16(SPK_PACKET_BYTES), 1, 0, EP_FEEDBACK,
  7, 0x25, 0x01, 0x00, 0, W16(0),
  9, USB_DESC_TYPE_ENDPOINT, EP_FEEDBACK, 0x01, W16(3), 1, FEEDBACK_REFRESH, 0,

  /* Interface 3: settings and status, see usb_control.h */
  9, USB_DESC_TYPE_INTERFACE, ITF_HID, 0, 1, 0x03, 0x00, 0x00, 0,
  9, 0x21, W16(0x0111), 0, 1, 0x22, W16(CONTROL_HID_DESC_BYTES),
  7, USB_DESC_TYPE_ENDPOINT, EP_CONTROL, 0x03, W16(8), 10,
};
_Static_assert(sizeof(config_desc) == CONFIG_BYTES, "wrong length in the descriptor");

__ALIGN_BEGIN static uint8_t mic_packet[MIC_PACKET_BYTES] __ALIGN_END;
__ALIGN_BEGIN static uint8_t spk_packet[SPK_PACKET_BYTES + 2U] __ALIGN_END;
__ALIGN_BEGIN static uint8_t feedback_packet[4] __ALIGN_END;
static uint32_t mic_bytes, read_frame;
static uint8_t mic_alt, spk_alt;
static uint32_t feedback_wait; /* milliseconds until the next feedback packet, 0 = it is ready */

static volatile int16_t volume = VOLUME_START;
static volatile uint8_t muted;
static uint8_t received[2];
static uint8_t receiving; /* the control that a SET_CUR request changes, 0 = none */

volatile uint32_t usb_packets_sent;
volatile uint32_t usb_packets_missed; /* the PC did not collect a packet; it is sent again */
volatile uint32_t usb_resyncs;        /* sound was lost because the PC fell too far behind */

bool usb_audio_recording(void) { return mic_alt != 0; }
bool usb_audio_playing(void) { return spk_alt != 0; }
int16_t usb_audio_volume(void) { return volume; }
bool usb_audio_muted(void) { return muted != 0; }

/* ---- Streaming ---- */

static void send_mic_packet(USBD_HandleTypeDef *pdev)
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

  audio_copy(mic_packet, read_frame, frames);
  read_frame += frames;
  mic_bytes = frames * AUDIO_BYTES_PER_FRAME;
  USBD_LL_Transmit(pdev, EP_MIC, mic_packet, mic_bytes);
}

/* Offered in the frame in which the PC should ask, and in the next ones until it does. */
static void send_feedback(USBD_HandleTypeDef *pdev)
{
  uint32_t f = audio_play_feedback();
  feedback_packet[0] = (uint8_t)f;
  feedback_packet[1] = (uint8_t)(f >> 8);
  feedback_packet[2] = (uint8_t)(f >> 16);
  USBD_LL_Transmit(pdev, EP_FEEDBACK, feedback_packet, 3);
}

static void stop_endpoint(USBD_HandleTypeDef *pdev, uint8_t ep)
{
  USBD_LL_FlushEP(pdev, ep);
  USBD_LL_CloseEP(pdev, ep);
}

static void set_mic(USBD_HandleTypeDef *pdev, uint8_t alt)
{
  if (mic_alt) stop_endpoint(pdev, EP_MIC);
  mic_alt = alt;
  if (alt) {
    USBD_LL_FlushEP(pdev, EP_MIC);
    USBD_LL_OpenEP(pdev, EP_MIC, USBD_EP_TYPE_ISOC, MIC_PACKET_BYTES);
    read_frame = audio_frames_captured() - TARGET_FRAMES;
    send_mic_packet(pdev);
  }
}

static void set_speaker(USBD_HandleTypeDef *pdev, uint8_t alt)
{
  if (spk_alt) {
    audio_play_stop();
    USBD_LL_CloseEP(pdev, EP_SPEAKER);
    stop_endpoint(pdev, EP_FEEDBACK);
  }
  spk_alt = alt;
  if (alt) {
    audio_play_start();
    feedback_wait = 0;
    USBD_LL_OpenEP(pdev, EP_SPEAKER, USBD_EP_TYPE_ISOC, SPK_PACKET_BYTES);
    USBD_LL_FlushEP(pdev, EP_FEEDBACK);
    USBD_LL_OpenEP(pdev, EP_FEEDBACK, USBD_EP_TYPE_ISOC, 3);
    USBD_LL_PrepareReceive(pdev, EP_SPEAKER, spk_packet, SPK_PACKET_BYTES);
    send_feedback(pdev);
  }
}

static uint8_t data_in(USBD_HandleTypeDef *pdev, uint8_t ep)
{
  if (ep == (EP_MIC & 0x0FU) && mic_alt) {
    usb_packets_sent++;
    send_mic_packet(pdev);
  } else if (ep == (EP_FEEDBACK & 0x0FU) && spk_alt) {
    feedback_wait = (1U << FEEDBACK_REFRESH) - 1U;
  }
  return USBD_OK;
}

/* The PC skipped a microphone packet: offer it again */
static uint8_t iso_in_incomplete(USBD_HandleTypeDef *pdev, uint8_t ep)
{
  if (ep == (EP_MIC & 0x0FU) && mic_alt) {
    usb_packets_missed++;
    USBD_LL_Transmit(pdev, EP_MIC, mic_packet, mic_bytes);
  }
  return USBD_OK;
}

static uint8_t start_of_frame(USBD_HandleTypeDef *pdev)
{
  if (spk_alt && feedback_wait > 0U && --feedback_wait == 0U) send_feedback(pdev);
  return USBD_OK;
}

static uint8_t data_out(USBD_HandleTypeDef *pdev, uint8_t ep)
{
  if (ep == EP_SPEAKER && spk_alt) {
    audio_play_write(spk_packet, USBD_LL_GetRxDataSize(pdev, ep) / PLAY_BYTES_PER_FRAME);
    USBD_LL_PrepareReceive(pdev, EP_SPEAKER, spk_packet, SPK_PACKET_BYTES);
  }
  return USBD_OK;
}

/* ---- Requests ---- */

static uint8_t init(USBD_HandleTypeDef *pdev, uint8_t cfg)
{
  (void)cfg;
  mic_alt = spk_alt = 0;
  receiving = 0;
  USBD_LL_OpenEP(pdev, EP_CONTROL, USBD_EP_TYPE_INTR, 8);
  return USBD_OK;
}

static uint8_t deinit(USBD_HandleTypeDef *pdev, uint8_t cfg)
{
  (void)cfg;
  set_mic(pdev, 0);
  set_speaker(pdev, 0);
  USBD_LL_CloseEP(pdev, EP_CONTROL);
  return USBD_OK;
}

/* Mute and volume of the speaker. Returns false if the request is not supported. */
static bool volume_request(USBD_HandleTypeDef *pdev, const USBD_SetupReqTypedef *req)
{
  enum { MUTE = 1, VOLUME = 2 };
  static uint8_t reply[2];
  const uint8_t control = HIBYTE(req->wValue);
  const uint16_t bytes = control == MUTE ? 1U : 2U;
  int16_t value;

  if (HIBYTE(req->wIndex) != SPEAKER_CONTROL || LOBYTE(req->wValue) != 0U) return false;
  if (control != MUTE && control != VOLUME) return false;

  switch (req->bRequest) {
    case 0x01: /* SET_CUR */
      if (req->wLength != bytes) return false;
      receiving = control;
      USBD_CtlPrepareRx(pdev, received, bytes);
      return true;
    case 0x81: value = control == MUTE ? muted : volume; break; /* GET_CUR */
    case 0x82: value = VOLUME_MIN; break;
    case 0x83: value = VOLUME_MAX; break;
    case 0x84: value = VOLUME_STEP; break;
    default: return false;
  }
  if (control == MUTE && req->bRequest != 0x81) return false;
  reply[0] = LOBYTE((uint16_t)value);
  reply[1] = HIBYTE((uint16_t)value);
  USBD_CtlSendData(pdev, reply, MIN(bytes, req->wLength));
  return true;
}

static uint8_t control_received(USBD_HandleTypeDef *pdev)
{
  (void)pdev;
  if (receiving == 1U) {
    muted = received[0] != 0U;
  } else if (receiving == 2U) {
    int16_t v = (int16_t)(received[0] | (received[1] << 8));
    volume = v < VOLUME_MIN ? VOLUME_MIN : v > VOLUME_MAX ? VOLUME_MAX : v;
  } else {
    control_data_received();
  }
  receiving = 0;
  return USBD_OK;
}

static uint8_t setup(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req)
{
  static uint8_t reply[2];
  const uint8_t itf = LOBYTE(req->wIndex);
  const uint8_t type = req->bmRequest & USB_REQ_TYPE_MASK;

  receiving = 0; /* an earlier request may have been cancelled */
  if ((req->bmRequest & 0x1FU) == USB_REQ_RECIPIENT_INTERFACE) {
    if (itf == ITF_HID && control_setup(pdev, req, &config_desc[HID_OFFSET])) return USBD_OK;
    if (itf == ITF_AUDIO && type == USB_REQ_TYPE_CLASS && volume_request(pdev, req)) return USBD_OK;
  }

  if (type == USB_REQ_TYPE_STANDARD) {
    switch (req->bRequest) {
      case USB_REQ_GET_STATUS:
        reply[0] = reply[1] = 0;
        USBD_CtlSendData(pdev, reply, 2);
        return USBD_OK;
      case USB_REQ_GET_INTERFACE:
        reply[0] = itf == ITF_MIC ? mic_alt : itf == ITF_SPEAKER ? spk_alt : 0U;
        USBD_CtlSendData(pdev, reply, 1);
        return USBD_OK;
      case USB_REQ_SET_INTERFACE:
        if (itf == ITF_MIC && req->wValue <= 1U) set_mic(pdev, (uint8_t)req->wValue);
        else if (itf == ITF_SPEAKER && req->wValue <= 1U) set_speaker(pdev, (uint8_t)req->wValue);
        else if (req->wValue != 0U) break;
        return USBD_OK;
      case USB_REQ_CLEAR_FEATURE:
        return USBD_OK;
      default:
        break;
    }
  }
  USBD_CtlError(pdev, req);
  return USBD_FAIL;
}

static uint8_t *get_config_desc(uint16_t *len)
{
  *len = sizeof(config_desc);
  return config_desc;
}

USBD_ClassTypeDef usb_audio_class = {
  .Init = init,
  .DeInit = deinit,
  .Setup = setup,
  .EP0_RxReady = control_received,
  .DataIn = data_in,
  .DataOut = data_out,
  .SOF = start_of_frame,
  .IsoINIncomplete = iso_in_incomplete,
  .GetHSConfigDescriptor = get_config_desc,
  .GetFSConfigDescriptor = get_config_desc,
  .GetOtherSpeedConfigDescriptor = get_config_desc,
};
