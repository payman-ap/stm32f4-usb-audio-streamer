/* Connects ST's USB device library to the STM32F411 USB hardware (PA11 = D-, PA12 = D+). */
#include "audio_io.h"
#include "usb_audio.h"
#include "usbd_core.h"

PCD_HandleTypeDef hpcd;

static USBD_StatusTypeDef status(HAL_StatusTypeDef s)
{
  return s == HAL_OK ? USBD_OK : s == HAL_BUSY ? USBD_BUSY : USBD_FAIL;
}

/* ---- Hardware setup ---- */

void HAL_PCD_MspInit(PCD_HandleTypeDef *h)
{
  (void)h;
  __HAL_RCC_GPIOA_CLK_ENABLE();
  GPIO_InitTypeDef io = {0};
  io.Pin = GPIO_PIN_11 | GPIO_PIN_12;
  io.Mode = GPIO_MODE_AF_PP;
  io.Pull = GPIO_NOPULL;
  io.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  io.Alternate = GPIO_AF10_OTG_FS;
  HAL_GPIO_Init(GPIOA, &io);

  __HAL_RCC_USB_OTG_FS_CLK_ENABLE();
  HAL_NVIC_SetPriority(OTG_FS_IRQn, AUDIO_IRQ_PRIORITY, 0);
  HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
}

void HAL_PCD_MspDeInit(PCD_HandleTypeDef *h)
{
  (void)h;
  HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
  __HAL_RCC_USB_OTG_FS_CLK_DISABLE();
}

/* ---- Hardware events -> USB library ---- */

void HAL_PCD_SetupStageCallback(PCD_HandleTypeDef *h) { USBD_LL_SetupStage(h->pData, (uint8_t *)h->Setup); }
void HAL_PCD_DataOutStageCallback(PCD_HandleTypeDef *h, uint8_t ep) { USBD_LL_DataOutStage(h->pData, ep, h->OUT_ep[ep].xfer_buff); }
void HAL_PCD_DataInStageCallback(PCD_HandleTypeDef *h, uint8_t ep) { USBD_LL_DataInStage(h->pData, ep, h->IN_ep[ep].xfer_buff); }
void HAL_PCD_SOFCallback(PCD_HandleTypeDef *h) { USBD_LL_SOF(h->pData); }
void HAL_PCD_ISOINIncompleteCallback(PCD_HandleTypeDef *h, uint8_t ep) { USBD_LL_IsoINIncomplete(h->pData, ep); }
void HAL_PCD_SuspendCallback(PCD_HandleTypeDef *h) { USBD_LL_Suspend(h->pData); }
void HAL_PCD_ResumeCallback(PCD_HandleTypeDef *h) { USBD_LL_Resume(h->pData); }
void HAL_PCD_ConnectCallback(PCD_HandleTypeDef *h) { USBD_LL_DevConnected(h->pData); }
void HAL_PCD_DisconnectCallback(PCD_HandleTypeDef *h) { USBD_LL_DevDisconnected(h->pData); }

void HAL_PCD_ResetCallback(PCD_HandleTypeDef *h)
{
  USBD_LL_SetSpeed(h->pData, USBD_SPEED_FULL);
  USBD_LL_Reset(h->pData);
}

/* The hardware offers an audio packet only in even or only in odd frames (1 ms each). If the
 * PC skips a frame, the packet must be moved to the next one, or it would never be sent.
 * This happens at the start of each frame. ST's driver does it at 80 % of the frame, which
 * is too early if the PC asks late, and it also cancels the packets of other endpoints. */
static void renew_skipped_packets(void)
{
  const uint32_t base = (uint32_t)USB_OTG_FS;
  const uint32_t frame = ((USB_OTG_DeviceTypeDef *)(base + USB_OTG_DEVICE_BASE))->DSTS >> USB_OTG_DSTS_FNSOF_Pos;
  const uint32_t odd = (frame & 1U) ? USB_OTG_DIEPCTL_EONUM_DPID : 0U;
  const uint32_t set = odd ? USB_OTG_DIEPCTL_SODDFRM : USB_OTG_DIEPCTL_SD0PID_SEVNFRM;

  for (uint32_t ep = 1; ep < hpcd.Init.dev_endpoints; ep++) {
    /* Control registers of the IN and the OUT endpoint; the bits used here are the same */
    volatile uint32_t *in = (volatile uint32_t *)(base + USB_OTG_IN_ENDPOINT_BASE + ep * USB_OTG_EP_REG_SIZE);
    volatile uint32_t *out = (volatile uint32_t *)(base + USB_OTG_OUT_ENDPOINT_BASE + ep * USB_OTG_EP_REG_SIZE);
    if (hpcd.IN_ep[ep].type == EP_TYPE_ISOC && (*in & USB_OTG_DIEPCTL_EPENA) && (*in & USB_OTG_DIEPCTL_EONUM_DPID) != odd) {
      if (ep == 1U) {
        /* The PC may be asking right now, and then moving a microphone packet would cut it
         * off and leave the rest in the buffer. So cancel it; when that is done, the driver
         * empties the buffer and calls HAL_PCD_ISOINIncompleteCallback. */
        hpcd.IN_ep[ep].is_iso_incomplete = 1U;
        HAL_PCD_EP_Abort(&hpcd, (uint8_t)(0x80U | ep));
      } else {
        *in |= set; /* the speaker feedback is a single word */
      }
    }
    if (hpcd.OUT_ep[ep].type == EP_TYPE_ISOC && (*out & USB_OTG_DOEPCTL_EPENA) && (*out & USB_OTG_DIEPCTL_EONUM_DPID) != odd) {
      *out |= set;
    }
  }
}

void OTG_FS_IRQHandler(void)
{
  if (USB_OTG_FS->GINTSTS & USB_OTG_GINTSTS_SOF) renew_skipped_packets();
  HAL_PCD_IRQHandler(&hpcd);
}

/* ---- USB library -> hardware ---- */

USBD_StatusTypeDef USBD_LL_Init(USBD_HandleTypeDef *pdev)
{
  hpcd.Instance = USB_OTG_FS;
  hpcd.Init.dev_endpoints = 4;
  hpcd.Init.speed = PCD_SPEED_FULL;
  hpcd.Init.phy_itface = PCD_PHY_EMBEDDED;
  hpcd.Init.Sof_enable = ENABLE;
  hpcd.Init.vbus_sensing_enable = DISABLE; /* Black Pill does not route VBUS to PA9 */
  hpcd.pData = pdev;
  pdev->pData = &hpcd;
  if (HAL_PCD_Init(&hpcd) != HAL_OK) return USBD_FAIL;

  /* Skipped audio packets are handled by renew_skipped_packets, and ST's driver must never see
   * them: for the speaker it blocks everything from the PC until that endpoint has stopped. If
   * the PC closes the speaker just then, it waits forever, and no setting arrives any more. */
  USB_OTG_FS->GINTMSK &= ~(USB_OTG_GINTMSK_IISOIXFRM | USB_OTG_GINTMSK_PXFRM_IISOOXFRM);

  /* The USB block has 320 words of packet memory in total. */
  HAL_PCDEx_SetRxFiFo(&hpcd, 168);   /* two speaker packets of 74 words, and the rest */
  HAL_PCDEx_SetTxFiFo(&hpcd, 0, 32);
  HAL_PCDEx_SetTxFiFo(&hpcd, 1, 80); /* two microphone packets of 37 words */
  HAL_PCDEx_SetTxFiFo(&hpcd, 2, 16); /* HID */
  HAL_PCDEx_SetTxFiFo(&hpcd, 3, 16); /* speaker feedback */

  /* HAL_PCD_Init emptied the buffers before they had these sizes. Without this, the first
   * recording starts with an old word, which shifts all samples by 4 bytes. */
  if (USB_FlushTxFifo(USB_OTG_FS, 0x10U) != HAL_OK || USB_FlushRxFifo(USB_OTG_FS) != HAL_OK) return USBD_FAIL;
  return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_DeInit(USBD_HandleTypeDef *p) { return status(HAL_PCD_DeInit(p->pData)); }
USBD_StatusTypeDef USBD_LL_Start(USBD_HandleTypeDef *p) { return status(HAL_PCD_Start(p->pData)); }
USBD_StatusTypeDef USBD_LL_Stop(USBD_HandleTypeDef *p) { return status(HAL_PCD_Stop(p->pData)); }
USBD_StatusTypeDef USBD_LL_OpenEP(USBD_HandleTypeDef *p, uint8_t ep, uint8_t type, uint16_t mps) { return status(HAL_PCD_EP_Open(p->pData, ep, mps, type)); }
USBD_StatusTypeDef USBD_LL_CloseEP(USBD_HandleTypeDef *p, uint8_t ep) { return status(HAL_PCD_EP_Close(p->pData, ep)); }
USBD_StatusTypeDef USBD_LL_FlushEP(USBD_HandleTypeDef *p, uint8_t ep) { return status(HAL_PCD_EP_Flush(p->pData, ep)); }
USBD_StatusTypeDef USBD_LL_StallEP(USBD_HandleTypeDef *p, uint8_t ep) { return status(HAL_PCD_EP_SetStall(p->pData, ep)); }
USBD_StatusTypeDef USBD_LL_ClearStallEP(USBD_HandleTypeDef *p, uint8_t ep) { return status(HAL_PCD_EP_ClrStall(p->pData, ep)); }
USBD_StatusTypeDef USBD_LL_SetUSBAddress(USBD_HandleTypeDef *p, uint8_t addr) { return status(HAL_PCD_SetAddress(p->pData, addr)); }
USBD_StatusTypeDef USBD_LL_Transmit(USBD_HandleTypeDef *p, uint8_t ep, uint8_t *buf, uint32_t n) { return status(HAL_PCD_EP_Transmit(p->pData, ep, buf, n)); }
USBD_StatusTypeDef USBD_LL_PrepareReceive(USBD_HandleTypeDef *p, uint8_t ep, uint8_t *buf, uint32_t n) { return status(HAL_PCD_EP_Receive(p->pData, ep, buf, n)); }
uint32_t USBD_LL_GetRxDataSize(USBD_HandleTypeDef *p, uint8_t ep) { return HAL_PCD_EP_GetRxCount(p->pData, ep); }
void USBD_LL_Delay(uint32_t ms) { HAL_Delay(ms); }

uint8_t USBD_LL_IsStallEP(USBD_HandleTypeDef *p, uint8_t ep)
{
  PCD_HandleTypeDef *h = p->pData;
  return (ep & 0x80) ? h->IN_ep[ep & 0x7F].is_stall : h->OUT_ep[ep & 0x7F].is_stall;
}
