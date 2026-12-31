/* The USB device: an Audio Class 1.0 microphone with one channel, and a HID interface for
 * the settings (usb_control.c). For ST's USB device library. */
#ifndef USB_MIC_H
#define USB_MIC_H

#include "usbd_def.h"

extern USBD_ClassTypeDef usb_mic_class;

/* 1 while a program on the PC is recording. */
int usb_mic_streaming(void);

extern volatile uint32_t usb_packets_sent, usb_packets_missed, usb_resyncs;

#endif
