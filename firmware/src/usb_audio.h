/* The USB device: an Audio Class 1.0 sound card (a microphone with one channel and a stereo
 * speaker) and a HID interface for the settings (usb_control.c). For ST's USB device library. */
#ifndef USB_AUDIO_H
#define USB_AUDIO_H

#include "usbd_def.h"
#include <stdbool.h>

extern USBD_ClassTypeDef usb_audio_class;

bool usb_audio_recording(void); /* a program on the PC uses the microphone */
bool usb_audio_playing(void);   /* a program on the PC plays sound */

/* Speaker volume, set by the PC (the Windows volume control) */
int16_t usb_audio_volume(void); /* in 1/256 dB, 0 or less */
bool usb_audio_muted(void);

extern volatile uint32_t usb_packets_sent, usb_packets_missed, usb_resyncs;

#endif
