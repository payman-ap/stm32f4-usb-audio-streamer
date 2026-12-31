/* Runs the firmware's mic_dsp.c on the PC, as a DLL for test_dsp.py. */
#include "../src/mic_dsp.c"

__declspec(dllexport) void host_init(void) { mic_dsp_init(); }

__declspec(dllexport) int host_configure(int mode, float angle, int front2, float trim, float gain, int mute)
{
  mic_config_t c = {(mic_mode_t)mode, angle, front2 != 0, trim, gain, mute != 0};
  return mic_dsp_configure(&c);
}

__declspec(dllexport) void host_run(float *mic1, float *mic2, float *out, float *levels)
{
  mic_levels_t l;
  mic_dsp_run(mic1, mic2, out, &l);
  levels[0] = l.mic_power[0];
  levels[1] = l.mic_power[1];
  levels[2] = l.out_power;
  levels[3] = l.limiter_gain;
}
