#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "locales_embedded.h"

namespace manotete::engine::i18n {
/** A selectable language: its code and its localized display name. */
struct language_option {
    std::string code;
    std::string name;
};

/** The language code preferred by the system, or the default language. */
std::string detect();

/** The languages the text tables provide, default language first; the names
    are localized, so the list changes when the language does. */
const std::vector<language_option> &available_languages();

/** Selects the language of `tr`; an unknown code selects the default one. */
void set_language(std::string_view code);

std::string_view language();

/** The text of a `key::` identifier, or the identifier when it is unknown. */
std::string_view tr(std::string_view key);

/** `text` with every `{KEY}` placeholder replaced by the text of `KEY`. */
std::string localize(std::string_view text);

/** Every code point the text tables of all languages use, sorted and unique. */
std::vector<std::uint32_t> codepoints();

/** Every code point `text` contains, sorted and unique. */
std::vector<std::uint32_t> codepoints_of(std::string_view text);

/** Formats the localized template of `key` with printf-style arguments. The key
    owns the template, so code never holds a visible format string, and the
    result is sized exactly, so a long nickname cannot truncate the line. */
template <typename... Args>
std::string format(std::string_view key, Args... args) {
    const std::string text{tr(key)};
    const int needed = std::snprintf(nullptr, 0, text.c_str(), args...);

    if (needed <= 0) {
        return text;
    }

    std::vector<char> buffer(static_cast<std::size_t>(needed) + 1, '\0');

    const int written =
        std::snprintf(buffer.data(), buffer.size(), text.c_str(), args...);

    if (written != needed) {
        return text;
    }

    return std::string{buffer.data(), static_cast<std::size_t>(needed)};
}
} // namespace manotete::engine::i18n
