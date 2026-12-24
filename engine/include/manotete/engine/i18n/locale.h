#ifndef MANOTETE_ENGINE_I18N_LOCALE_H
#define MANOTETE_ENGINE_I18N_LOCALE_H

#include <cstdint>
#include <exception>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include "locales_embedded.h"

namespace manotete::engine::i18n {
/// A selectable language: its code and its localized display name.
struct language_option {
    std::string code;
    std::string name;
};

/// Owns the active language and the embedded text tables.
class locale {
  public:
    /// The language code preferred by the system, or the default language.
    /// @throws std::bad_alloc when the detected code cannot be allocated.
    static std::string detect();

    /// The languages the text tables provide, default language first; the names
    /// are localized, so the list changes when the language does.
    static const std::vector<language_option> &available_languages();

    /// Selects the language of `tr`; an unknown code selects the default one.
    /// @throws std::bad_alloc when language options are built.
    static void set_language(std::string_view code);

    static std::string_view language();

    /// The text of a `key::` identifier, or the identifier when it is unknown.
    static std::string_view tr(std::string_view key);

    /// `text` with every `{KEY}` placeholder replaced by the text of `KEY`.
    /// @throws std::bad_alloc when the expanded text cannot be allocated.
    static std::string localize(std::string_view text);

    /// Every code point the text tables of all languages use, sorted and
    /// unique.
    /// @throws std::bad_alloc when the result vector grows.
    static std::vector<std::uint32_t> codepoints();

    /// Every code point `text` contains, sorted and unique.
    /// @throws std::bad_alloc when the result vector grows.
    static std::vector<std::uint32_t> codepoints_of(std::string_view text);

    /// Formats the localized template of `template_id` with `std::format`-style
    /// arguments. The id owns the template, so code never holds a visible
    /// format string.
    /// @throws std::bad_alloc when the localized text cannot be allocated.
    template <typename... arg_types>
    static std::string format(std::string_view template_id,
                              const arg_types &...args) {
        std::string text{tr(template_id)};

        try {
            return std::vformat(text, std::make_format_args(args...));
        } catch (const std::exception &) {
            return text;
        }
    }

    struct format_fn {
        template <typename... arg_types>
        std::string operator()(std::string_view template_id,
                               const arg_types &...args) const {
            return locale::format(template_id, args...);
        }
    };
};

inline constexpr auto tr = &locale::tr;
inline constexpr locale::format_fn format{};
} // namespace manotete::engine::i18n

#endif // MANOTETE_ENGINE_I18N_LOCALE_H
