/* Saved as a list of 64-byte records in the last flash sector (128 KB, 2048 records); the
 * last valid one counts. The sector is only erased at start-up, when it is full, because
 * erasing stops the processor. Writing one record takes well under a millisecond. */
#include "settings.h"
#include "voice_fx.h"
#include "stm32f4xx_hal.h"
#include <stdbool.h>
#include <string.h>

#define SECTOR_START  0x08060000U /* also left out of the program area in the linker script */
#define SECTOR_BYTES  0x20000U
#define MAGIC         0x5AE1U
#define SAVE_AFTER_MS 2000U

typedef struct
{
  uint16_t magic;
  uint16_t count;
  int16_t values[28];
  uint32_t sum;
} record_t;
_Static_assert(sizeof(record_t) == 64, "record size");
_Static_assert(SET_COUNT <= 28, "too many settings for one record");

#define RECORDS (SECTOR_BYTES / sizeof(record_t))
static const record_t *const stored = (const record_t *)SECTOR_START;

static const struct
{
  int16_t min, max, start;
  bool saved;
} info[SET_COUNT] = {
  [SET_MODE] = {0, 3, 2, true},
  [SET_ANGLE] = {-90, 90, 0, true},
  [SET_FRONT] = {0, 1, 0, true},
  [SET_TRIM] = {-60, 60, 0, true},
  [SET_GAIN] = {0, 40, 12, true},
  [SET_MUTE] = {0, 1, 0, false},
  [SET_MONITOR] = {0, 100, 0, false}, /* off after a restart, so that it cannot howl by surprise */
  [SET_TEST] = {0, 4, 0, false},
  [SET_NOISE] = {0, 30, 15, true},
  [SET_EQ_ON] = {0, 1, 1, true},
  [SET_EQ ... SET_EQ + EQ_BANDS - 1U] = {-EQ_MAX_DB, EQ_MAX_DB, 0, true},
  [SET_SOUNDS] = {0, 100, 60, true},
  [SET_VOICE] = {0, VOICE_COUNT - 1, 0, true}, /* stays on after a restart, so that a disguise is not lost by surprise */
};

volatile int16_t settings[SET_COUNT];
static uint32_t next_record;
static record_t last;

static uint32_t checksum(const record_t *r)
{
  uint32_t sum = 2166136261U; /* FNV-1a */
  const uint8_t *p = (const uint8_t *)r;
  for (uint32_t i = 0; i < offsetof(record_t, sum); i++) sum = (sum ^ p[i]) * 16777619U;
  return sum;
}

static bool is_empty(const record_t *r)
{
  const uint32_t *p = (const uint32_t *)r;
  for (uint32_t i = 0; i < sizeof(*r) / 4U; i++) if (p[i] != 0xFFFFFFFFU) return false;
  return true;
}

static void make_record(record_t *r)
{
  memset(r, 0, sizeof(*r));
  r->magic = MAGIC;
  r->count = SET_COUNT;
  for (unsigned i = 0; i < SET_COUNT; i++) r->values[i] = info[i].saved ? settings[i] : info[i].start;
  r->sum = checksum(r);
}

void settings_set(unsigned id, int value)
{
  if (id >= SET_COUNT) return;
  if (value < info[id].min) value = info[id].min;
  if (value > info[id].max) value = info[id].max;
  settings[id] = (int16_t)value;
}

void settings_load(void)
{
  for (unsigned i = 0; i < SET_COUNT; i++) settings[i] = info[i].start;

  for (next_record = 0; next_record < RECORDS && !is_empty(&stored[next_record]); next_record++) {
    const record_t *r = &stored[next_record];
    if (r->magic != MAGIC || r->sum != checksum(r)) continue;
    for (unsigned i = 0; i < SET_COUNT && i < r->count; i++) if (info[i].saved) settings_set(i, r->values[i]);
  }
  make_record(&last);

  if (next_record == RECORDS) {
    FLASH_EraseInitTypeDef erase = {0};
    uint32_t error;
    erase.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase.Sector = FLASH_SECTOR_7;
    erase.NbSectors = 1;
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;
    HAL_FLASH_Unlock();
    if (HAL_FLASHEx_Erase(&erase, &error) == HAL_OK) {
      next_record = 0;
      memset(&last, 0, sizeof(last)); /* makes settings_poll save again */
    }
    HAL_FLASH_Lock();
  }
}

void settings_poll(uint32_t now_ms)
{
  static record_t seen;
  static uint32_t changed_ms;
  record_t now;

  make_record(&now);
  if (memcmp(&now, &seen, sizeof(now)) != 0) {
    seen = now;
    changed_ms = now_ms;
  }
  if (memcmp(&now, &last, sizeof(now)) == 0 || now_ms - changed_ms < SAVE_AFTER_MS || next_record >= RECORDS) return;

  HAL_FLASH_Unlock();
  const uint32_t *words = (const uint32_t *)&now;
  uint32_t address = (uint32_t)&stored[next_record];
  for (uint32_t i = 0; i < sizeof(now) / 4U; i++) HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, address + 4U * i, words[i]);
  HAL_FLASH_Lock();
  next_record++; /* even if it failed: a bad record is skipped when loading */
  last = now;
}
