#include "manotete/game/editor/editor.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"

namespace manotete::game::editor {
data::character *current_character(core::state &game) {
    const std::size_t index = game.character_editor.character_index;

    if (index >= game.data->characters().size()) {
        return nullptr;
    }

    return &game.data->characters()[index];
}

data::map *current_map(core::state &game) {
    const std::size_t index = game.map_editor.map_index;

    if (index >= game.data->maps().size()) {
        return nullptr;
    }

    return &game.data->maps()[index];
}

data::scene *current_scene(core::state &game) {
    data::map *map_data = current_map(game);

    if (map_data == nullptr ||
        game.map_editor.scene_index >= map_data->scenes.size()) {
        return nullptr;
    }

    return &map_data->scenes[game.map_editor.scene_index];
}

engine::gpu::texture_id resolve_texture(core::state &game,
                                        const char *relative) {
    if (relative == nullptr || relative[0] == '\0') {
        return engine::gpu::texture_none;
    }

    const std::string absolute = core::absolute_path(game, relative);
    return game.assets->texture(absolute);
}

void set_message(char *message, const char *text) {
    if (message == nullptr) {
        return;
    }

    engine::core::utf8_prefix(text, core::message_capacity - 1u, message,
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

    if (errno == ERANGE || end != owned.c_str() + owned.size() ||
        !std::isfinite(value)) {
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

std::size_t preset_index_by_name(const data::character &character,
                                 std::string_view name) {
    const auto found =
        std::ranges::find(character.presets, name, &data::preset::name);

    return found != character.presets.end()
               ? static_cast<std::size_t>(found - character.presets.begin())
               : SIZE_MAX;
}

namespace {
const char *base_name(const char *path) {
    const char *base = path;

    for (const char *cursor = path; *cursor != '\0'; ++cursor) {
        if (*cursor == '/' || *cursor == '\\') {
            base = cursor + 1;
        }
    }

    return base;
}
} // namespace

void execute_delete(core::state &game) {
    switch (game.delete_type) {
    case core::delete_kind::Character: {
        const std::size_t index = game.delete_index;

        if (index >= game.data->characters().size()) {
            break;
        }

        data::character &character_data = game.data->characters()[index];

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

        data::map &map_data = game.data->maps()[index];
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

        forget_texture(game,
                       character_data->expressions[game.delete_index].sprite);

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
        const std::string image = map_data->scenes[index].image;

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

        game.map_editor.context_scene_index = -1;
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
        std::array<char, 96> name;

        SDL_snprintf(name.data(), name.size(), "%s_%03zu.%s", parts.prefix,
                     index, parts.extension);

        const std::string path =
            engine::platform::file::join(directory, name.data());

        if (!engine::platform::file::exists(path)) {
            return path;
        }
    }

    return {};
}

std::string relative_path(const char *category, const char *id,
                          const char *absolute) {
    std::array<char, data::path_capacity> buffer;

    SDL_snprintf(buffer.data(), buffer.size(), "%s/%s/%s", category, id,
                 base_name(absolute));

    return buffer.data();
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
