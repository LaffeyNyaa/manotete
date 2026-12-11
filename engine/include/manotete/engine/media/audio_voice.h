#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/reverb.h"

namespace manotete::engine::media::audio_detail {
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

    /** Centered, non-spatial history playback: it skips the distance gains and
        the scene echo the room's own voices keep. */
    bool dry = false;
};

/** One speaker's queue under one owner; a channel is keyed by both, so a
    teardown that stops one owner leaves another owner's voices alone. */
struct voice_channel {
    std::uint32_t speaker = 0;
    const void *owner = nullptr;
    std::deque<voice_utterance> utterances;
};

/** Mixes the queued voices into an interleaved stereo buffer; the caller holds
    the lock. */
void mix_voices(audio_state &state, float *buffer, std::size_t frames);

/** Names one utterance of one speaker. The two ids share a type and always
    arrive together, so one swapped pair would silently re-route a voice. */
struct voice_identity {
    std::uint32_t speaker = 0;
    std::uint32_t utterance = 0;
};

/** Appends one chunk to the newest utterance that `identity` names under
    `owner`, or queues a new one; the caller must not hold the lock.
    `source_scene` is negative when the speaking player's scene is unknown. A
    channel belongs to one speaker and one owner, so stopping one owner never
    silences another owner's voice. */
void append_voice(audio_state &state, const voice_identity &identity,
                  const clip &chunk, const float source_position[3], bool last,
                  int source_scene, bool source_indoor_echo, const void *owner);

/** Queues one complete already-decoded clip centered from the listener under
    `owner`; the caller must not hold the lock. It bypasses distance, floor and
    scene echo, so history playback sounds the same wherever the listener
    stands, and one owner can stop it without touching a room voice. */
void append_dry_voice(audio_state &state, const clip &chunk, const void *owner);

/** Erases the channels queued under `owner`, or every channel for a null
    owner; the reverb resets only once no voice remains. A teardown must never
    silence another owner's voice, and a null owner is reserved for tearing the
    audio device down. */
void stop_voices(audio_state &state, const void *owner);

/** Takes the mixer lock, because the callback reads the volume while mixing. */
void set_voice_volume(audio_state &state, float volume);

/** Sets the listener pose used by every following mix frame. A negative
    `listener_scene` disables scene-based reverberation. */
void set_listener(audio_state &state, const voice_listener &listener,
                  int listener_scene = -1, bool listener_indoor_echo = false);
} // namespace manotete::engine::media::audio_detail
