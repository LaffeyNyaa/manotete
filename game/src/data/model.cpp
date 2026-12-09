#include "manotete/game/data/model.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

namespace manotete::game::data {

namespace {

const char *const tts_codes[] = {
    "", "zh", "en", "de", "it", "pt", "es", "ja", "ko", "fr", "ru",
};

const char *const tts_names[] = {
    nullptr,   "Chinese",  "English", "German", "Italian", "Portuguese",
    "Spanish", "Japanese", "Korean",  "French", "Russian",
};

constexpr std::string_view tts_labels[] = {
    engine::i18n::key::langOriginal, engine::i18n::key::langChinese,
    engine::i18n::key::langEnglish,  engine::i18n::key::langGerman,
    engine::i18n::key::langItalian,  engine::i18n::key::langPortuguese,
    engine::i18n::key::langSpanish,  engine::i18n::key::langJapanese,
    engine::i18n::key::langKorean,   engine::i18n::key::langFrench,
    engine::i18n::key::langRussian,
};

constexpr std::string_view tts_tone_labels[] = {
    engine::i18n::key::toneDefault, engine::i18n::key::toneHappy,
    engine::i18n::key::toneSad,     engine::i18n::key::toneAngry,
    engine::i18n::key::toneGentle,  engine::i18n::key::toneExcited,
    engine::i18n::key::toneFearful,
};

} // namespace

expression &character::expression_add(const std::string &expression_name,
                                      const std::string &expression_sprite) {
    expressions.push_back(expression{expression_name, expression_sprite});
    return expressions.back();
}

void character::expression_remove(std::size_t index) {
    if (index >= expressions.size()) {
        return;
    }

    expressions.erase(expressions.begin() + static_cast<long>(index));
}

void character::expression_move(std::size_t from, std::size_t to) {
    if (from >= expressions.size() || to >= expressions.size() || from == to) {
        return;
    }

    expression moved = expressions[from];
    expressions.erase(expressions.begin() + static_cast<long>(from));

    expressions.insert(expressions.begin() + static_cast<long>(to),
                       std::move(moved));
}

term *character::term_add() {
    if (terms.size() >= term_capacity) {
        return nullptr;
    }

    terms.emplace_back();
    return &terms.back();
}

void character::term_remove(std::size_t index) {
    if (index >= terms.size()) {
        return;
    }

    terms.erase(terms.begin() + static_cast<long>(index));
}

preset *character::preset_add() {
    if (presets.size() >= max_presets) {
        return nullptr;
    }

    presets.emplace_back();
    return &presets.back();
}

void character::preset_remove(std::size_t index) {
    if (index >= presets.size()) {
        return;
    }

    presets.erase(presets.begin() + static_cast<long>(index));
}

void scene::add_adjacent(std::size_t other) {
    const int value = static_cast<int>(other);

    for (int index : adjacent) {
        if (index == value) {
            return;
        }
    }

    adjacent.push_back(value);
}

void scene::remove_adjacent(std::size_t other) {
    const int value = static_cast<int>(other);

    for (std::size_t index = 0; index < adjacent.size();) {
        if (adjacent[index] == value) {
            adjacent.erase(adjacent.begin() + static_cast<long>(index));
        } else {
            ++index;
        }
    }
}

void scene::move_adjacent(std::size_t from, std::size_t to) {
    if (from >= adjacent.size() || to >= adjacent.size() || from == to) {
        return;
    }

    const int moved = adjacent[from];
    adjacent.erase(adjacent.begin() + static_cast<long>(from));
    adjacent.insert(adjacent.begin() + static_cast<long>(to), moved);
}

bool scene::is_adjacent(std::size_t other) const {
    const int value = static_cast<int>(other);

    for (int index : adjacent) {
        if (index == value) {
            return true;
        }
    }

    return false;
}

int map::scene_add(const std::string &scene_name, float x, float y, float z,
                   float yaw) {
    scene scene_data;
    scene_data.name = scene_name;
    scene_data.position = {x, y, z};
    scene_data.yaw = yaw;
    scenes.push_back(std::move(scene_data));
    return static_cast<int>(scenes.size() - 1);
}

void map::scene_remove(std::size_t index) {
    if (index >= scenes.size()) {
        return;
    }

    scenes.erase(scenes.begin() + static_cast<long>(index));

    for (scene &scene_data : scenes) {
        std::vector<int> kept;
        kept.reserve(scene_data.adjacent.size());

        for (int other : scene_data.adjacent) {
            if (static_cast<std::size_t>(other) == index) {
                continue;
            }

            kept.push_back(other > static_cast<int>(index) ? other - 1 : other);
        }

        scene_data.adjacent = std::move(kept);
    }

    if (spawn_scene == static_cast<int>(index)) {
        spawn_scene = !scenes.empty() ? 0 : -1;
    } else if (spawn_scene > static_cast<int>(index)) {
        --spawn_scene;
    }

    if (spawn_scene >= 0 &&
        static_cast<std::size_t>(spawn_scene) >= scenes.size()) {
        spawn_scene =
            !scenes.empty() ? static_cast<int>(scenes.size()) - 1 : -1;
    }
}

const char *tts_code(tts_language lang) {
    const auto index = static_cast<std::size_t>(lang);

    if (index >= sizeof(tts_codes) / sizeof(tts_codes[0])) {
        return nullptr;
    }

    return tts_codes[index];
}

const char *tts_name(tts_language lang) {
    const auto index = static_cast<std::size_t>(lang);

    if (index >= sizeof(tts_names) / sizeof(tts_names[0])) {
        return nullptr;
    }

    return tts_names[index];
}

const char *tts_label(tts_language lang) {
    const auto index = static_cast<std::size_t>(lang);

    if (index >= std::size(tts_labels)) {
        return "";
    }

    return engine::i18n::tr(tts_labels[index]).data();
}

const char *tts_tone_label(tts_tone tone) {
    const auto index = static_cast<std::size_t>(tone);

    if (index >= std::size(tts_tone_labels)) {
        return "";
    }

    return engine::i18n::tr(tts_tone_labels[index]).data();
}

std::string floor_label(float y) {
    const float level = y / floor_height;
    const float surface = level >= 0.0f ? level + 1.0f : -level;
    const char *prefix = level >= 0.0f ? "" : "B";
    const float rounded = std::round(surface);

    char buffer[32];

    if (std::fabs(surface - rounded) < 0.05f) {
        std::snprintf(buffer, sizeof(buffer), "%s%dF", prefix,
                      static_cast<int>(rounded));
    } else {
        std::snprintf(buffer, sizeof(buffer), "%s%.1fF", prefix,
                      static_cast<double>(surface));
    }

    return buffer;
}

std::string name_trim(std::string_view name) {
    return std::string(engine::core::trim_ascii(name));
}

std::string name_folded(std::string_view name) {
    return engine::core::ascii_lower(engine::core::trim_ascii(name));
}

std::vector<float> map::floors() const {
    std::vector<int> levels;
    levels.reserve(scenes.size());

    for (const scene &scene_data : scenes) {
        levels.push_back(static_cast<int>(
            std::lround(scene_data.position[1] / floor_height)));
    }

    std::sort(levels.begin(), levels.end());
    levels.erase(std::unique(levels.begin(), levels.end()), levels.end());

    std::vector<float> floors;
    floors.reserve(levels.size());

    for (int level : levels) {
        floors.push_back(static_cast<float>(level) * floor_height);
    }

    return floors;
}

int map::music_add(const music_track &track) {
    musics.push_back(track);
    return static_cast<int>(musics.size() - 1);
}

void map::music_remove(std::size_t index) {
    if (index >= musics.size()) {
        return;
    }

    musics.erase(musics.begin() + static_cast<long>(index));
}

std::size_t map::music_index(const std::string &track_id) const {
    for (std::size_t index = 0; index < musics.size(); ++index) {
        if (musics[index].id == track_id) {
            return index;
        }
    }

    return SIZE_MAX;
}

bool map::scene_is_adjacent(std::size_t scene_index,
                            std::size_t other_index) const {
    if (scene_index >= scenes.size()) {
        return false;
    }

    return scenes[scene_index].is_adjacent(other_index);
}

void map::scene_add_adjacent(std::size_t scene_index, std::size_t other_index) {
    if (scene_index >= scenes.size() || other_index >= scenes.size() ||
        scene_index == other_index) {
        return;
    }

    if (scene_is_adjacent(scene_index, other_index)) {
        return;
    }

    scenes[scene_index].add_adjacent(other_index);
    scenes[other_index].add_adjacent(scene_index);
}

void map::scene_remove_adjacent(std::size_t scene_index,
                                std::size_t other_index) {
    if (scene_index >= scenes.size()) {
        return;
    }

    scenes[scene_index].remove_adjacent(other_index);

    if (other_index < scenes.size()) {
        scenes[other_index].remove_adjacent(scene_index);
    }
}

void map::scene_move_adjacent(std::size_t scene_index, std::size_t from,
                              std::size_t to) {
    if (scene_index >= scenes.size()) {
        return;
    }

    scenes[scene_index].move_adjacent(from, to);
}

bool expression_delete(store &owner, character &target, std::size_t index) {
    if (index >= target.expressions.size()) {
        return false;
    }

    const std::string &sprite = target.expressions[index].sprite;

    if (!sprite.empty()) {
        bool referenced = false;

        for (std::size_t other = 0; other < target.expressions.size();
             ++other) {
            if (other != index && target.expressions[other].sprite == sprite) {
                referenced = true;
                break;
            }
        }

        if (!referenced) {
            engine::platform::file::remove(owner.path(sprite));
        }
    }

    target.expression_remove(index);
    return true;
}

} // namespace manotete::game::data
