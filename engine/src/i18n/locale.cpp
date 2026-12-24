#include "manotete/engine/i18n/locale.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/archive.h"

#include "locales_embedded.h"

namespace manotete::engine::i18n {
namespace {
bool same_ignore_case(std::string_view left, std::string_view right) {
    return left.size() == right.size() &&
           std::ranges::equal(left, right, [](char a, char b) {
               return core::ascii_lower(a) == core::ascii_lower(b);
           });
}

/// The primary subtag of a language code: `zh_CN` gives `zh`.
std::string_view primary_subtag(std::string_view code) {
    const std::size_t separator = code.find_first_of("_-");

    return separator == std::string_view::npos ? code
                                               : code.substr(0, separator);
}

/// The table index of a language code, or the language count when unknown.
std::size_t locate_language(std::string_view code) {
    const std::span table{
        static_cast<const embedded::language_entry *>(embedded::languages),
        embedded::language_count};

    const auto exact_code = [code](const embedded::language_entry &entry) {
        return same_ignore_case(entry.code, code);
    };

    if (const auto found = std::ranges::find_if(table, exact_code);
        found != table.end()) {
        return static_cast<std::size_t>(found - table.begin());
    }

    const std::string_view primary = primary_subtag(code);

    const auto loose_code = [primary](const embedded::language_entry &entry) {
        return same_ignore_case(primary_subtag(entry.code), primary);
    };

    if (const auto found = std::ranges::find_if(table, loose_code);
        found != table.end()) {
        return static_cast<std::size_t>(found - table.begin());
    }

    return table.size();
}

std::vector<std::uint32_t> normalize(std::vector<std::uint32_t> values) {
    std::ranges::sort(values);
    values.erase(std::ranges::unique(values).begin(), values.end());
    return values;
}

struct locale_state {
    static void append_codepoints(std::string_view text,
                                  std::vector<std::uint32_t> &out) {
        std::size_t offset = 0;

        while (offset < text.size()) {
            const core::utf8_codepoint decoded =
                core::utf8_decode(text, offset);

            out.push_back(decoded.code);
            offset += decoded.length;
        }
    }

    static locale_state &instance() {
        static locale_state instance;
        return instance;
    }

    locale_state() {
        std::vector<std::uint8_t> raw;

        const std::span<const std::uint8_t> packed{
            static_cast<const std::uint8_t *>(embedded::blob),
            embedded::blob_size,
        };

        const core::const_byte_span blob{std::as_bytes(packed)};

        if (platform::archive::archive_io::raw_inflate(
                blob, embedded::blob_raw_size, raw)) {
            arena = std::move(raw);
            build_texts();
        }

        for (std::size_t index = 0; index < embedded::key_count; ++index) {
            key_indices.emplace(*embedded::keys[index], index);
        }
    }

    void set_language(std::string_view code) {
        const std::size_t index = locate_language(code);
        active_language.store(index == embedded::language_count ? 0 : index);
    }

    std::string_view language() const { return current_language().code; }

    std::string_view tr(std::string_view key) const {
        const std::size_t index = locate(key);
        return index == embedded::key_count ? key : current_text(index);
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
                result.append(current_text(index));
            }

            position = close + 1;
        }

        return result;
    }

    /// The selectable languages in the embedded order, relabelled in the active
    /// language; the cache refreshes only when that language changes.
    /// @throws std::bad_alloc when a container or string grows.
    const std::vector<language_option> &available_languages() {
        if (!options.empty() && cached_language == language()) {
            return options;
        }

        options.clear();
        cached_language = language();

        const std::span table{
            static_cast<const embedded::language_entry *>(embedded::languages),
            embedded::language_count};

        options.reserve(table.size());

        std::ranges::transform(table, std::back_inserter(options),
                               [this](const embedded::language_entry &entry) {
                                   return language_option{
                                       .code = std::string{entry.code},
                                       .name = std::string{tr(entry.name_key)},
                                   };
                               });

        return options;
    }

    /// Every language's texts, indexed like `embedded::languages`; empty when
    /// the embedded blob did not inflate.
    /// @throws std::bad_alloc when a container or string grows.
    const std::vector<std::vector<std::string_view>> &texts() const {
        return language_texts;
    }

    /// Splits the inflated arena into one text table per language; a block that
    /// does not hold exactly `key_count` NUL-terminated values discards the
    /// whole table, so a corrupt blob degrades to identifiers everywhere
    /// instead of showing shifted texts.
    /// @throws std::bad_alloc when a container or string grows.
    void build_texts() {
        const std::span data{arena};
        std::vector<std::vector<std::string_view>> tables;
        tables.reserve(embedded::language_count);

        for (const embedded::language_entry &entry :
             std::span{static_cast<const embedded::language_entry *>(
                           embedded::languages),
                       embedded::language_count}) {
            std::vector<std::string_view> texts;
            texts.reserve(embedded::key_count);
            std::size_t cursor = entry.texts_offset;

            while (texts.size() < embedded::key_count &&
                   cursor <= data.size()) {
                // Comparing or subtracting iterators of different spans is
                // UB even over one buffer: the debug STL asserts it, so all
                // bounds here come from this one tail span.
                const std::span tail = data.subspan(cursor);
                const auto end = std::ranges::find(tail, std::uint8_t{0});

                if (end == tail.end()) {
                    break;
                }

                const std::size_t size =
                    static_cast<std::size_t>(end - tail.begin());

                texts.emplace_back(
                    std::bit_cast<const char *>(
                        std::bit_cast<std::uintptr_t>(tail.data())),
                    size);

                cursor += size + 1;
            }

            if (texts.size() != embedded::key_count) {
                return;
            }

            tables.push_back(std::move(texts));
        }

        language_texts = std::move(tables);
    }

    /// The text index of `key`, or `embedded::key_count` when there is none.
    std::size_t locate(std::string_view key) const {
        const auto found = key_indices.find(key);
        return found == key_indices.end() ? embedded::key_count : found->second;
    }

    const embedded::language_entry &current_language() const {
        return embedded::languages[active_language.load()];
    }

    /// The active language's text for a `locate` index, bounded. The key
    /// identifier stands in when the blob never inflated.
    /// @throws std::bad_alloc when a container or string grows.
    std::string_view current_text(std::size_t index) const {
        const std::size_t language = active_language.load();

        if (language >= language_texts.size()) {
            return *embedded::keys[index];
        }

        const std::vector<std::string_view> &texts =
            language_texts.at(language);

        return index < texts.size() ? texts.at(index) : *embedded::keys[index];
    }

    std::atomic<std::size_t> active_language{0};
    std::vector<std::uint8_t> arena;
    std::vector<std::vector<std::string_view>> language_texts;
    std::unordered_map<std::string_view, std::size_t> key_indices;
    std::vector<language_option> options;
    std::string cached_language;
};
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
            found =
                locate_language(std::string{language} + "_" + locale->country);
        }

        if (found == embedded::language_count) {
            found = locate_language(language);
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
} // namespace manotete::engine::i18n
