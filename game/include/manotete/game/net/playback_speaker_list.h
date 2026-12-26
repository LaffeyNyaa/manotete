#ifndef MANOTETE_GAME_NET_PLAYBACK_SPEAKER_LIST_H
#define MANOTETE_GAME_NET_PLAYBACK_SPEAKER_LIST_H

#include <cstdint>
#include <vector>

#include "manotete/game/data/model.h"
#include "manotete/game/data/store.h"
#include "manotete/game/play/room.h"

namespace manotete::game::net::detail {
/// The speaker list one flattened script playback draws from: each character
/// appears once, so two lines of the same speaker share one staged runtime
/// character and its voice.
class playback_speaker_list {
  public:
    /// The staged index of one character, adding it on first use.
    /// @param speakers The playback's staged speakers, extended on a miss.
    /// @param store Studio store the character's voice path resolves in.
    /// @param source Library character to stage.
    /// @return The index of the character inside `speakers`.
    /// @throws std::bad_alloc when staging the character allocates.
    [[nodiscard]] static std::uint32_t
    index_of(std::vector<play::character> &speakers, const data::store &store,
             const data::character &source);
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_PLAYBACK_SPEAKER_LIST_H
