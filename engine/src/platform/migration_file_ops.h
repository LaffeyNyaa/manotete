#ifndef MANOTETE_ENGINE_PLATFORM_MIGRATION_FILE_OPS_H
#define MANOTETE_ENGINE_PLATFORM_MIGRATION_FILE_OPS_H

#include <string>

#include "manotete/engine/platform/file_io.h"

namespace manotete::engine::platform::detail {
/// The filesystem moves the preference migration needs, kept apart from the
/// migration's own bookkeeping so each name they touch stays owned by them.
class migration_file_ops {
  public:
    /// @return True when the entry moved, false when the rename failed.
    static bool rename_entry(const file::path_pair &paths);

    /// Whether `path` is occupied by a file or a directory; `file::exists` only
    /// accepts files, and the nested layout holds both.
    static bool path_taken(const std::string &path);
};
} // namespace manotete::engine::platform::detail

#endif // MANOTETE_ENGINE_PLATFORM_MIGRATION_FILE_OPS_H
