#ifndef MANO_ENGINE_PLATFORM_MIGRATION_FILE_OPS_H
#define MANO_ENGINE_PLATFORM_MIGRATION_FILE_OPS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"

/// Moves one directory entry, the primitive the preference migration needs.
/// The failure is returned rather than reported, because the first log record
/// would open the log file inside the folder that is still waiting to move.
/// @param renamed Receives true when the entry moved, false when the rename
/// failed; may be NULL.
/// @return OK, ERR_INVALID for a NULL path side, or the status of the
/// underlying rename.
mano_status_t mano_migration_file_ops_rename(const char *source,
                                             size_t source_size,
                                             const char *destination,
                                             size_t destination_size,
                                             bool *renamed);

/// @param taken Receives true when a file or a directory occupies `path`, since
/// the nested layout holds both kinds.
/// @return OK, ERR_INVALID for a NULL out parameter, or ERR_IO with `errno`
/// set.
mano_status_t mano_migration_file_ops_path_taken(const char *path,
                                                 size_t path_size, bool *taken);

#endif // MANO_ENGINE_PLATFORM_MIGRATION_FILE_OPS_H
