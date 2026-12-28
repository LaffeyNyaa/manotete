#ifndef MANOTETE_ENGINE_I18N_LOCALE_STATE_H
#define MANOTETE_ENGINE_I18N_LOCALE_STATE_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::i18n {
/// The inflated text tables of every embedded language and the active one,
/// shared by every lookup the `locale` interface forwards here.
class locale_state {
  public:
    /// @return The process's tables, inflated on first use.
    static locale_state &instance();

    /// The table index of a language code, or the language count when no
    /// embedded language matches it.
    static std::size_t locate_language(std::string_view code);

    /// Appends every code point of UTF-8 `text` to `out`.
    static void append_codepoints(std::string_view text,
                                  std::vector<std::uint32_t> &out);

    locale_state(const locale_state &) = delete;
    locale_state &operator=(const locale_state &) = delete;
    locale_state(locale_state &&) = delete;
    locale_state &operator=(locale_state &&) = delete;

    ~locale_state();

    /// Selects the language the lookups answer in; an unknown code selects the
    /// first embedded language.
    void set_language(std::string_view code);

    /// @return The code of the active language.
    [[nodiscard]] std::string_view language() const;

    /// @return The active language's text for `key`, or `key` itself when it
    /// names no entry.
    [[nodiscard]] std::string_view tr(std::string_view key) const;

    /// @return `text` with every `{KEY}` placeholder replaced by its text.
    /// @throws std::bad_alloc when the expanded text cannot be allocated.
    [[nodiscard]] std::string localize(std::string_view text) const;

    /// The selectable languages in the embedded order, relabelled in the active
    /// language; the cache refreshes only when that language changes.
    /// @throws std::bad_alloc when a container or string grows.
    const std::vector<language_option> &available_languages();

    /// Every language's texts, indexed like the embedded languages; empty when
    /// the embedded blob did not inflate.
    [[nodiscard]] const std::vector<std::vector<std::string_view>> &
    texts() const;

  private:
    locale_state();
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::i18n

#endif // MANOTETE_ENGINE_I18N_LOCALE_STATE_H
