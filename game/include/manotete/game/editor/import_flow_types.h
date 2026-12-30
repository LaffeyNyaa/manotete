#ifndef MANO_GAME_EDITOR_IMPORT_FLOW_TYPES_H
#define MANO_GAME_EDITOR_IMPORT_FLOW_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/core/dialog_host_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/script.h"
#include "manotete/game/editor/editor_types.h"
#include "manotete/game/editor/import_flow.h"

/// Resolved owner of a pending media import.
typedef struct mano_import_owner {
    mano_character_t *character_data;
    mano_map_t *map_data;
    mano_script_document_t *script_data;
    char **relative;
    const char *category;
    const char *id;
    bool save_character;
    bool save_map;
    bool save_script;
    bool forget;
    bool music;
    bool preset_voice;
} mano_import_owner_t;

/// Specifications used to construct a destination path.
typedef struct mano_import_target_spec {
    char *directory;
    char *generated_name;
    const char *name;
    const char *prefix;
} mano_import_target_spec_t;

typedef bool (*mano_import_target_fn)(mano_import_flow_t *flow,
                                      mano_import_job_t *job, const char *path,
                                      size_t path_size,
                                      mano_import_target_spec_t *spec);

typedef bool (*mano_import_owner_fn)(mano_import_flow_t *flow,
                                     mano_import_job_t *job,
                                     mano_import_owner_t *out);

typedef struct mano_import_kind_entry {
    mano_dialog_kind_t kind;
    mano_import_target_fn resolve_target;
    mano_import_owner_fn resolve_owner;
} mano_import_kind_entry_t;

#endif // MANO_GAME_EDITOR_IMPORT_FLOW_TYPES_H
