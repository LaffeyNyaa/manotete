#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_H

#include <cstddef>
#include <cstdint>
#include <span>

#include "manotete/engine/media/audio.h"

namespace manotete::engine::media {
/** Loudness every voice source is driven toward; aliases the music reference so
    one constant tunes both. Higher would make quiet online sources distort. */
inline constexpr float voice_target_rms = audio_reference_rms;

/** Blocks quieter than this count as silence, so normalization never lifts a
    noise floor. */
inline constexpr float voice_gate_rms = 0.02f;

/** Loudest attenuation and boost the normalizer may apply. */
inline constexpr float voice_min_gain = 0.30f;

inline constexpr float voice_max_gain = 16.0f;

/** Level above which a normalized sample is soft-clipped. A hard ceiling
    compressed the whole upper waveform and added harmonics, so only the slice
    that would exceed full scale is rounded off. */
inline constexpr float voice_clip_knee = 0.95f;

/** The gain the AGC settles at for a block whose RMS is `rms`: enough to reach
    voice_target_rms, limited to [voice_min_gain, voice_max_gain]; 1.0 for a
    silent block so it is left untouched. */
float voice_loudness_gain(float rms);

/** RMS of 16-bit mono PCM in the 0..1 sample range; 0 for empty input. */
float pcm16_rms(const std::int16_t *samples, std::size_t count);

/** Scales `samples` by `gain` in place and soft-clips the part above
    voice_clip_knee, so normalization cannot push a peak past full scale. */
void apply_loudness_gain(std::span<std::int16_t> samples, float gain);

/** Applies the gain the live AGC settles at to a whole voice clip, so a voice
    file saved to disk reaches the loudness players hear from live playback.
    Clips at or below the gate stay untouched; returns the applied gain. */
float normalize_voice_clip(std::int16_t *samples, std::size_t count);

/** The float form imported dialogue voices arrive in, normalized at import time
    so the Voice volume setting scales them exactly like synthesized ones.
    Clips at or below the gate stay untouched. */
void normalize_voice_clip(float *samples, std::size_t count);
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_H
