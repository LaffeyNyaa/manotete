#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_VOICE_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_VOICE_H

#include <array>
#include <cstdint>
#include <deque>
#include <vector>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/voice_reverb.h"

namespace manotete::engine::media::audio_detail {
inline constexpr float voice_gain_smoothing = 0.25F;

/// One utterance of one speaker, filled chunk by chunk while it streams. The
/// first chunk fixes its source pose so every following chunk of the same
/// utterance keeps sounding from where it started.
struct voice_utterance {
    std::uint32_t id = 0;
    std::vector<float> samples;
    int sample_rate = 0;
    double position = 0.0;
    std::array<float, 3> source_position{};
    std::uint64_t source_context = 0;
    wall_filter filter;
    voice_gains target;

    /// The send the rule chose for this mix frame. It travels beside the target
    /// gains because one rule call answers both, and the reverb needs it once
    /// per sample while the gains only need smoothing once per frame.
    reverb_send send = reverb_send::Dry;

    float gain_left = 0.0F;
    float gain_right = 0.0F;
    bool ended = false;

    /// Centered, non-spatial history playback: it skips the rule's gains and
    /// send, so a stored utterance sounds the same wherever the listener
    /// stands.
    bool dry = false;
};

/// One speaker's queue under one owner; a channel is keyed by both, so a
/// teardown that stops one owner leaves another owner's voices alone.
struct voice_channel {
    std::uint32_t speaker = 0;
    const void *owner = nullptr;
    std::deque<voice_utterance> utterances;
};

/// Names one utterance of one speaker. The two ids share a type and always
/// arrive together, so one swapped pair would silently re-route a voice.
struct voice_identity {
    std::uint32_t speaker = 0;
    std::uint32_t utterance = 0;
};
} // namespace manotete::engine::media::audio_detail

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_VOICE_H
