#ifndef MANO_GAME_DATA_PACKAGE_IMPORT_TYPES_H
#define MANO_GAME_DATA_PACKAGE_IMPORT_TYPES_H

#include <stddef.h>

#include "manotete/engine/platform/archive_types.h"

/// One archived asset staged for a package import, with its rewritten payload.
typedef struct mano_package_payload {
    char *original;
    char *staged;
    unsigned char *data;
    size_t size;
} mano_package_payload_t;

/// The asset plan of one package import, keyed by its old and new folder roots.
typedef struct mano_package_staging {
    char *from_root;
    size_t from_root_size;
    char *to_root;
    char *entity_relative;
    mano_package_payload_t *items;
    size_t count;
    size_t capacity;
} mano_package_staging_t;

/// The hidden staging and backup paths one package import commits through.
typedef struct mano_package_commit_dirs {
    char *temporary_root;
    char *backup_dir;
    char *staged_dir;
    char *final_dir;
    char *category_dir;
} mano_package_commit_dirs_t;

#endif // MANO_GAME_DATA_PACKAGE_IMPORT_TYPES_H
