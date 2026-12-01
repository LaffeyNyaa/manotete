#include "mano/game/data/script.h"

#include <cstdio>
#include <string_view>
#include <unordered_set>
#include <utility>

#include "mano/engine/i18n/locale.h"

#include "mano/game/data/model.h"

namespace mano::game::data {

namespace {

bool ascii_space(char value) {
    return value == ' ' || value == '\t' || value == '\n' || value == '\r' ||
           value == '\f' || value == '\v';
}

char ascii_lower(char value) {
    return value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A'))
                                        : value;
}

std::string name_key(std::string_view name) {
    std::string result(name);

    for (char &value : result) {
        value = ascii_lower(value);
    }

    return result;
}

const map *find_map(const store &data, const std::string &id) {
    for (const map &map_data : data.maps()) {
        if (map_data.id == id) {
            return &map_data;
        }
    }

    return nullptr;
}

const character *find_character(const store &data, const std::string &id) {
    for (const character &character_data : data.characters()) {
        if (character_data.id == id) {
            return &character_data;
        }
    }

    return nullptr;
}

} // namespace

int script_document::scene_add(std::string scene_name, int map_scene) {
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

    script_scene_entry moved = std::move(scenes[from]);
    scenes.erase(scenes.begin() + static_cast<long>(from));
    scenes.insert(scenes.begin() + static_cast<long>(to), std::move(moved));
}

int script_document::line_add(std::size_t scene_index, std::string text) {
    if (scene_index >= scenes.size()) {
        return -1;
    }

    script_line line;
    line.text = std::move(text);
    scenes[scene_index].lines.push_back(std::move(line));
    return static_cast<int>(scenes[scene_index].lines.size() - 1);
}

void script_document::line_remove(std::size_t scene_index,
                                  std::size_t line_index) {
    if (scene_index >= scenes.size()) {
        return;
    }

    std::vector<script_line> &lines = scenes[scene_index].lines;

    if (line_index >= lines.size()) {
        return;
    }

    lines.erase(lines.begin() + static_cast<long>(line_index));
}

void script_document::line_move(std::size_t scene_index, std::size_t from,
                                std::size_t to) {
    if (scene_index >= scenes.size()) {
        return;
    }

    std::vector<script_line> &lines = scenes[scene_index].lines;

    if (from >= lines.size() || to >= lines.size() || from == to) {
        return;
    }

    script_line moved = std::move(lines[from]);
    lines.erase(lines.begin() + static_cast<long>(from));
    lines.insert(lines.begin() + static_cast<long>(to), std::move(moved));
}

std::string script_name_trim(std::string_view name) {
    std::size_t begin = 0;

    while (begin < name.size() && ascii_space(name[begin])) {
        ++begin;
    }

    std::size_t end = name.size();

    while (end > begin && ascii_space(name[end - 1])) {
        --end;
    }

    return std::string(name.substr(begin, end - begin));
}

bool script_name_available(const store &data, std::string_view name,
                           std::size_t skip_index) {
    const std::string candidate = name_key(script_name_trim(name));

    if (candidate.empty()) {
        return false;
    }

    const std::vector<script_document> &scripts = data.scripts();

    for (std::size_t index = 0; index < scripts.size(); ++index) {
        if (index != skip_index &&
            name_key(script_name_trim(scripts[index].name)) == candidate) {
            return false;
        }
    }

    return true;
}

std::string script_voice_name(std::size_t scene_index, std::size_t line_index) {
    char buffer[64];

    std::snprintf(buffer, sizeof(buffer), "s%03zu_l%03zu.mp3", scene_index + 1,
                  line_index + 1);

    return buffer;
}

std::string script_scene_name(const script_document &script) {
    return std::string(engine::i18n::tr(engine::i18n::key::scriptSceneLabel)) +
           " " + std::to_string(script.scenes.size() + 1);
}

std::vector<std::string> script_assets(const script_document &script,
                                       const store &data) {
    std::vector<std::string> assets;
    std::unordered_set<std::string> seen;

    const auto add = [&assets, &seen](const std::string &relative) {
        if (relative.empty() || !seen.insert(relative).second) {
            return;
        }

        assets.push_back(relative);
    };

    const map *bound_map = find_map(data, script.map_id);

    for (const script_scene_entry &entry : script.scenes) {
        if (bound_map != nullptr && entry.map_scene >= 0 &&
            static_cast<std::size_t>(entry.map_scene) <
                bound_map->scenes.size()) {
            add(bound_map->scenes[static_cast<std::size_t>(entry.map_scene)]
                    .image);
        }

        for (const script_line &line : entry.lines) {
            if (bound_map != nullptr && !line.music_id.empty()) {
                const std::size_t music = bound_map->music_index(line.music_id);

                if (music != SIZE_MAX) {
                    add(bound_map->musics[music].rel);
                }
            }

            for (const script_actor &actor : line.actors) {
                const character *owner =
                    find_character(data, actor.character_id);

                if (owner == nullptr) {
                    continue;
                }

                for (const expression &expression_data : owner->expressions) {
                    if (expression_data.name == actor.expression ||
                        expression_data.sprite == actor.expression) {
                        add(expression_data.sprite);
                        break;
                    }
                }
            }

            if (line.voice_ready) {
                add(line.voice);
            }
        }
    }

    return assets;
}

} // namespace mano::game::data
