#include "manotete/game/data/model.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

namespace manotete::game::data {
namespace {
constexpr std::array<std::string_view, 11> tts_codes = {
    "", "zh", "en", "de", "it", "pt", "es", "ja", "ko", "fr", "ru",
};

constexpr std::array<std::optional<std::string_view>, 11> tts_names = {
    std::nullopt, "Chinese",  "English", "German", "Italian", "Portuguese",
    "Spanish",    "Japanese", "Korean",  "French", "Russian",
};

constexpr std::array<std::string_view, 11> tts_labels = {
    engine::i18n::key::langOriginal, engine::i18n::key::langChinese,
    engine::i18n::key::langEnglish,  engine::i18n::key::langGerman,
    engine::i18n::key::langItalian,  engine::i18n::key::langPortuguese,
    engine::i18n::key::langSpanish,  engine::i18n::key::langJapanese,
    engine::i18n::key::langKorean,   engine::i18n::key::langFrench,
    engine::i18n::key::langRussian,
};

constexpr std::array<std::string_view, 7> tts_tone_labels = {
    engine::i18n::key::toneDefault, engine::i18n::key::toneHappy,
    engine::i18n::key::toneSad,     engine::i18n::key::toneAngry,
    engine::i18n::key::toneGentle,  engine::i18n::key::toneExcited,
    engine::i18n::key::toneFearful,
};

/// Rounds `scaled` to the nearest integer with ties to even, the rule
/// std::format applies to the last printed digit of a fixed presentation.
long long round_to_nearest_even(double scaled) {
    const double lower = std::floor(scaled);

    auto value = static_cast<long long>(lower);

    const double fraction = scaled - lower;

    if (fraction > 0.5 || (fraction == 0.5 && value % 2 != 0)) {
        ++value;
    }

    return value;
}
} // namespace

expression &character::expression_add(const std::string &expression_name,
                                      const std::string &expression_sprite) {
    expressions.push_back(
        expression{.name = expression_name, .sprite = expression_sprite});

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

    expression moved = expressions.at(from);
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

    if (std::ranges::find(adjacent, value) != adjacent.end()) {
        return;
    }

    adjacent.push_back(value);
}

void scene::remove_adjacent(std::size_t other) {
    const int value = static_cast<int>(other);
    std::erase_if(adjacent, [value](int index) { return index == value; });
}

void scene::move_adjacent(std::size_t from, std::size_t to) {
    if (from >= adjacent.size() || to >= adjacent.size() || from == to) {
        return;
    }

    const int moved = adjacent.at(from);
    adjacent.erase(adjacent.begin() + static_cast<long>(from));
    adjacent.insert(adjacent.begin() + static_cast<long>(to), moved);
}

bool scene::is_adjacent(std::size_t other) const {
    const int value = static_cast<int>(other);
    return std::ranges::find(adjacent, value) != adjacent.end();
}

int map::scene_add(const std::string &scene_name,
                   const scene_placement &placement) {
    scene scene_data;
    scene_data.name = scene_name;
    scene_data.position = placement.position;
    scene_data.yaw = placement.yaw;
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
            if (std::cmp_equal(other, index)) {
                continue;
            }

            kept.push_back(std::cmp_greater(other, index) ? other - 1 : other);
        }

        scene_data.adjacent = std::move(kept);
    }

    if (spawn_scene.has_value() && std::cmp_equal(*spawn_scene, index)) {
        spawn_scene =
            scenes.empty() ? std::optional<int>{} : std::optional<int>{0};
    } else if (spawn_scene.has_value() &&
               std::cmp_greater(*spawn_scene, index)) {
        --*spawn_scene;
    }

    if (spawn_scene.has_value() &&
        static_cast<std::size_t>(*spawn_scene) >= scenes.size()) {
        spawn_scene =
            scenes.empty()
                ? std::optional<int>{}
                : std::optional<int>{static_cast<int>(scenes.size()) - 1};
    }
}

std::string_view tts_code(tts_language lang) {
    const auto index = static_cast<std::size_t>(lang);

    if (index >= tts_codes.size()) {
        return {};
    }

    return tts_codes.at(index);
}

std::optional<std::string_view> tts_name(tts_language lang) {
    const auto index = static_cast<std::size_t>(lang);

    if (index >= tts_names.size()) {
        return std::nullopt;
    }

    return tts_names.at(index);
}

std::string_view tts_label(tts_language lang) {
    const auto index = static_cast<std::size_t>(lang);

    if (index >= std::size(tts_labels)) {
        return {};
    }

    return engine::i18n::tr(tts_labels.at(index));
}

std::string_view tts_tone_label(tts_tone tone) {
    const auto index = static_cast<std::size_t>(tone);

    if (index >= std::size(tts_tone_labels)) {
        return {};
    }

    return engine::i18n::tr(tts_tone_labels.at(index));
}

std::string floor_label(float y) {
    const float level = y / floor_height;
    const float surface = level >= 0.0F ? level + 1.0F : -level;
    const std::string_view prefix = level >= 0.0F ? "" : "B";
    const float rounded = std::round(surface);

    if (std::fabs(surface - rounded) < 0.05F) {
        return std::format("{}{}F", prefix, static_cast<int>(rounded));
    }

    return std::format("{}{}F", prefix,
                       fixed_text({.value = surface, .digits = 1}));
}

std::string fixed_text(fixed_text_spec spec) {
    const std::size_t digits = spec.digits;
    const double value = spec.value;

    long long scale = 1;

    for (std::size_t step = 0; step < digits; ++step) {
        scale *= 10;
    }

    const auto scaled =
        round_to_nearest_even(std::fabs(value) * static_cast<double>(scale));

    std::string text;

    if (std::signbit(value)) {
        text.push_back('-');
    }

    text += std::to_string(scaled / scale);

    if (digits != 0) {
        text.push_back('.');

        const std::string fraction = std::to_string(scaled % scale);

        text.append(digits - fraction.size(), '0');
        text += fraction;
    }

    return text;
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

    std::ranges::transform(
        scenes, std::back_inserter(levels), [](const scene &scene_data) {
            return static_cast<int>(
                std::lround(scene_data.position.at(1) / floor_height));
        });

    std::ranges::sort(levels);
    levels.erase(std::ranges::unique(levels).begin(), levels.end());

    std::vector<float> floors;
    floors.reserve(levels.size());

    std::ranges::transform(levels, std::back_inserter(floors), [](int level) {
        return static_cast<float>(level) * floor_height;
    });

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

std::optional<std::size_t> map::music_index(const std::string &track_id) const {
    const auto found = std::ranges::find(musics, track_id, &music_track::id);

    if (found == musics.end()) {
        return {};
    }

    return static_cast<std::size_t>(found - musics.begin());
}

bool map::scene_is_adjacent(std::size_t scene_index,
                            std::size_t other_index) const {
    if (scene_index >= scenes.size()) {
        return false;
    }

    return scenes.at(scene_index).is_adjacent(other_index);
}

void map::scene_add_adjacent(std::size_t scene_index, std::size_t other_index) {
    if (scene_index >= scenes.size() || other_index >= scenes.size() ||
        scene_index == other_index) {
        return;
    }

    if (scene_is_adjacent(scene_index, other_index)) {
        return;
    }

    scenes.at(scene_index).add_adjacent(other_index);
    scenes.at(other_index).add_adjacent(scene_index);
}

void map::scene_remove_adjacent(std::size_t scene_index,
                                std::size_t other_index) {
    if (scene_index >= scenes.size()) {
        return;
    }

    scenes.at(scene_index).remove_adjacent(other_index);

    if (other_index < scenes.size()) {
        scenes.at(other_index).remove_adjacent(scene_index);
    }
}

void map::scene_move_adjacent(std::size_t scene_index, std::size_t from,
                              std::size_t to) {
    if (scene_index >= scenes.size()) {
        return;
    }

    scenes.at(scene_index).move_adjacent(from, to);
}

bool expression_delete(store &owner, character &target, std::size_t index) {
    if (index >= target.expressions.size()) {
        return false;
    }

    const std::string &sprite = target.expressions.at(index).sprite;

    if (!sprite.empty()) {
        const auto same = std::ranges::count_if(
            target.expressions, [&sprite](const expression &item) {
                return item.sprite == sprite;
            });

        if (same < 2) {
            engine::platform::file::remove(owner.path(sprite));
        }
    }

    target.expression_remove(index);
    return true;
}
} // namespace manotete::game::data
