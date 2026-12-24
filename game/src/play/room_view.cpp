#include "manotete/game/play/room_view.h"

#include <memory>

namespace manotete::game::play {
struct room_view::impl {
    room data;
};

room_view::room_view() : impl_(std::make_unique<impl>()) {}

room_view::~room_view() = default;

room &room_view::data() { return impl_->data; }

const room &room_view::data() const { return impl_->data; }

player *room_view::player_by_id(std::uint32_t id) {
    return impl_->data.player_by_id(id);
}

const player *room_view::player_by_id(std::uint32_t id) const {
    return impl_->data.player_by_id(id);
}

player *room_view::self() { return impl_->data.self(); }

const player *room_view::self() const { return impl_->data.self(); }

std::optional<std::int32_t> room_view::current_scene() const {
    return impl_->data.current_scene();
}

std::uint32_t room_view::people_count() const {
    return impl_->data.people_count();
}

std::string_view room_view::scene_image(std::optional<int> scene_index) const {
    return impl_->data.scene_image(scene_index);
}

std::size_t room_view::group_size(std::uint32_t key) const {
    return impl_->data.group_size(key);
}

std::uint32_t room_view::cooldown_remaining(std::uint64_t now_ms) const {
    return impl_->data.cooldown_remaining(now_ms);
}
} // namespace manotete::game::play
