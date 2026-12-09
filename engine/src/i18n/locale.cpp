#include "manotete/engine/i18n/locale.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"

#include "locales_embedded.h"

namespace manotete::engine::i18n {

namespace {

bool same_ignore_case(std::string_view left, std::string_view right) {
    return left.size() == right.size() &&
           std::ranges::equal(left, right, [](char a, char b) {
               return core::ascii_lower(a) == core::ascii_lower(b);
           });
}

/** The primary subtag of a language code: `zh_CN` gives `zh`. */
std::string_view primary_subtag(std::string_view code) {
    const std::size_t separator = code.find_first_of("_-");

    return separator == std::string_view::npos ? code
                                               : code.substr(0, separator);
}

/** The table index of a language code, or the language count when unknown. */
std::size_t locate_language(std::string_view code) {
    const std::span table{embedded::languages};

    for (std::size_t index = 0; index < table.size(); ++index) {
        if (same_ignore_case(table[index].code, code)) {
            return index;
        }
    }

    const std::string_view primary = primary_subtag(code);

    for (std::size_t index = 0; index < table.size(); ++index) {
        if (same_ignore_case(primary_subtag(table[index].code), primary)) {
            return index;
        }
    }

    return table.size();
}

void append_codepoints(std::string_view text, std::vector<std::uint32_t> &out) {
    std::size_t offset = 0;

    while (offset < text.size()) {
        const core::utf8_codepoint decoded = core::utf8_decode(text, offset);

        out.push_back(decoded.code);
        offset += decoded.length;
    }
}

std::vector<std::uint32_t> normalize(std::vector<std::uint32_t> values) {
    std::sort(values.begin(), values.end());
    values.erase(std::unique(values.begin(), values.end()), values.end());

    return values;
}

class locale_state {
  public:
    locale_state() {
        const std::span names{embedded::keys};

        for (std::size_t index = 0; index < names.size(); ++index) {
            key_indices_.emplace(names[index], index);
        }
    }

    void set_language(std::string_view code) {
        const std::size_t index = locate_language(code);
        active_language_.store(index == embedded::language_count ? 0 : index);
    }

    std::string_view language() const { return current_language().code; }

    std::string_view tr(std::string_view key) const {
        const std::size_t index = locate(key);

        return index == embedded::key_count
                   ? key
                   : std::string_view{current_language().texts[index]};
    }

    std::string localize(std::string_view text) const {
        std::string result;
        result.reserve(text.size());

        std::size_t position = 0;

        while (position < text.size()) {
            const std::size_t open = text.find('{', position);

            if (open == std::string_view::npos) {
                result.append(text.substr(position));
                break;
            }

            result.append(text.substr(position, open - position));

            const std::size_t close = text.find('}', open + 1);

            if (close == std::string_view::npos) {
                result.append(text.substr(open));
                break;
            }

            const std::size_t index =
                locate(text.substr(open + 1, close - open - 1));

            if (index == embedded::key_count) {
                result.append(text.substr(open, close - open + 1));
            } else {
                result.append(current_language().texts[index]);
            }

            position = close + 1;
        }

        return result;
    }

  private:
    /** The text index of `key`, or `embedded::key_count` when there is none. */
    std::size_t locate(std::string_view key) const {
        const auto found = key_indices_.find(key);

        return found == key_indices_.end() ? embedded::key_count
                                           : found->second;
    }

    const embedded::language_entry &current_language() const {
        return embedded::languages[active_language_.load()];
    }

    std::atomic<std::size_t> active_language_{0};
    std::unordered_map<std::string_view, std::size_t> key_indices_;
};

locale_state &state() {
    static locale_state instance;
    return instance;
}

} // namespace

std::string detect() {
    std::string result{embedded::default_language};
    int count = 0;
    SDL_Locale **const locales = SDL_GetPreferredLocales(&count);

    if (locales == nullptr) {
        return result;
    }

    for (int index = 0; index < count; ++index) {
        const SDL_Locale *locale = locales[index];

        if (locale == nullptr || locale->language == nullptr) {
            continue;
        }

        const std::string_view language{locale->language};
        std::size_t found = embedded::language_count;

        if (locale->country != nullptr) {
            found =
                locate_language(std::string{language} + "_" + locale->country);
        }

        if (found == embedded::language_count) {
            found = locate_language(language);
        }

        if (found != embedded::language_count) {
            result = embedded::languages[found].code;
            break;
        }
    }

    SDL_free(locales);
    return result;
}

const std::vector<language_option> &available_languages() {
    static std::vector<language_option> options;
    static std::string cached_language;

    if (!options.empty() && cached_language == language()) {
        return options;
    }

    options.clear();
    cached_language = language();

    for (const embedded::language_entry &entry : embedded::languages) {
        options.push_back({entry.code, std::string{tr(entry.name_key)}});
    }

    return options;
}

void set_language(std::string_view code) { state().set_language(code); }

std::string_view language() { return state().language(); }

std::string_view tr(std::string_view key) { return state().tr(key); }

std::string localize(std::string_view text) { return state().localize(text); }

std::vector<std::uint32_t> codepoints() {
    std::vector<std::uint32_t> result;

    for (const embedded::language_entry &entry : embedded::languages) {
        for (std::size_t index = 0; index < embedded::key_count; ++index) {
            append_codepoints(entry.texts[index], result);
        }
    }

    return normalize(std::move(result));
}

std::vector<std::uint32_t> codepoints_of(std::string_view text) {
    std::vector<std::uint32_t> result;

    append_codepoints(text, result);
    return normalize(std::move(result));
}

} // namespace manotete::engine::i18n
