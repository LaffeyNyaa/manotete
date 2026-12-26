#ifndef MANOTETE_GAME_RECORDING_RECORDING_MUTATION_H
#define MANOTETE_GAME_RECORDING_RECORDING_MUTATION_H

#include <string>
#include <string_view>

#include "manotete/game/recording/library_worker.h"

namespace manotete::game::recording::detail {
/// Runs the filesystem side of one library mutation — rename, import or remove
/// — against the recording library root, recording any failure on the job.
class recording_mutation {
  public:
    /// @param job Borrowed job whose error text is filled on failure.
    /// @param detail Borrowed specific failure text, empty to use
    /// `fallback_key`.
    /// @param fallback_key Localization key used when `detail` is empty.
    /// @return Always false, so callers can return it directly.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool fail_job(mutation_job &job, const std::string &detail,
                         std::string_view fallback_key);

    /// @param job Borrowed job whose error text is filled.
    /// @param text_key Localization key written into the job.
    /// @return Always false, so callers can return it directly.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool fail_job(mutation_job &job, std::string_view text_key);

    /// @param root Borrowed library root directory.
    /// @param directory Borrowed directory of the recording to discard.
    /// @return True when the recording was trashed or removed.
    /// @throws std::bad_alloc or std::exception when file operations fail.
    static bool discard_recording(const std::string &root,
                                  const std::string &directory);

    /// Renames the job's recording folder and updates its manifest name,
    /// staging a case-only rename through a temporary sibling first.
    /// @param root Borrowed library root directory.
    /// @param job Borrowed job carrying the source directory and target name.
    /// @return True when the rename landed.
    /// @throws std::bad_alloc or std::exception when file operations fail.
    static bool rename_recording(const std::string &root, mutation_job &job);

    /// Imports the job's package archive into the library root and prunes the
    /// library back to its limits.
    /// @param root Borrowed library root directory.
    /// @param job Borrowed job carrying the archive path.
    /// @return True when the archive was imported.
    /// @throws std::bad_alloc or std::exception when file operations fail.
    static bool import_recording(const std::string &root, mutation_job &job);

  private:
    /// @param root Borrowed library root directory.
    /// @param name Borrowed candidate recording name.
    /// @param own_directory Borrowed directory of the recording being renamed.
    /// @return True when another directory already uses the name.
    /// @throws std::bad_alloc or std::exception when listing fails.
    static bool name_taken(const std::string &root, const std::string &name,
                           const std::string &own_directory);
};
} // namespace manotete::game::recording::detail

#endif // MANOTETE_GAME_RECORDING_RECORDING_MUTATION_H
