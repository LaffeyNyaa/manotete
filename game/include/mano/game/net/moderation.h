#pragma once

#include <cstdint>
#include <string_view>

namespace mano::game::net {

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

/** Reviews one chat message against the built-in word list and contact rules.
 */
moderation_result review_chat(std::string_view text);

} // namespace mano::game::net
