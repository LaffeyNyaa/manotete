#include "mano/engine/i18n/locale.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL.h>

#include "locales_embedded.h"

namespace mano::engine::i18n {

namespace {

bool same_ignore_case(std::string_view left, std::string_view right) {
    return left.size() == right.size() &&
           std::ranges::equal(left, right, [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) ==
                      std::tolower(static_cast<unsigned char>(b));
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

std::uint32_t next_codepoint(std::string_view text, std::size_t &offset) {
    const auto lead = static_cast<unsigned char>(text[offset]);
    int extra = 0;
    std::uint32_t value = 0;

    if (lead < 0x80u) {
        ++offset;

        return lead;
    }

    if ((lead & 0xE0u) == 0xC0u) {
        value = lead & 0x1Fu;
        extra = 1;
    } else if ((lead & 0xF0u) == 0xE0u) {
        value = lead & 0x0Fu;
        extra = 2;
    } else if ((lead & 0xF8u) == 0xF0u) {
        value = lead & 0x07u;
        extra = 3;
    } else {
        ++offset;

        return 0xFFFDu;
    }

    ++offset;

    for (int index = 0; index < extra && offset < text.size(); ++index) {
        const auto next = static_cast<unsigned char>(text[offset]);

        if ((next & 0xC0u) != 0x80u) {
            return 0xFFFDu;
        }

        value = (value << 6) | (next & 0x3Fu);
        ++offset;
    }

    return value;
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
            const std::string_view text{entry.texts[index]};
            std::size_t offset = 0;

            while (offset < text.size()) {
                result.push_back(next_codepoint(text, offset));
            }
        }
    }

    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());

    return result;
}

std::vector<std::uint32_t> codepoints_of(std::string_view text) {
    std::vector<std::uint32_t> result;
    std::size_t offset = 0;

    while (offset < text.size()) {
        result.push_back(next_codepoint(text, offset));
    }

    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());

    return result;
}

} // namespace mano::engine::i18n
