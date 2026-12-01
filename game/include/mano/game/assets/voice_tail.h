#pragma once

#include <cstdint>
#include <deque>
#include <vector>

#include "mano/game/assets/voice.h"

namespace mano::game::assets {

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

/** Routes one streamed chunk of an utterance: quiet chunks after the first
    are held until a louder chunk proves speech continues, and the closing
    chunk discards whatever is still held. Every chunk to deliver, including
    `chunk` itself unless it was held, is appended to `deliver` in order. */
void voice_tail_process(voice_tail &tail, voice_chunk chunk,
                        std::vector<voice_chunk> &deliver);

} // namespace mano::game::assets
