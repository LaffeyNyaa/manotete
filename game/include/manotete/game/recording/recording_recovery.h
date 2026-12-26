#ifndef MANOTETE_GAME_RECORDING_RECORDING_RECOVERY_H
#define MANOTETE_GAME_RECORDING_RECORDING_RECOVERY_H

#include <string>
#include <string_view>

#include "manotete/game/recording/manifest.h"

namespace manotete::game::recording::detail {
/// Finishes a recording an interrupted session left behind: rebuilds its
/// manifest from the journal and writes the done marker.
class recording_recovery {
  public:
    /// @param directory Borrowed directory of the recording to finalize.
    /// @param name Recording name written into the repaired manifest.
    /// @param partial Borrowed manifest read earlier, or null when none was.
    /// @param out Filled with the repaired manifest only on success.
    /// @param error Filled with the localized reason on failure.
    /// @return True when the repaired manifest and done marker were written.
    /// @throws std::bad_alloc or std::exception when reading, writing or
    /// allocating fails.
    static bool finalize_recording(const std::string &directory,
                                   std::string_view name,
                                   const manifest *partial, manifest &out,
                                   std::string &error);

  private:
    /// @param error Filled with either `detail` or the localized
    /// `fallback_key`.
    /// @param detail Borrowed specific failure text, empty to use the key.
    /// @param fallback_key Localization key used when `detail` is empty.
    /// @return Always false, so callers can return it directly.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool fail_text(std::string &error, const std::string &detail,
                          std::string_view fallback_key);
};
} // namespace manotete::game::recording::detail

#endif // MANOTETE_GAME_RECORDING_RECORDING_RECOVERY_H
