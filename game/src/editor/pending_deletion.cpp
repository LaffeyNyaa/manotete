#include "manotete/game/editor/pending_deletion.h"

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string>
#include <tuple>

#include "manotete/engine/platform/file.h"

namespace manotete::game::editor::detail {
pending_deletion::pending_deletion(core::game *owner) : owner_(owner) {}

void pending_deletion::drop(const std::string &relative) const {
    owner_->forget_texture(relative);
}

void pending_deletion::character() const {
    const std::size_t index = owner_->delete_index();

    if (index >= owner_->data()->characters().size()) {
        return;
    }

    data::character &character_data = owner_->data()->characters().at(index);

    for (const data::expression &expression_data : character_data.expressions) {
        drop(expression_data.sprite);
    }

    owner_->data()->character_delete(index);
    owner_->character_editor().character_index = 0;
}

void pending_deletion::map() const {
    const std::size_t index = owner_->delete_index();

    if (index >= owner_->data()->maps().size()) {
        return;
    }

    data::map &map_data = owner_->data()->maps().at(index);
    drop(map_data.thumbnail);

    for (const data::scene &scene_data : map_data.scenes) {
        drop(scene_data.image);
    }

    owner_->map_editor().floor_memory.erase(map_data.id);
    owner_->data()->map_delete(index);
    owner_->map_editor().map_index = 0;
}

void pending_deletion::expression() const {
    data::character *character_data = owner_->current_character();

    if (character_data == nullptr ||
        owner_->delete_index() >= character_data->expressions.size()) {
        return;
    }

    drop(character_data->expressions.at(owner_->delete_index()).sprite);

    data::store::expression_delete(*owner_->data(), *character_data,
                                   owner_->delete_index());

    std::ignore = owner_->data()->character_save(*character_data);
}

void pending_deletion::scene() const {
    data::map *map_data = owner_->current_map();

    if (map_data == nullptr ||
        owner_->delete_index() >= map_data->scenes.size()) {
        return;
    }

    const std::size_t index = owner_->delete_index();
    const std::string image = map_data->scenes.at(index).image;

    const auto same_image = std::ranges::count_if(
        map_data->scenes, [&image](const data::scene &scene_data) {
            return scene_data.image == image;
        });

    const bool referenced = same_image > 1;

    const bool removed = owner_->data()->map_scene_remove(
        {.map = owner_->map_editor().map_index, .scene = index});

    if (!removed) {
        return;
    }

    drop(image);

    if (!image.empty() && !referenced) {
        engine::platform::file::file_io::remove(owner_->data()->path(image));
    }

    if (index < owner_->map_editor().scene_index) {
        --owner_->map_editor().scene_index;
    }

    if (owner_->map_editor().scene_index >= map_data->scenes.size()) {
        owner_->map_editor().scene_index = 0;
    }

    owner_->map_editor().context_scene_index = {};
}

void pending_deletion::run() const {
    switch (owner_->delete_type()) {
    case core::delete_kind::Character:
        character();
        break;
    case core::delete_kind::Map:
        map();
        break;
    case core::delete_kind::Expression:
        expression();
        break;
    case core::delete_kind::Scene:
        scene();
        break;
    case core::delete_kind::None:
        break;
    }
}
} // namespace manotete::game::editor::detail
