#ifndef MANOTETE_GAME_NET_TRIGGER_JITTER_SOURCE_H
#define MANOTETE_GAME_NET_TRIGGER_JITTER_SOURCE_H

#include <cstdint>
#include <memory>

namespace manotete::game::net::detail {
/// The one random delay every bot trigger draws, so a heard utterance, a
/// finished voice and an administration broadcast all wake their bot after the
/// same 1-3 s window instead of the instant the event happened. Reachable
/// through `instance`, because the generator must keep its sequence across the
/// source files that schedule triggers.
class trigger_jitter_source {
  public:
    /// The process-wide source, created on first use.
    /// @return The shared source.
    /// @throws std::bad_alloc when the generator is created.
    [[nodiscard]] static trigger_jitter_source &instance();

    trigger_jitter_source(const trigger_jitter_source &) = delete;
    trigger_jitter_source &operator=(const trigger_jitter_source &) = delete;
    trigger_jitter_source(trigger_jitter_source &&) = delete;
    trigger_jitter_source &operator=(trigger_jitter_source &&) = delete;

    /// The next delay in milliseconds, drawn from the shared generator.
    /// @return The drawn delay.
    /// @throws std::runtime_error when the generator throws (it never does on
    /// a seeded mt19937_64, but the standard permits it).
    [[nodiscard]] std::uint64_t draw();

  private:
    trigger_jitter_source();
    ~trigger_jitter_source();

    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_TRIGGER_JITTER_SOURCE_H
