#include "manotete/game/data/script.h"

#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script_asset_collector.h"

namespace manotete::game::data {
bool script_scene_echo(const script_scene_entry &entry) {
    return entry.map_scene.has_value() && entry.indoor_echo;
}

bool map_scene_echo(const map *bound_map, std::optional<int> map_scene) {
    if (bound_map == nullptr || !map_scene.has_value() ||
        std::cmp_less(*map_scene, 0) ||
        static_cast<std::size_t>(*map_scene) >= bound_map->scenes.size()) {
        return false;
    }

    return bound_map->scenes.at(static_cast<std::size_t>(*map_scene))
        .indoor_echo;
}

int script_document::scene_add(std::string scene_name,
                               std::optional<int> map_scene) {
    script_scene_entry entry;
    entry.name = std::move(scene_name);
    entry.map_scene = map_scene;
    scenes.push_back(std::move(entry));
    return static_cast<int>(scenes.size() - 1);
}

void script_document::scene_remove(std::size_t index) {
    if (index >= scenes.size()) {
        return;
    }

    scenes.erase(scenes.begin() + static_cast<long>(index));
}

void script_document::scene_move(std::size_t from, std::size_t to) {
    if (from >= scenes.size() || to >= scenes.size() || from == to) {
        return;
    }

    script_scene_entry moved = std::move(scenes.at(from));
    scenes.erase(scenes.begin() + static_cast<long>(from));
    scenes.insert(scenes.begin() + static_cast<long>(to), std::move(moved));
}

std::optional<int> script_document::line_add(std::size_t scene_index,
                                             std::string text) {
    if (scene_index >= scenes.size()) {
        return {};
    }

    script_line line;
    line.text = std::move(text);
    scenes.at(scene_index).lines.push_back(std::move(line));
    return static_cast<int>(scenes.at(scene_index).lines.size() - 1);
}

void script_document::line_remove(const line_ref &line) {
    if (line.scene >= scenes.size()) {
        return;
    }

    std::vector<script_line> &lines = scenes.at(line.scene).lines;

    if (line.line >= lines.size()) {
        return;
    }

    lines.erase(lines.begin() + static_cast<long>(line.line));
}

void script_document::line_move(const line_ref &from, std::size_t to) {
    if (from.scene >= scenes.size()) {
        return;
    }

    std::vector<script_line> &lines = scenes.at(from.scene).lines;

    if (from.line >= lines.size() || to >= lines.size() || from.line == to) {
        return;
    }

    script_line moved = std::move(lines.at(from.line));
    lines.erase(lines.begin() + static_cast<long>(from.line));
    lines.insert(lines.begin() + static_cast<long>(to), std::move(moved));
}

bool script_name_available(const store &data, std::string_view name,
                           std::optional<std::size_t> skip_index) {
    const std::string candidate = name_folded(name);

    if (candidate.empty()) {
        return false;
    }

    const std::vector<script_document> &scripts = data.scripts();

    for (std::size_t index = 0; index < scripts.size(); ++index) {
        if (index != skip_index &&
            name_folded(scripts.at(index).name) == candidate) {
            return false;
        }
    }

    return true;
}

std::string script_voice_name(std::size_t scene_index, std::size_t line_index) {
    return std::format("s{:03}_l{:03}.ogg", scene_index + 1, line_index + 1);
}

std::string script_scene_name(const script_document &script) {
    return std::string(engine::i18n::tr(engine::i18n::key::scriptSceneLabel)) +
           " " + std::to_string(script.scenes.size() + 1);
}

std::vector<std::string> script_assets(const script_document &script,
                                       const store &data) {
    return detail::script_asset_collector::collect(script, data);
}
} // namespace manotete::game::data
