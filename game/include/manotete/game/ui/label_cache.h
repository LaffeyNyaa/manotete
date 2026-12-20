#ifndef MANOTETE_GAME_UI_LABEL_CACHE_H
#define MANOTETE_GAME_UI_LABEL_CACHE_H

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace manotete::game::ui {
/// Starts a key that folds everything a cached label depends on.
std::uint64_t label_key_seed();

/// Folds one unsigned value into a running label key.
std::uint64_t label_key_value(std::uint64_t key, std::uint64_t value);

/// Folds borrowed text into a running label key.
std::uint64_t label_key_text(std::uint64_t key, std::string_view text);

/// One formatted label remembered between frames: the key folds the counters,
/// data and language the text depends on, so the text is rebuilt only when the
/// key changes instead of on every frame a panel stays open.
class label_cache {
  public:
    label_cache();
    ~label_cache();
    label_cache(const label_cache &) = delete;
    label_cache &operator=(const label_cache &) = delete;
    label_cache(label_cache &&) = delete;
    label_cache &operator=(label_cache &&) = delete;

    /// Whether the stored text was built for `key`.
    [[nodiscard]] bool matches(std::uint64_t key) const;

    /// The stored text.
    [[nodiscard]] const std::string &text() const;

    /// Replaces the stored text and records the key it was built for.
    void store(std::uint64_t key, std::string value);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_LABEL_CACHE_H
