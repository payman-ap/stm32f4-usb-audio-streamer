/* Keeps small records in the last flash sector (128 KB, 2048 records). New ones are added at
 * the end and the last valid one of each kind counts, because flash can only be erased as a
 * whole, which stops the processor for a second or two. Adding one takes well under 1 ms. */
#ifndef FLASH_LOG_H
#define FLASH_LOG_H

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
  uint16_t magic; /* the kind of record, not 0xFFFF */
  uint8_t data[58];
  uint32_t sum;   /* set by flash_log_append */
} flash_record_t;
_Static_assert(sizeof(flash_record_t) == 64, "record size");

/* Start-up: finds the end. Returns the number of records, also counting damaged ones. */
uint32_t flash_log_open(void);

/* NULL if record i is damaged. */
const flash_record_t *flash_log_get(uint32_t i);

uint32_t flash_log_free(void); /* records that still fit */
bool flash_log_append(flash_record_t *record);

/* Only before the sound starts. */
bool flash_log_erase(void);

#endif
