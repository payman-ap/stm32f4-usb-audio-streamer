#include "flash_log.h"
#include "stm32f4xx_hal.h"
#include <stddef.h>
#include <string.h>

#define SECTOR_START 0x08060000U /* also left out of the program area in the linker script */
#define SECTOR_BYTES 0x20000U
#define RECORDS      (SECTOR_BYTES / sizeof(flash_record_t))

static const flash_record_t *const stored = (const flash_record_t *)SECTOR_START;
static uint32_t count;

static uint32_t checksum(const flash_record_t *r)
{
  uint32_t sum = 2166136261U; /* FNV-1a */
  const uint8_t *p = (const uint8_t *)r;
  for (uint32_t i = 0; i < offsetof(flash_record_t, sum); i++) sum = (sum ^ p[i]) * 16777619U;
  return sum;
}

static bool is_empty(const flash_record_t *r)
{
  const uint32_t *p = (const uint32_t *)r;
  for (uint32_t i = 0; i < sizeof(*r) / 4U; i++) if (p[i] != 0xFFFFFFFFU) return false;
  return true;
}

uint32_t flash_log_open(void)
{
  for (count = 0; count < RECORDS && !is_empty(&stored[count]); count++) {}
  return count;
}

const flash_record_t *flash_log_get(uint32_t i)
{
  return i < count && stored[i].sum == checksum(&stored[i]) ? &stored[i] : NULL;
}

uint32_t flash_log_free(void) { return RECORDS - count; }

bool flash_log_append(flash_record_t *record)
{
  if (count >= RECORDS) return false;
  record->sum = checksum(record);
  const uint32_t *words = (const uint32_t *)record;
  const flash_record_t *place = &stored[count++]; /* used up even if it fails */
  HAL_FLASH_Unlock();
  for (uint32_t i = 0; i < sizeof(*record) / 4U; i++) HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, (uint32_t)place + 4U * i, words[i]);
  HAL_FLASH_Lock();
  return memcmp(place, record, sizeof(*record)) == 0;
}

bool flash_log_erase(void)
{
  FLASH_EraseInitTypeDef erase = {0};
  uint32_t error;
  erase.TypeErase = FLASH_TYPEERASE_SECTORS;
  erase.Sector = FLASH_SECTOR_7;
  erase.NbSectors = 1;
  erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;
  HAL_FLASH_Unlock();
  const bool ok = HAL_FLASHEx_Erase(&erase, &error) == HAL_OK;
  HAL_FLASH_Lock();
  if (ok) count = 0;
  return ok;
}
