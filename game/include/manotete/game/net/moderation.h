#ifndef MANOTETE_GAME_NET_MODERATION_H
#define MANOTETE_GAME_NET_MODERATION_H

#include <cstdint>
#include <string_view>

namespace manotete::game::net {
/** The reason a chat message was rejected by the room's review. */
enum class moderation_category : std::uint8_t {
    None = 0,
    ProhibitedWord,
    Link,
    Advertisement,
};

struct moderation_result {
    bool blocked = false;
    moderation_category category = moderation_category::None;
};

moderation_result review_chat(std::string_view text);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_MODERATION_H
