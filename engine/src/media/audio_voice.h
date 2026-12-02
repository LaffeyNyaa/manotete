#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

#include "mano/engine/media/audio.h"
#include "mano/engine/media/reverb.h"

namespace mano::engine::media::audio_detail {

struct audio_state;

inline constexpr float voice_gain_smoothing = 0.25f;

/** One utterance of one speaker, filled chunk by chunk while it streams. The
    first chunk fixes its source scene so every following chunk of the same
    utterance keeps sounding from where it started. */
struct voice_utterance {
    std::uint32_t id = 0;
    std::vector<float> samples;
    int sample_rate = 0;
    double position = 0.0;
    std::array<float, 3> source_position{};
    int source_scene = -1;
    bool source_indoor_echo = false;
    wall_filter filter;
    voice_gains target;
    float gain_left = 0.0f;
    float gain_right = 0.0f;
    bool ended = false;
};

struct voice_channel {
    std::uint32_t speaker = 0;
    std::deque<voice_utterance> utterances;
};

/** Mixes the queued voices into an interleaved stereo buffer; the caller holds
    the lock. */
void mix_voices(audio_state &state, float *buffer, std::size_t frames);

/** Appends one chunk to the speaker's newest utterance, or queues a new one;
    the caller must not hold the lock. `source_scene` is negative when the
    speaking player's scene is unknown. */
void append_voice(audio_state &state, std::uint32_t speaker,
                  std::uint32_t utterance, const clip &chunk,
                  const float source_position[3], bool last,
                  int source_scene = -1, bool source_indoor_echo = false);

void stop_voices(audio_state &state);

/** Takes the mixer lock, because the callback reads the volume while mixing. */
void set_voice_volume(audio_state &state, float volume);

/** Sets the listener pose used by every following mix frame. A negative
    `listener_scene` disables scene-based reverberation. */
void set_listener(audio_state &state, const float position[3], float yaw,
                  int listener_scene = -1, bool listener_indoor_echo = false);

} // namespace mano::engine::media::audio_detail
