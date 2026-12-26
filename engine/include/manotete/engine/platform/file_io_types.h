#ifndef MANOTETE_ENGINE_PLATFORM_FILE_IO_TYPES_H
#define MANOTETE_ENGINE_PLATFORM_FILE_IO_TYPES_H

#include <cstdint>
#include <string>
#include <string_view>

namespace manotete::engine::platform::file {
/// The kind of filesystem change whose failure the game reports to the player.
enum class file_operation : std::uint8_t { Write = 0, Remove, MakeDir, Copy };
/// Which directory entries a scan reports; the libraries hold both packages and
/// folders, and every caller needs one kind only.
enum class entry_filter : std::uint8_t { All = 0, Files, Directories };

/// One failed filesystem change, queued for the game's shared error dialog.
/// `detail` carries the platform error text for the log and never reaches the
/// dialog, whose body stays localized.
struct file_failure {
    file_operation operation = file_operation::Write;
    std::string path;
    std::string detail;
};

/// One existing file and the name it is copied or renamed to. Bundling the two
/// is the point: a reversed pair overwrites the source instead of failing, and
/// both members reach SDL's C path API, so each must stay NUL-terminated.
struct path_pair {
    std::string_view source;
    std::string_view destination;
};

/// A directory and one entry inside it, the shape every path in the game is
/// assembled from. A reversed pair inverts a layout silently instead of
/// failing, and the pair reaches SDL's C path API, so each view must stay
/// NUL-terminated.
struct path_child {
    std::string_view directory;
    std::string_view name;
};
} // namespace manotete::engine::platform::file

#endif // MANOTETE_ENGINE_PLATFORM_FILE_IO_TYPES_H
