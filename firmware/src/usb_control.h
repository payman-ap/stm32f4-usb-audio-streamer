/* Settings and status over USB: a HID device with vendor-defined feature reports. Windows
 * needs no driver for it, and programs need no administrator rights.
 *
 * Every report has 64 bytes: the report number, then 63 bytes, little-endian.
 *   1, write: uint8 setting, int16 value (see settings.h)
 *             setting CONTROL_PLAY: starts sound `value` of the soundboard, or stops with -1
 *             setting CONTROL_USE: switches to preset `value`
 *             setting CONTROL_SAVE: saves the settings as preset `value`; the 28 bytes after it
 *             are the name. An empty name deletes the preset.
 *   2, read:  uint8 protocol version, uint8 number of settings, int16 values[], then a
 *             uint8 that counts up whenever a preset changes
 *   3, read:  status_report_t
 *   4, read:  uint8 number of sounds, then their names, each ending with a 0
 *   5 to 14, read: preset 0 to 9 (see presets.h): uint8 1 if ready-made, 0 if it is a place for
 *             an own one, uint8 number of settings, int8 values[28], char name[28] */
#ifndef USB_CONTROL_H
#define USB_CONTROL_H

#include "usbd_def.h"
#include <stdbool.h>

#define CONTROL_PROTOCOL_VERSION 1U
#define CONTROL_HID_DESC_BYTES   101U
#define CONTROL_PLAY             255U
#define CONTROL_USE              254U
#define CONTROL_SAVE             253U
#define CONTROL_FIRST_PRESET     5U /* report */

typedef struct __attribute__((packed))
{
  uint8_t report;       /* 3 */
  uint8_t streaming;    /* 1 while the PC records */
  int16_t mic_cdb[2];   /* levels in 0.01 dBFS, RMS */
  int16_t out_cdb;
  int16_t limiter_cdb;  /* 0 or less */
  uint16_t dsp_permille;      /* time for the sound processing, average */
  uint16_t dsp_peak_permille; /* longest block since the last update */
  uint16_t cpu_permille;      /* whole processor */
  uint32_t late_blocks;
  uint32_t usb_resyncs;
  uint32_t usb_missed;
  uint8_t playing;        /* 1 while the PC plays sound */
  uint8_t muted;          /* speaker, set by the PC like the volume */
  int16_t volume_cdb;
  int16_t play_cdb[2];    /* PC sound, left and right, after the volume */
  uint16_t play_waiting;  /* frames in the buffer; the feedback holds it at PLAY_TARGET */
  uint32_t play_dropouts; /* gaps in the PC sound */
  int8_t sound;           /* of the soundboard, that plays now; -1: none */
  uint8_t sound_percent;  /* how much of it has been played */
} status_report_t;

extern const uint8_t control_hid_desc[CONTROL_HID_DESC_BYTES];

/* Main loop: publishes a new status. */
void control_set_status(const status_report_t *status);

/* Requests to the HID interface. Returns false if the request is not supported. */
bool control_setup(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req, const uint8_t *hid_descriptor);
void control_data_received(void);

#endif
