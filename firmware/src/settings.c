/* Kept in flash_log.c as one record with all values. */
#include "settings.h"
#include "flash_log.h"
#include "presets.h"
#include "voice_fx.h"
#include <stdbool.h>
#include <string.h>

#define MAGIC         0x5AE1U
#define SAVE_AFTER_MS 2000U
#define RESERVE       64U /* records that only presets may use */

typedef struct
{
  uint16_t magic;
  uint16_t count;
  int16_t values[28];
  uint32_t sum;
} record_t;
_Static_assert(sizeof(record_t) == sizeof(flash_record_t), "record size");
_Static_assert(SET_COUNT <= 28, "too many settings for one record");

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
static record_t last;

static void make_record(record_t *r)
{
  memset(r, 0, sizeof(*r));
  r->magic = MAGIC;
  r->count = SET_COUNT;
  for (unsigned i = 0; i < SET_COUNT; i++) r->values[i] = info[i].saved ? settings[i] : info[i].start;
}

void settings_set(unsigned id, int value)
{
  if (id >= SET_COUNT) return;
  if (value < info[id].min) value = info[id].min;
  if (value > info[id].max) value = info[id].max;
  settings[id] = (int16_t)value;
}

static void save(const record_t *r)
{
  flash_record_t raw;
  memcpy(&raw, r, sizeof(raw));
  flash_log_append(&raw);
}

void settings_load(void)
{
  for (unsigned i = 0; i < SET_COUNT; i++) settings[i] = info[i].start;
  presets_init();

  const uint32_t records = flash_log_open();
  for (uint32_t n = 0; n < records; n++) {
    const flash_record_t *raw = flash_log_get(n);
    if (raw == NULL) continue;
    if (raw->magic == PRESET_MAGIC) presets_load(raw);
    if (raw->magic != MAGIC) continue;
    record_t r;
    memcpy(&r, raw, sizeof(r));
    for (unsigned i = 0; i < SET_COUNT && i < r.count; i++) if (info[i].saved) settings_set(i, r.values[i]);
  }
  make_record(&last);

  if (flash_log_free() <= RESERVE && flash_log_erase()) {
    save(&last);
    presets_store_all();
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
  if (memcmp(&now, &last, sizeof(now)) == 0 || now_ms - changed_ms < SAVE_AFTER_MS || flash_log_free() <= RESERVE) return;
  save(&now);
  last = now;
}
