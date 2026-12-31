#include "presets.h"
#include "voice_fx.h"
#include "stm32f4xx_hal.h"
#include <string.h>

static const struct
{
  const char *name;
  int8_t voice, noise, sounds;
  int8_t eq[EQ_BANDS]; /* 63 125 250 500 1k 2k 4k 8k 16k Hz */
} ready[PRESETS_READY] = {
  {"Natural",   VOICE_NORMAL,    10, 60, {0}},
  {"Meeting",   VOICE_NORMAL,    18, 40, {0, -2, -3, 0, 0, 2, 3, 1, 0}}, /* less boom, clearer consonants */
  {"Gaming",    VOICE_DEEP,      15, 85, {0, 3, 2, 0, 0, 0, 2, 0, 0}},
  {"Anonymous", VOICE_ANONYMOUS, 25, 60, {0}},
};

static preset_t own[PRESETS_OWN];
static volatile uint32_t unsaved; /* one bit per place */
static uint8_t changes;

typedef struct
{
  uint16_t magic;
  uint8_t place;
  uint8_t count; /* of the values */
  preset_t preset;
  uint32_t sum;
} preset_record_t;
_Static_assert(sizeof(preset_record_t) == sizeof(flash_record_t), "record size");

static bool belongs(unsigned id)
{
  return id == SET_MODE || id == SET_ANGLE || id == SET_GAIN || id == SET_NOISE || id == SET_VOICE || id == SET_SOUNDS
         || (id >= SET_EQ_ON && id < SET_EQ + EQ_BANDS);
}

static void clear(preset_t *p)
{
  memset(p, 0, sizeof(*p));
  memset(p->values, PRESET_KEEP, sizeof(p->values));
}

void presets_init(void)
{
  for (unsigned i = 0; i < PRESETS_OWN; i++) clear(&own[i]);
  unsaved = 0;
}

void presets_load(const flash_record_t *record)
{
  preset_record_t r;
  memcpy(&r, record, sizeof(r));
  if (r.place >= PRESETS_OWN) return;
  for (unsigned i = r.count; i < PRESET_VALUES; i++) r.preset.values[i] = PRESET_KEEP; /* newer than the preset */
  r.preset.name[PRESET_NAME_BYTES - 1U] = 0;
  if (r.preset.name[0] == 0) clear(&r.preset);
  own[r.place] = r.preset;
}

const preset_t *presets_get(unsigned i)
{
  static preset_t p;
  if (i >= PRESETS) return NULL;
  if (i >= PRESETS_READY) return &own[i - PRESETS_READY];
  clear(&p);
  strncpy(p.name, ready[i].name, sizeof(p.name) - 1U);
  p.values[SET_VOICE] = ready[i].voice;
  p.values[SET_NOISE] = ready[i].noise;
  p.values[SET_SOUNDS] = ready[i].sounds;
  p.values[SET_EQ_ON] = 1;
  memcpy(&p.values[SET_EQ], ready[i].eq, EQ_BANDS);
  return &p;
}

void presets_use(unsigned i)
{
  const preset_t *p = presets_get(i);
  if (p == NULL || p->name[0] == 0) return;
  for (unsigned id = 0; id < SET_COUNT; id++) if (belongs(id) && p->values[id] != PRESET_KEEP) settings_set(id, p->values[id]);
}

void presets_save(unsigned i, const char name[PRESET_NAME_BYTES])
{
  /* Each place may need one record, and flash is only erased at start-up */
  if (i < PRESETS_READY || i >= PRESETS || flash_log_free() <= PRESETS_OWN) return;
  preset_t *p = &own[i - PRESETS_READY];
  for (unsigned id = 0; id < PRESET_VALUES; id++) p->values[id] = id < SET_COUNT && belongs(id) ? (int8_t)settings[id] : PRESET_KEEP;
  bool end = false;
  for (unsigned n = 0; n < PRESET_NAME_BYTES; n++) {
    end = end || name[n] == 0 || n == PRESET_NAME_BYTES - 1U;
    p->name[n] = end ? 0 : (uint8_t)name[n] < 32U ? ' ' : name[n];
  }
  if (p->name[0] == 0) clear(p);
  unsaved |= 1U << (i - PRESETS_READY);
  changes++;
}

uint8_t presets_changes(void) { return changes; }

static void store(unsigned place)
{
  preset_record_t r = {.magic = PRESET_MAGIC, .place = (uint8_t)place, .count = SET_COUNT};
  __disable_irq(); /* the USB interrupt may change it */
  r.preset = own[place];
  unsaved &= ~(1U << place);
  __enable_irq();
  flash_record_t raw;
  memcpy(&raw, &r, sizeof(raw));
  if (!flash_log_append(&raw)) flash_log_append(&raw); /* once more, in the next place */
}

void presets_poll(void)
{
  for (unsigned i = 0; unsaved != 0U && i < PRESETS_OWN; i++) if (unsaved & (1U << i)) store(i);
}

void presets_store_all(void)
{
  for (unsigned i = 0; i < PRESETS_OWN; i++) if (own[i].name[0] != 0) store(i);
}
