#ifndef MANOTETE_GAME_PLAY_ROOM_VIEW_H
#define MANOTETE_GAME_PLAY_ROOM_VIEW_H

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

#include "manotete/game/play/room.h"

namespace manotete::game::play {
/// The live room state owned by a network session. It wraps the shared POD
/// room model so that room data and its queries stay outside the session's
/// inheritance chain and can be handed to the play screen directly.
class room_view {
  public:
    room_view();
    ~room_view();
    room_view(const room_view &) = delete;
    room_view &operator=(const room_view &) = delete;
    room_view(room_view &&) = delete;
    room_view &operator=(room_view &&) = delete;

    [[nodiscard]] room &data();
    [[nodiscard]] const room &data() const;

    [[nodiscard]] player *player_by_id(std::uint32_t id);
    [[nodiscard]] const player *player_by_id(std::uint32_t id) const;
    [[nodiscard]] player *self();
    [[nodiscard]] const player *self() const;
    [[nodiscard]] std::optional<std::int32_t> current_scene() const;
    [[nodiscard]] std::uint32_t people_count() const;

    [[nodiscard]] std::string_view
    scene_image(std::optional<int> scene_index) const;

    [[nodiscard]] std::size_t group_size(std::uint32_t key) const;
    [[nodiscard]] std::uint32_t cooldown_remaining(std::uint64_t now_ms) const;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_ROOM_VIEW_H
