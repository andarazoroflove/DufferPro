#ifndef DSP_AUDIO_H
#define DSP_AUDIO_H

#include <stdint.h>
#include <stdbool.h>
#include "golf_audio.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DSP_SAMPLE_RATE 48000

void dsp_audio_init(int sample_rate);
void dsp_audio_reset(void);
void dsp_audio_set_theme(int theme);

/* Listener world transform for 2D/3D camera-relative stereo panning & air absorption */
void dsp_audio_set_listener(float cam_wx, float cam_wy, float right_dx, float right_dy, float range_tiles);
void dsp_audio_project_world(float world_gx, float world_gy, float *out_pan, float *out_dist01);

/* Cubic Hermite fractional-pitch stereo WAV sampler */
void dsp_sample_wav_hermite(const int16_t *stereo_pcm, uint32_t frame_count,
                            double frac_pos, float *out_l, float *out_r);

/* Multi-layered real-time golf foley transient enhancer (Doppler shaft whoosh + spin whistle + divot/cup detail) */
void dsp_synth_golf_foley_layer(GolfSfxType type, float t_sec, float vel_scale, uint32_t seed,
                                float *out_l, float *out_r);

/* Recommended outdoor valley reverb send amount (0.0 .. 0.45) per SFX type */
float dsp_get_reverb_send_for_sfx(GolfSfxType type);

/* Per-frame stereo Spatial Outdoor Valley Reverb (Tree-Line Early Slapback + 4x4 Hadamard FDN) & Mastering Bus */
void dsp_process_master_frame(float dry_bus_l, float dry_bus_r,
                              float rev_send_l, float rev_send_r,
                              int16_t *out_s16_l, int16_t *out_s16_r);

#ifdef __cplusplus
}
#endif

#endif /* DSP_AUDIO_H */
