#include "manotete/game/data/model.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <ranges>
#include <string>
#include <string_view>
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
/// @param scaled Scalar value in scaled, in the units of the surrounding
/// layout.
/// @return Computed count or index.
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

bool store::expression_delete(store &owner, character &target,
                              std::size_t index) {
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
            engine::platform::file::file_io::remove(owner.path(sprite));
        }
    }

    target.expression_remove(index);
    return true;
}
} // namespace manotete::game::data
