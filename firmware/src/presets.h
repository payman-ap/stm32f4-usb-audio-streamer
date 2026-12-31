/* Presets: named sets of settings. The first PRESETS_READY are part of the firmware, the rest
 * are places for the user's own, kept in flash.
 *
 * A preset never changes the matching of the microphones (SET_TRIM, SET_FRONT), mute, the
 * monitor and the test signals. The ready-made ones also leave the microphone mode and the gain
 * alone, because those depend on where the microphone stands. */
#ifndef PRESETS_H
#define PRESETS_H

#include "flash_log.h"
#include "settings.h"

#define PRESETS_READY      4U
#define PRESETS_OWN        6U
#define PRESETS            (PRESETS_READY + PRESETS_OWN)
#define PRESET_VALUES      28U
#define PRESET_NAME_BYTES  28U     /* UTF-8, with the 0 at the end */
#define PRESET_KEEP        (-128)  /* value: this setting stays as it is */
#define PRESET_MAGIC       0x5AE2U
_Static_assert(SET_COUNT <= PRESET_VALUES, "too many settings for a preset");

typedef struct
{
  int8_t values[PRESET_VALUES]; /* by setting number */
  char name[PRESET_NAME_BYTES]; /* empty: this place is free */
} preset_t;

/* Start-up, from settings_load: first forget all, then one call per stored record. */
void presets_init(void);
void presets_load(const flash_record_t *record);

/* From the USB interrupt. presets_save stores the current settings; an empty name deletes. It
 * does nothing for ready-made presets, or if there is no more room until the next start. */
void presets_use(unsigned i);
void presets_save(unsigned i, const char name[PRESET_NAME_BYTES]);
const preset_t *presets_get(unsigned i); /* valid until the next call */
uint8_t presets_changes(void);           /* counts up with every save */

/* Main loop: writes what has changed to flash. */
void presets_poll(void);
/* After erasing: writes all of them again. */
void presets_store_all(void);

#endif
