#ifndef MANOTETE_GAME_ASSETS_ONLINE_VOICE_REPORTER_H
#define MANOTETE_GAME_ASSETS_ONLINE_VOICE_REPORTER_H

#include <string>
#include <string_view>

namespace manotete::game::assets::detail {
/// Stores a localized failure reason into the optional recipient the online
/// voice API takes, so a caller that only wants the voice id can pass null.
class online_voice_reporter {
  public:
    /// Writes the localized form of `reason` into `error` and does nothing
    /// when `error` is null.
    /// @param error Optional recipient for the localized reason.
    /// @param reason Localization key naming the failure.
    /// @throws std::bad_alloc when the localized text cannot be stored.
    static void set_error(std::string *error, std::string_view reason);
};
} // namespace manotete::game::assets::detail

#endif // MANOTETE_GAME_ASSETS_ONLINE_VOICE_REPORTER_H
