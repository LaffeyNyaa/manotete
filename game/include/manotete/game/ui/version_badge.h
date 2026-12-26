#ifndef MANOTETE_GAME_UI_VERSION_BADGE_H
#define MANOTETE_GAME_UI_VERSION_BADGE_H

#include <memory>
#include <string>
#include <string_view>

namespace manotete::game::ui::detail {
/// The version badge is a product token in every language, so its prefix stays
/// untranslated; the version itself is fixed for the whole run, so the badge is
/// formatted once behind the version string it shows.
class version_badge {
  public:
    /// @return The process's badge, shared by every frame that shows it.
    static version_badge &instance();

    version_badge(const version_badge &) = delete;
    version_badge &operator=(const version_badge &) = delete;
    version_badge(version_badge &&) = delete;
    version_badge &operator=(version_badge &&) = delete;

    ~version_badge();

    /// The badge text for `version`, rebuilt only when the version changes.
    /// @param version Version string the badge shows.
    /// @return The stored text, owned by the badge.
    /// @throws std::bad_alloc when the text cannot be allocated.
    const std::string &text(std::string_view version);

  private:
    version_badge();

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_VERSION_BADGE_H
