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
data::character *current_character(core::state &game) {
    const std::size_t index = game.character_editor.character_index;

    if (index >= game.data->characters().size()) {
        return nullptr;
    }

    return &game.data->characters().at(index);
}

data::map *current_map(core::state &game) {
    const std::size_t index = game.map_editor.map_index;

    if (index >= game.data->maps().size()) {
        return nullptr;
    }

    return &game.data->maps().at(index);
}

data::scene *current_scene(core::state &game) {
    data::map *map_data = current_map(game);

    if (map_data == nullptr ||
        game.map_editor.scene_index >= map_data->scenes.size()) {
        return nullptr;
    }

    return &map_data->scenes.at(game.map_editor.scene_index);
}

engine::gpu::texture_id resolve_texture(core::state &game,
                                        std::string_view relative) {
    if (relative.empty()) {
        return engine::gpu::texture_none;
    }

    const std::string absolute =
        core::absolute_path(game, std::string(relative));

    return game.assets->texture(absolute);
}

void set_message(char *message, std::string_view text) {
    if (message == nullptr) {
        return;
    }

    engine::core::utf8_prefix(text, core::message_capacity - 1U, message,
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
} // namespace

void execute_delete(core::state &game) {
    switch (game.delete_type) {
    case core::delete_kind::Character: {
        const std::size_t index = game.delete_index;

        if (index >= game.data->characters().size()) {
            break;
        }

        data::character &character_data = game.data->characters().at(index);

        for (const data::expression &expression_data :
             character_data.expressions) {
            forget_texture(game, expression_data.sprite);
        }

        game.data->character_delete(index);
        game.character_editor.character_index = 0;
        break;
    }

    case core::delete_kind::Map: {
        const std::size_t index = game.delete_index;

        if (index >= game.data->maps().size()) {
            break;
        }

        data::map &map_data = game.data->maps().at(index);
        forget_texture(game, map_data.thumbnail);

        for (const data::scene &scene_data : map_data.scenes) {
            forget_texture(game, scene_data.image);
        }

        game.map_editor.floor_memory.erase(map_data.id);
        game.data->map_delete(index);
        game.map_editor.map_index = 0;
        break;
    }

    case core::delete_kind::Expression: {
        data::character *character_data = current_character(game);

        if (character_data == nullptr ||
            game.delete_index >= character_data->expressions.size()) {
            break;
        }

        forget_texture(
            game, character_data->expressions.at(game.delete_index).sprite);

        data::expression_delete(*game.data, *character_data, game.delete_index);
        std::ignore = game.data->character_save(*character_data);
        break;
    }

    case core::delete_kind::Scene: {
        data::map *map_data = current_map(game);

        if (map_data == nullptr ||
            game.delete_index >= map_data->scenes.size()) {
            break;
        }

        const std::size_t index = game.delete_index;
        const std::string image = map_data->scenes.at(index).image;

        const auto same_image = std::ranges::count_if(
            map_data->scenes, [&image](const data::scene &scene_data) {
                return scene_data.image == image;
            });

        const bool referenced = same_image > 1;

        const bool removed = game.data->map_scene_remove(
            {.map = game.map_editor.map_index, .scene = index});

        if (!removed) {
            break;
        }

        forget_texture(game, image);

        if (!image.empty() && !referenced) {
            engine::platform::file::remove(game.data->path(image));
        }

        if (index < game.map_editor.scene_index) {
            --game.map_editor.scene_index;
        }

        if (game.map_editor.scene_index >= map_data->scenes.size()) {
            game.map_editor.scene_index = 0;
        }

        game.map_editor.context_scene_index = {};
        break;
    }
    case core::delete_kind::None:
        break;
    }
}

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

        if (!engine::platform::file::exists(path)) {
            return path;
        }
    }

    return {};
}

std::string relative_path(std::string_view category, std::string_view id,
                          std::string_view absolute) {
    return std::format("{}/{}/{}", category, id, base_name(absolute));
}

void enter_character_list(core::state &game) {
    game.character_editor = core::character_editor_state{};
    core::set_screen(game, core::screen::CharacterList);
}

void enter_map_list(core::state &game) {
    std::unordered_map<std::string, float> browsed =
        std::move(game.map_editor.floor_memory);

    game.map_editor = core::map_editor_state{};
    game.map_editor.floor_memory = std::move(browsed);
    core::set_screen(game, core::screen::MapList);
}

void forget_texture(core::state &game, const std::string &relative) {
    if (relative.empty()) {
        return;
    }

    const std::string absolute = core::absolute_path(game, relative);
    game.assets->drop(absolute);
}
} // namespace manotete::game::editor
