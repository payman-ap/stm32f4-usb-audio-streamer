/* Settings for ST's USB device library. */
#ifndef USBD_CONF_H
#define USBD_CONF_H

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <string.h>

#define USBD_MAX_NUM_INTERFACES     1
#define USBD_MAX_NUM_CONFIGURATION  1
#define USBD_MAX_STR_DESC_SIZ       0x100
#define USBD_SELF_POWERED           0
#define USBD_DEBUG_LEVEL            0

/* The library allocates one block for the class. Use a fixed buffer, not the heap. */
void *usbd_static_malloc(uint32_t size);
#define USBD_malloc   usbd_static_malloc
#define USBD_free(p)  ((void)(p))
#define USBD_memset   memset
#define USBD_memcpy   memcpy
#define USBD_Delay    HAL_Delay

#define USBD_UsrLog(...)
#define USBD_ErrLog(...)
#define USBD_DbgLog(...)

#endif
