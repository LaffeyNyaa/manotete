#include "manotete/engine/i18n/locale.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale_state.h"

#include "locales_embedded.h"

namespace manotete::engine::i18n {
namespace {
std::vector<std::uint32_t> normalize(std::vector<std::uint32_t> values) {
    std::ranges::sort(values);
    values.erase(std::ranges::unique(values).begin(), values.end());
    return values;
}
} // namespace

std::string locale::detect() {
    std::string result{embedded::default_language};
    int count = 0;
    SDL_Locale **const locales = SDL_GetPreferredLocales(&count);

    if (locales == nullptr) {
        return result;
    }

    const auto located = [](const SDL_Locale *locale) {
        if (locale == nullptr || locale->language == nullptr) {
            return embedded::language_count;
        }

        const std::string_view language{locale->language};
        std::size_t found = embedded::language_count;

        if (locale->country != nullptr) {
            found = locale_state::locate_language(std::string{language} + "_" +
                                                  locale->country);
        }

        if (found == embedded::language_count) {
            found = locale_state::locate_language(language);
        }

        return found;
    };

    const std::size_t entry_count =
        count > 0 ? static_cast<std::size_t>(count) : 0;

    const std::span entries{locales, entry_count};

    const auto found =
        std::ranges::find_if(entries, [&located](const SDL_Locale *locale) {
            return located(locale) != embedded::language_count;
        });

    if (found != entries.end()) {
        result = embedded::languages[located(*found)].code;
    }

    SDL_free(static_cast<void *>(locales));
    return result;
}

const std::vector<language_option> &locale::available_languages() {
    return locale_state::instance().available_languages();
}

void locale::set_language(std::string_view code) {
    locale_state::instance().set_language(code);
}

std::string_view locale::language() {
    return locale_state::instance().language();
}

std::string_view locale::tr(std::string_view key) {
    return locale_state::instance().tr(key);
}

std::string locale::localize(std::string_view text) {
    return locale_state::instance().localize(text);
}

std::vector<std::uint32_t> locale::codepoints() {
    std::vector<std::uint32_t> result;

    auto texts = locale_state::instance().texts() | std::views::join;

    std::ranges::for_each(texts, [&result](std::string_view text) {
        locale_state::append_codepoints(text, result);
    });

    return normalize(std::move(result));
}

std::vector<std::uint32_t> locale::codepoints_of(std::string_view text) {
    std::vector<std::uint32_t> result;
    locale_state::append_codepoints(text, result);
    return normalize(std::move(result));
}

void locale_state::append_codepoints(std::string_view text,
                                     std::vector<std::uint32_t> &out) {
    std::size_t offset = 0;

    while (offset < text.size()) {
        const core::utf8_codepoint decoded = core::utf8_decode(text, offset);
        out.push_back(decoded.code);
        offset += decoded.length;
    }
}
} // namespace manotete::engine::i18n
