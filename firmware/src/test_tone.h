/* Quiet test beeps for the sound output: every 2 s one 500 Hz beep on the left, then two
 * 1500 Hz beeps on the right. 48 kHz, full scale = 1, level 0.01 (-40 dBFS). */
#ifndef TEST_TONE_H
#define TEST_TONE_H

#include <stdint.h>

void test_tone_init(void);
void test_tone_restart(void);
void test_tone_next(float *left, float *right); /* one frame */

#endif
