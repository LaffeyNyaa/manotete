#ifndef MANOTETE_GAME_NET_MODERATION_H
#define MANOTETE_GAME_NET_MODERATION_H

#include <cstdint>
#include <memory>
#include <string_view>

namespace manotete::game::net {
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

/// Holds the host's compiled word buckets and reviews chat text against them.
class moderation {
  public:
    static moderation_result review_chat(std::string_view text);
    moderation(const moderation &) = delete;
    moderation &operator=(const moderation &) = delete;
    moderation(moderation &&) = delete;
    moderation &operator=(moderation &&) = delete;

  private:
    struct impl;
    explicit moderation(std::unique_ptr<impl> state);
    ~moderation();
    static const moderation &instance();
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_MODERATION_H
