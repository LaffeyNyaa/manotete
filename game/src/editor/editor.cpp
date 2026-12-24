#include "manotete/game/editor/editor.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"

namespace manotete::game::editor {
void set_message(char *message, std::string_view text) {
    if (message == nullptr) {
        return;
    }

    engine::core::utf8::utf8_prefix(text, core::message_capacity - 1U, message,
                                    core::message_capacity);
}

std::optional<float> parse_finite_float(std::string_view text) {
    const std::string_view trimmed = engine::core::trim_ascii(text);

    if (trimmed.empty()) {
        return std::nullopt;
    }

    const std::string owned(trimmed);
    char *end = nullptr;

    errno = 0;

    const float value = std::strtof(owned.c_str(), &end);
    const auto consumed = static_cast<std::size_t>(end - owned.c_str());

    if (errno == ERANGE || consumed != owned.size() || !std::isfinite(value)) {
        return std::nullopt;
    }

    return value;
}

std::optional<int> parse_channel_value(std::string_view text) {
    const std::string_view trimmed = engine::core::trim_ascii(text);

    if (trimmed.empty()) {
        return std::nullopt;
    }

    int value = 0;

    for (const char character : trimmed) {
        if (character < '0' || character > '9') {
            return std::nullopt;
        }

        value = (value * 10) + (character - '0');

        if (value > 255) {
            return std::nullopt;
        }
    }

    return value;
}

std::optional<std::size_t>
preset_index_by_name(const data::character &character, std::string_view name) {
    const auto found =
        std::ranges::find(character.presets, name, &data::preset::name);

    if (found == character.presets.end()) {
        return std::nullopt;
    }

    return static_cast<std::size_t>(found - character.presets.begin());
}

namespace {
std::string_view base_name(std::string_view path) {
    std::size_t base = 0;

    for (std::size_t index = 0; index != path.size(); ++index) {
        const char character = path.at(index);

        if (character == '/' || character == '\\') {
            base = index + 1;
        }
    }

    return path.substr(base);
}

struct deletion_context {
    core::game *owner;

    void drop(const std::string &relative) const {
        owner->forget_texture(relative);
    }

    void character() const {
        const std::size_t index = owner->delete_index();

        if (index >= owner->data()->characters().size()) {
            return;
        }

        data::character &character_data = owner->data()->characters().at(index);

        for (const data::expression &expression_data :
             character_data.expressions) {
            drop(expression_data.sprite);
        }

        owner->data()->character_delete(index);
        owner->character_editor().character_index = 0;
    }

    void map() const {
        const std::size_t index = owner->delete_index();

        if (index >= owner->data()->maps().size()) {
            return;
        }

        data::map &map_data = owner->data()->maps().at(index);
        drop(map_data.thumbnail);

        for (const data::scene &scene_data : map_data.scenes) {
            drop(scene_data.image);
        }

        owner->map_editor().floor_memory.erase(map_data.id);
        owner->data()->map_delete(index);
        owner->map_editor().map_index = 0;
    }

    void expression() const {
        data::character *character_data = owner->current_character();

        if (character_data == nullptr ||
            owner->delete_index() >= character_data->expressions.size()) {
            return;
        }

        drop(character_data->expressions.at(owner->delete_index()).sprite);

        data::store::expression_delete(*owner->data(), *character_data,
                                       owner->delete_index());

        std::ignore = owner->data()->character_save(*character_data);
    }

    void scene() const {
        data::map *map_data = owner->current_map();

        if (map_data == nullptr ||
            owner->delete_index() >= map_data->scenes.size()) {
            return;
        }

        const std::size_t index = owner->delete_index();
        const std::string image = map_data->scenes.at(index).image;

        const auto same_image = std::ranges::count_if(
            map_data->scenes, [&image](const data::scene &scene_data) {
                return scene_data.image == image;
            });

        const bool referenced = same_image > 1;

        const bool removed = owner->data()->map_scene_remove(
            {.map = owner->map_editor().map_index, .scene = index});

        if (!removed) {
            return;
        }

        drop(image);

        if (!image.empty() && !referenced) {
            engine::platform::file::file_io::remove(owner->data()->path(image));
        }

        if (index < owner->map_editor().scene_index) {
            --owner->map_editor().scene_index;
        }

        if (owner->map_editor().scene_index >= map_data->scenes.size()) {
            owner->map_editor().scene_index = 0;
        }

        owner->map_editor().context_scene_index = {};
    }

    void run() const {
        switch (owner->delete_type()) {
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
};
} // namespace

std::string unique_file(const std::string &directory,
                        const file_name_parts &parts) {
    if (directory.empty()) {
        return {};
    }

    for (std::size_t index = 1; index < 100000; ++index) {
        const std::string name =
            std::format("{}_{:03}.{}", parts.prefix, index, parts.extension);

        const std::string path = engine::platform::file::join(
            {.directory = directory, .name = name});

        if (!engine::platform::file::file_io::exists(path)) {
            return path;
        }
    }

    return {};
}

std::string relative_path(std::string_view category, std::string_view id,
                          std::string_view absolute) {
    return std::format("{}/{}/{}", category, id, base_name(absolute));
}
} // namespace manotete::game::editor

namespace manotete::game::core {
data::character *game::current_character() {
    const std::size_t index = character_editor().character_index;

    if (index >= data()->characters().size()) {
        return nullptr;
    }

    return &data()->characters().at(index);
}

data::map *game::current_map() {
    const std::size_t index = map_editor().map_index;

    if (index >= data()->maps().size()) {
        return nullptr;
    }

    return &data()->maps().at(index);
}

data::scene *game::current_scene() {
    data::map *map_data = current_map();

    if (map_data == nullptr ||
        map_editor().scene_index >= map_data->scenes.size()) {
        return nullptr;
    }

    return &map_data->scenes.at(map_editor().scene_index);
}

engine::gpu::texture_id game::resolve_texture(std::string_view relative) const {
    if (relative.empty()) {
        return engine::gpu::texture_none;
    }

    const std::string absolute = absolute_path(std::string(relative));
    return assets()->texture(absolute);
}

void game::forget_texture(const std::string &relative) const {
    if (relative.empty()) {
        return;
    }

    assets()->drop(absolute_path(relative));
}

void game::execute_delete() { editor::deletion_context{this}.run(); }

void game::enter_character_list() {
    character_editor() = character_editor_state{};
    set_screen(screen::CharacterList);
}

void game::enter_map_list() {
    std::unordered_map<std::string, float> browsed =
        std::move(map_editor().floor_memory);

    map_editor() = map_editor_state{};
    map_editor().floor_memory = std::move(browsed);
    set_screen(screen::MapList);
}
} // namespace manotete::game::core
