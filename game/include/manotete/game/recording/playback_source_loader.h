#ifndef MANOTETE_GAME_RECORDING_PLAYBACK_SOURCE_LOADER_H
#define MANOTETE_GAME_RECORDING_PLAYBACK_SOURCE_LOADER_H

#include <memory>
#include <string>

#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/replay_state.h"

namespace manotete::game::recording {
struct replay_derive_result;
}

namespace manotete::game::recording::detail {
/// Reads what a playback load needs before it can derive a room: the manifest
/// first, then the recording's replay source, filling in the localized failure
/// text and its detail when either cannot be used.
class playback_source_loader {
  public:
    /// @param directory Recording directory being loaded.
    /// @param loaded Manifest the call fills in.
    /// @param result Load result the failure text lands in.
    /// @return True when the manifest is readable and its protocol version is
    /// not newer than this build's.
    /// @throws std::bad_alloc when reading or localizing allocates.
    static bool read_manifest(const std::string &directory, manifest &loaded,
                              replay_derive_result &result);

    /// @param directory Recording directory being loaded.
    /// @param loaded Manifest the earlier stage filled in.
    /// @param result Load result the failure text lands in.
    /// @param shared Source the recording loaded, when it did.
    /// @return True when the source is ready to derive a room from.
    /// @throws std::bad_alloc when reading or copying the source allocates.
    static bool read_source(const std::string &directory,
                            const manifest &loaded,
                            replay_derive_result &result,
                            std::shared_ptr<const replay_source> &shared);

  private:
    /// @param directory Recording directory whose manifest is weighed.
    /// @return True when the directory records a format this build cannot read.
    /// @throws std::bad_alloc when reading the manifest allocates.
    static bool version_mismatch(const std::string &directory);
};
} // namespace manotete::game::recording::detail

#endif // MANOTETE_GAME_RECORDING_PLAYBACK_SOURCE_LOADER_H
