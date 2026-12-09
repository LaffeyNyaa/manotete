#pragma once

#include <cstdint>
#include <deque>
#include <vector>

#include "manotete/game/assets/voice.h"

namespace manotete::game::assets {

/** Loudness below which a chunk counts as trailing noise, not speech. */
inline constexpr float voice_tail_gate_rms = 0.04f;

/** Chunks of the current utterance held back while waiting to learn whether
    speech continues past them. */
struct voice_tail {
    std::deque<voice_chunk> held;
    std::uint32_t utterance = 0;
    bool seen_first = false;
};

/** RMS loudness of a pcm chunk in the 0..1 sample range. */
float voice_tail_rms_of(const std::vector<std::int16_t> &samples);

/** Routes one chunk: quiet chunks after the first are held until a louder one
    proves speech continues; delivered chunks go to `deliver` in order. */
void voice_tail_process(voice_tail &tail, voice_chunk chunk,
                        std::vector<voice_chunk> &deliver);

} // namespace manotete::game::assets
