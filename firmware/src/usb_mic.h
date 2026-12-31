/* USB Audio Class 1.0 microphone for ST's USB device library. */
#ifndef USB_MIC_H
#define USB_MIC_H

#include "usbd_def.h"

extern USBD_ClassTypeDef usb_mic_class;

/* 1 while a program on the PC is recording. */
int usb_mic_streaming(void);

#endif
