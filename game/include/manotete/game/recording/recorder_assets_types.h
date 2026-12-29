#ifndef MANO_GAME_RECORDING_RECORDER_ASSETS_TYPES_H
#define MANO_GAME_RECORDING_RECORDER_ASSETS_TYPES_H

#include <stddef.h>

#include "manotete/game/recording/definition_types.h"

/// One source file copied into a recording, with the asset-relative path it is
/// stored under. Every text is NUL-terminated and owned.
typedef struct mano_asset_copy {
    char *source;
    char *rel;
} mano_asset_copy_t;

typedef struct mano_asset_copy_list {
    mano_asset_copy_t *items;
    size_t count;
    size_t capacity;
} mano_asset_copy_list_t;

/// The recorded map definition and the copies of the assets it references.
typedef struct mano_map_assets {
    mano_recording_map_definition_t definition;
    mano_asset_copy_list_t copies;
} mano_map_assets_t;

/// The recorded character definition and the copies of the assets it
/// references.
typedef struct mano_character_assets {
    mano_recording_character_definition_t definition;
    mano_asset_copy_list_t copies;
} mano_character_assets_t;

#endif // MANO_GAME_RECORDING_RECORDER_ASSETS_TYPES_H
