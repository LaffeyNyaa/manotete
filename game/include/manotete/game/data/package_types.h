#ifndef MANO_GAME_DATA_PACKAGE_TYPES_H
#define MANO_GAME_DATA_PACKAGE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// The entity kind a package carries.
typedef enum mano_package_kind {
    MANO_PACKAGE_KIND_MAP = 0,
    MANO_PACKAGE_KIND_CHARACTER,
} mano_package_kind_t;

/// The identity a package manifest declares.
typedef struct mano_package_info {
    mano_package_kind_t kind;
    char *source_id;

    /// The trimmed display name, which is also the id and folder the entity
    /// lands in.
    char *id;

    char *name;
} mano_package_info_t;

/// One package operation outcome; `error` is owned, NULL on success, localized
/// text the caller releases with `mano_package_result_destroy`.
typedef struct mano_package_result {
    bool ok;
    char *error;
} mano_package_result_t;

/// The outcome of reading a package manifest without writing anything.
typedef struct mano_package_probe_result {
    bool ok;
    mano_package_info_t info;
    char *error;
} mano_package_probe_result_t;

/// The library folder and document file one package kind lands in.
typedef struct mano_package_slot {
    const char *category;
    size_t category_size;
    const char *entity_file;
    size_t entity_file_size;
} mano_package_slot_t;

/// The suffix an exported package carries, so a file the user typed by hand
/// keeps the name the importer looks for.
#define MANO_MAP_PACKAGE_EXTENSION ".manotetemap"
#define MANO_CHARACTER_PACKAGE_EXTENSION ".manotetecharacter"

#endif // MANO_GAME_DATA_PACKAGE_TYPES_H
