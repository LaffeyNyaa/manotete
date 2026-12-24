#ifndef MANOTETE_GAME_RECORDING_PACKAGE_H
#define MANOTETE_GAME_RECORDING_PACKAGE_H

#include <string>
#include <string_view>

namespace manotete::game::recording {
/// What an export packs: the recording directory to read and the archive file
/// to write, which may be a content URI. Bundled because both are paths, so a
/// swap asks the packer to read a file as a directory and the failure it
/// reports names neither argument.
struct export_request {
    std::string_view directory;
    std::string_view output;
};

/// What an import unpacks: the archive to read, which may be a content URI, and
/// the recordings root to file the fresh directory under. Bundled for the same
/// reason as `export_request`; a swap here unpacks beside the archive instead
/// of into the library, and the caller never learns which of the two it asked
/// for.
struct import_request {
    std::string_view source;
    std::string_view root;
};

/// What an import hands back: the fresh directory it filled, and why it did
/// not. Bundled because the two were adjacent output parameters, so a call
/// could file the directory under `error` and the caller would read a failure
/// reason as a path.
struct import_result {
    std::string imported_directory;
    std::string error;
};

/// Self-contained recording archive export and import.
class package_ops {
  public:
    /// Writes one recording directory into a single self-contained archive. The
    /// output may be a content URI.
    static bool export_archive(const export_request &request,
                               std::string &error);

    /// Unpacks one archive into the recordings root under a fresh, unique name.
    /// The input may be a content URI.
    static bool import_archive(const import_request &request,
                               import_result &result);
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_PACKAGE_H
