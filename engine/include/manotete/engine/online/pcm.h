#ifndef MANOTETE_ENGINE_ONLINE_PCM_H
#define MANOTETE_ENGINE_ONLINE_PCM_H

#include <cstdint>
#include <string_view>
#include <vector>

namespace manotete::engine::online {
/** The low byte retained when a transport splits a PCM16 sample in half. */
struct pcm16_state {
    std::uint8_t pending = 0;
    bool has_pending = false;
};

/** Decodes signed little-endian PCM, preserving samples across arbitrary
    network chunk boundaries. */
std::vector<std::int16_t> pcm16_feed(pcm16_state &state,
                                     std::string_view bytes);
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_PCM_H
