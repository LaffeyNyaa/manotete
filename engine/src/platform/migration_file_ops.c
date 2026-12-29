#include "manotete/engine/platform/migration_file_ops.h"

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"

mano_status_t mano_migration_file_ops_rename(const char *source,
                                             size_t source_size,
                                             const char *destination,
                                             size_t destination_size,
                                             bool *renamed) {
    if (renamed != NULL) {
        *renamed = false;
    }

    const mano_file_path_pair_t pair = {source, source_size, destination,
                                        destination_size};

    const mano_status_t status = mano_file_io_rename(&pair);

    if (renamed != NULL) {
        *renamed = status == MANO_OK;
    }

    return status;
}

mano_status_t mano_migration_file_ops_path_taken(const char *path,
                                                 size_t path_size,
                                                 bool *taken) {
    if (taken == NULL) {
        return MANO_ERR_INVALID;
    }

    bool exists = false;
    bool directory = false;

    (void)mano_file_io_exists(path, path_size, &exists);

    if (!exists) {
        (void)mano_file_io_is_directory(path, path_size, &directory);
    }

    *taken = exists || directory;
    return MANO_OK;
}
