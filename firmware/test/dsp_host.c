/* Runs the firmware's mic_dsp.c on the PC, as a DLL for test_dsp.py. */
#include "../src/mic_dsp.c"
#include "../src/soundboard.h"

static float eq_db[EQ_BANDS]; /* for host_configure */
__declspec(dllexport) void host_set_eq(const float *db) { memcpy(eq_db, db, sizeof(eq_db)); }

__declspec(dllexport) void host_init(void) { mic_dsp_init(); }

__declspec(dllexport) int host_configure(int mode, float angle, int front2, float trim, float gain, int mute, float noise, int voice)
{
  mic_config_t c = {(mic_mode_t)mode, angle, front2 != 0, trim, noise, (voice_effect_t)voice, gain, mute != 0};
  memcpy(c.eq_db, eq_db, sizeof(eq_db));
  return mic_dsp_configure(&c);
}

__declspec(dllexport) void host_noise_init(void) { noise_reduction_init(); }
__declspec(dllexport) void host_noise_run(float *x, float floor) { noise_reduction_run(x, floor, false); }

__declspec(dllexport) void host_robot_run(float *x, float floor, int robot) { noise_reduction_run(x, floor, robot != 0); }

__declspec(dllexport) void host_voice_init(void) { voice_fx_init(); }
__declspec(dllexport) void host_voice_run(float *x, int effect) { voice_fx_run(x, (voice_effect_t)effect); }

__declspec(dllexport) void host_run(float *mic1, float *mic2, float *out, const float *extra, float *levels)
{
  mic_levels_t l;
  mic_dsp_run(mic1, mic2, out, extra, &l);
  levels[0] = l.mic_power[0];
  levels[1] = l.mic_power[1];
  levels[2] = l.out_power;
  levels[3] = l.limiter_gain;
}

__declspec(dllexport) void host_sound_init(void) { soundboard_init(); }
__declspec(dllexport) void host_sound_play(int sound) { soundboard_play(sound); }
__declspec(dllexport) int host_sound_playing(float *progress) { return soundboard_playing(progress); }
__declspec(dllexport) int host_sound_run(float *y, int samples) { return soundboard_run(y, (uint32_t)samples); }
__declspec(dllexport) int host_sound_count(void) { return (int)sound_count; }
__declspec(dllexport) const sound_t *host_sound_info(int sound) { return &sounds[sound]; }

__declspec(dllexport) void host_eq_init(void) { equaliser_init(); }
__declspec(dllexport) void host_eq_run(float *x, const float *db)
{
  float targets[EQ_BANDS];
  for (unsigned i = 0; i < EQ_BANDS; i++) targets[i] = equaliser_target(db[i]);
  equaliser_run(x, targets);
}
