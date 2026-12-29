#ifndef MANO_GAME_EDITOR_IMPORT_FLOW_INTERNAL_H
#define MANO_GAME_EDITOR_IMPORT_FLOW_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/core/dialog_host_types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/script.h"
#include "manotete/game/editor/editor_types.h"
#include "manotete/game/editor/import_flow.h"

/// Private handle shared by the import flow translation units.
struct mano_import_flow {
    mano_game_t *owner;
};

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

/// Helpers shared between target resolution and result application.
void mano_import_spec_destroy(mano_import_target_spec_t *spec);

void mano_import_show_error(mano_game_t *owner, const char *reason);
const char *mano_import_file_name(const char *path);

const char *mano_import_join_literal(char **out, const char *left,
                                     const char *right);

const char *mano_import_target(const char *directory, const char *name,
                               const mano_file_name_parts_t *parts,
                               char **owned);

const mano_import_kind_entry_t *mano_import_entry_for(mano_dialog_kind_t kind);

#endif // MANO_GAME_EDITOR_IMPORT_FLOW_INTERNAL_H
