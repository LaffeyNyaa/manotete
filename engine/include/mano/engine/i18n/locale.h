#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "locales_embedded.h"

namespace mano::engine::i18n {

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

} // namespace mano::engine::i18n
