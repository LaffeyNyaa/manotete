#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/game/item/item.h"
#include "manotete/game/item/item_labels.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_history_internal.h"

namespace manotete::game::play {
namespace {
/// Whether an action outcome raises the temporary item card: only a Show the
/// whole scene sees and a Give the receiver just got, never a personal line.
bool drawn_as_card(const item::action_event &event) {
    if (event.kind == item::action_kind::Show &&
        event.view == item::action_view::Room) {
        return event.has_image;
    }

    if (event.kind == item::action_kind::Give &&
        event.view == item::action_view::Target) {
        return event.has_image;
    }

    return false;
}
} // namespace

void room::apply_item_list(room &target, std::vector<item::definition> items) {
    target.items = std::move(items);
}

void room::apply_item_delete(room &target, std::uint32_t id) {
    std::erase_if(target.items, [id](const item::definition &entry) {
        return entry.id == id;
    });

    if (target.item_display.active && target.item_display.item_id == id) {
        target.item_display.active = false;
    }
}

void room::handle_item_event(room &target, const item::action_event &event) {
    const std::optional<std::int32_t> listener_scene = target.current_scene();

    if (event.kind == item::action_kind::Show &&
        event.view == item::action_view::Room && listener_scene.has_value() &&
        event.scene != *listener_scene) {
        return;
    }

    const std::string line = item::event_text(event);

    room::push_system_line(target, line);

    if (!drawn_as_card(event)) {
        return;
    }

    item_show card;
    card.active = true;
    card.item_id = event.item;
    card.actor = event.actor;
    card.item_name = sanitize_room_text(event.item_name);
    card.item_description = sanitize_room_text(event.item_description);
    card.actor_name = sanitize_room_text(event.actor_name);
    card.has_image = event.has_image;
    card.image_hash = event.image_hash;
    card.image_size = event.image_size;
    card.start_ticks = static_cast<std::uint64_t>(SDL_GetTicks());

    target.item_display = std::move(card);
    ++target.item_display_generation;
}

float room::item_show_progress(const room &target, std::uint64_t now_ms) {
    if (!target.item_display.active || target.item_display.start_ticks == 0) {
        return 0.0F;
    }

    if (now_ms <= target.item_display.start_ticks) {
        return 0.0F;
    }

    const std::uint64_t elapsed = now_ms - target.item_display.start_ticks;

    if (elapsed >= item_show_duration_ms) {
        return 1.0F;
    }

    return static_cast<float>(elapsed) /
           static_cast<float>(item_show_duration_ms);
}

std::vector<std::size_t> room::held_items(std::uint32_t player_id,
                                          std::string_view player_uuid) const {
    const player *holder = player_by_id(player_id);

    if (holder == nullptr) {
        return {};
    }

    const item::holder_identity identity = {
        .uuid = player_uuid,
        .nickname = net::wire_text(holder->info.nickname),
        .character_id = net::wire_text(holder->info.character_id),
        .character_name = net::wire_text(holder->info.character_name),
    };

    return item::held_indices(std::span<const item::definition>(items),
                              identity);
}
} // namespace manotete::game::play
