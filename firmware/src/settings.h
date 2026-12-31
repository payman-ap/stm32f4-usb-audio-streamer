/* All settings: one 16-bit number each. The PC changes them over USB (usb_control.c), and
 * most are kept in flash. Add new ones at the end: PC programs and saved settings know
 * them by their number. firmware/control.py lists the names. */
#ifndef SETTINGS_H
#define SETTINGS_H

#include "equaliser.h"

#include <stdint.h>

typedef enum
{
  SET_MODE,    /* mic_mode_t: 0 mic 1, 1 mic 2, 2 beam, 3 directional */
  SET_ANGLE,   /* beam direction in degrees, 90 = side of mic 1 */
  SET_FRONT,   /* directional: 0 = mic 1 points at the speaker, 1 = mic 2 */
  SET_TRIM,    /* correction for mic 2 in 0.1 dB */
  SET_GAIN,    /* dB */
  SET_MUTE,    /* not saved, like the next two */
  SET_MONITOR, /* percent of the microphone sound that goes to the sound output */
  SET_TEST,    /* 0 off, 1 frame counter instead of sound, 2 beeps on the sound output,
                  3 or 4: left or right PC sound goes to the microphone channel */
  SET_NOISE,   /* noise reduction in dB, 0 = off */
  SET_VOICE,   /* voice_effect_t */
  SET_SOUNDS,  /* level of the soundboard, 0 to 100 % */
  SET_EQ_ON,   /* equaliser of the microphone, 0 or 1 */
  SET_EQ,      /* the first of its EQ_BANDS bands, in dB */
  SET_COUNT = SET_EQ + EQ_BANDS
} setting_t;

extern volatile int16_t settings[SET_COUNT];

/* Reads the saved settings. May erase flash, which stops the processor for a second or
 * two: call it before the sound starts. */
void settings_load(void);

/* Limits the value to its range. Also called from the USB interrupt. */
void settings_set(unsigned id, int value);

/* Main loop. Saves changed settings once they have been left alone for 2 s. */
void settings_poll(uint32_t now_ms);

#endif
