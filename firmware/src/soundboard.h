/* Short sounds in flash, mixed into the microphone and the headphones. Stored as IMA ADPCM
 * (4 bits per sample) at 12 or 16 kHz, made by tools/make_sounds.py. */
#ifndef SOUNDBOARD_H
#define SOUNDBOARD_H

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
  const char *name;
  const uint8_t *data; /* first sample in the low half of the byte */
  uint32_t samples;
  uint32_t factor; /* 48 kHz / sampling rate: 3 or 4 */
} sound_t;

extern const sound_t sounds[];
extern const uint32_t sound_count;

void soundboard_init(void);

/* Starts a sound, or stops with -1. The current one fades out over one block first. May be
 * called from an interrupt, but only from one place. */
void soundboard_play(int sound);
int soundboard_playing(float *progress); /* -1: none. progress: 0 to 1 */

/* Writes the next samples to y: 48 kHz, full scale is 1. Returns false, and leaves y as it
 * is, if nothing plays. The sound comes 6 stored samples (0.5 ms) late. */
bool soundboard_run(float *y, uint32_t samples);

#endif
