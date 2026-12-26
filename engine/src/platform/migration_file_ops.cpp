#include "manotete/engine/platform/migration_file_ops.h"

#include <string>

#include <SDL3/SDL.h>

#include "manotete/engine/platform/file_io.h"

namespace manotete::engine::platform::detail {
bool migration_file_ops::rename_entry(const file::path_pair &paths) {
    // SDL's C path API needs NUL-terminated text, and the pair's views only
    // borrow, so the rename copies each side into an owning buffer.
    const std::string source(paths.source);
    const std::string destination(paths.destination);
    return SDL_RenamePath(source.c_str(), destination.c_str());
}

bool migration_file_ops::path_taken(const std::string &path) {
    return file::file_io::exists(path) || file::file_io::is_directory(path);
}
} // namespace manotete::engine::platform::detail
