#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/package.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/script/package.h"
#include "manotete/game/script/package_parts.h"

#include "manotete/apps/game_wiring.h"
#include "manotete/apps/game_wiring_state.h"

typedef struct {
    bool is_map;
    mano_map_t map_data;
    mano_character_t character_data;
} export_snapshot_t;

static mano_status_t take_error(char **out_error, char *error) {
    if (error != NULL) {
        *out_error = error;
        return MANO_ERR_IO;
    }

    return MANO_OK;
}

static char *with_extension(const char *path, size_t path_size,
                            const char *extension) {
    const size_t extension_size = strlen(extension);

    if (mano_file_io_is_content_uri(path, path_size) ||
        mano_file_has_extension(path, path_size, extension, extension_size)) {
        return NULL;
    }

    char *copy = malloc(path_size + extension_size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, path, path_size);
    memcpy(copy + path_size, extension, extension_size + 1U);
    return copy;
}

static void *hook_capture_package_export(void *user, bool is_map) {
    mano_game_t *game = mano_game_wiring_of(user)->game;
    export_snapshot_t *snapshot = calloc(1U, sizeof(*snapshot));

    if (snapshot == NULL) {
        return NULL;
    }

    snapshot->is_map = is_map;

    if (is_map) {
        const mano_map_t *map_data = mano_game_current_map(game);

        if (map_data == NULL ||
            mano_map_clone(map_data, &snapshot->map_data) != MANO_OK) {
            free(snapshot);
            return NULL;
        }

        (void)mano_store_map_save(mano_game_data(game), map_data);
    } else {
        const mano_character_t *character = mano_game_current_character(game);

        if (character == NULL ||
            mano_character_clone(character, &snapshot->character_data) !=
                MANO_OK) {
            free(snapshot);
            return NULL;
        }

        (void)mano_store_character_save(mano_game_data(game), character);
    }

    return snapshot;
}

static void hook_release_package_export(void *user, void *snapshot) {
    (void)user;
    export_snapshot_t *export = snapshot;

    if (export == NULL) {
        return;
    }

    if (export->is_map) {
        mano_map_destroy(&export->map_data);
    } else {
        mano_character_destroy(&export->character_data);
    }

    free(export);
}

static mano_status_t hook_package_probe(void *user, const char *path,
                                        size_t path_size, char **out_id,
                                        char **out_name, bool *out_is_map,
                                        char **out_error) {
    (void)user;

    const mano_package_probe_result_t result =
        mano_package_probe_package(path, path_size);

    *out_id = result.info.id;
    *out_name = result.info.name;
    *out_is_map = result.info.kind == MANO_PACKAGE_KIND_MAP;
    return take_error(out_error, result.error);
}

static mano_status_t hook_package_import(void *user, const char *path,
                                         size_t path_size, bool is_map,
                                         bool overwrite, char **out_imported_id,
                                         char **out_error) {
    const mano_store_t *data = mano_game_data(mano_game_wiring_of(user)->game);

    const mano_package_result_t result =
        is_map ? mano_package_import_map(data, path, path_size, overwrite,
                                         out_imported_id)
               : mano_package_import_character(data, path, path_size, overwrite,
                                               out_imported_id);

    return take_error(out_error, result.error);
}

static mano_status_t hook_package_export(void *user, void *snapshot,
                                         const char *path, size_t path_size,
                                         bool is_map, char **out_error) {
    const export_snapshot_t *export = snapshot;
    const mano_store_t *data = mano_game_data(mano_game_wiring_of(user)->game);

    const char *extension =
        is_map ? MANO_MAP_PACKAGE_EXTENSION : MANO_CHARACTER_PACKAGE_EXTENSION;

    char *target = with_extension(path, path_size, extension);
    const char *final_path = target != NULL ? target : path;
    const size_t final_size = target != NULL ? strlen(target) : path_size;

    const mano_package_result_t result =
        is_map ? mano_package_export_map(data, &export->map_data, final_path,
                                         final_size)
               : mano_package_export_character(data, &export->character_data,
                                               final_path, final_size);

    free(target);
    return take_error(out_error, result.error);
}

static mano_status_t decode_script(const char *json, size_t json_size,
                                   mano_script_document_t *out) {
    mano_json_t *root = NULL;

    if (mano_json_parse(json, json_size, &root) != MANO_OK) {
        return MANO_ERR_PARSE;
    }

    const mano_status_t status =
        mano_script_package_document_from_json(root, out) ? MANO_OK
                                                          : MANO_ERR_PARSE;

    mano_json_destroy(root);
    return status;
}

static mano_status_t hook_stage_script_import(void *user, const char *path,
                                              size_t path_size,
                                              char **out_document_json,
                                              char **out_imported_id,
                                              char **out_error) {
    const mano_store_t *data = mano_game_data(mano_game_wiring_of(user)->game);
    mano_script_document_t document;
    (void)mano_script_document_init(&document);

    const mano_script_package_result_t result =
        mano_script_package_stage_import(data, path, path_size, &document,
                                         out_imported_id);

    if (!result.ok) {
        mano_script_document_destroy(&document);
        return take_error(out_error, result.error);
    }

    mano_json_t *json = mano_script_package_script_to_json(&document);

    const mano_text_result_t dumped =
        json != NULL ? mano_json_dump(json)
                     : (mano_text_result_t){MANO_ERR_ALLOC, NULL};

    mano_json_destroy(json);
    mano_script_document_destroy(&document);

    if (dumped.status != MANO_OK) {
        free(*out_imported_id);
        *out_imported_id = NULL;
        return dumped.status;
    }

    *out_document_json = dumped.text;
    return MANO_OK;
}

static mano_status_t hook_export_script(void *user, const char *document_json,
                                        size_t json_size, const char *path,
                                        size_t path_size, char **out_error) {
    const mano_store_t *data = mano_game_data(mano_game_wiring_of(user)->game);
    mano_script_document_t script;
    (void)mano_script_document_init(&script);

    if (decode_script(document_json, json_size, &script) != MANO_OK) {
        mano_script_document_destroy(&script);
        return MANO_ERR_PARSE;
    }

    const mano_script_package_result_t result =
        mano_script_package_export(data, &script, path, path_size);

    mano_script_document_destroy(&script);
    return take_error(out_error, result.error);
}

static size_t hook_script_export_index(void *user) {
    const mano_script_editor_state_t *editor =
        mano_game_script_editor_const(mano_game_wiring_of(user)->game);

    return editor != NULL ? editor->script_index : 0U;
}

static mano_status_t hook_script_document_json(void *user, size_t index,
                                               char **out_json) {
    mano_game_t *game = mano_game_wiring_of(user)->game;
    mano_store_t *data = mano_game_data(game);
    const mano_script_list_t *scripts = mano_store_scripts(data);

    if (index >= scripts->count || !mano_store_script_save(data, index)) {
        return MANO_ERR_NOT_FOUND;
    }

    mano_json_t *json =
        mano_script_package_script_to_json(&scripts->items[index]);

    const mano_text_result_t dumped =
        json != NULL ? mano_json_dump(json)
                     : (mano_text_result_t){MANO_ERR_ALLOC, NULL};

    mano_json_destroy(json);

    if (dumped.status != MANO_OK) {
        return dumped.status;
    }

    *out_json = dumped.text;
    return MANO_OK;
}

static void hook_add_script_document(void *user, const char *document_json,
                                     size_t json_size, const char *imported_id,
                                     size_t imported_id_size) {
    (void)imported_id;
    (void)imported_id_size;
    mano_game_t *game = mano_game_wiring_of(user)->game;
    mano_store_t *data = mano_game_data(game);
    mano_script_document_t script;
    (void)mano_script_document_init(&script);

    if (decode_script(document_json, json_size, &script) != MANO_OK) {
        mano_script_document_destroy(&script);
        return;
    }

    mano_script_list_t *scripts = mano_store_scripts_mut(data);

    if (mano_list_reserve((void **)&scripts->items, &scripts->capacity,
                          scripts->count + 1U,
                          sizeof(mano_script_document_t)) != MANO_OK) {
        mano_script_document_destroy(&script);
        return;
    }

    scripts->items[scripts->count++] = script;

    mano_script_editor_state_t *editor = mano_game_script_editor(game);

    if (editor != NULL) {
        editor->script_index = scripts->count - 1U;
    }
}

void mano_game_wiring_install_package_hooks(mano_game_wiring_t *wiring) {
    mano_game_hooks_t *hooks = &wiring->hooks;

    hooks->capture_package_export = hook_capture_package_export;
    hooks->release_package_export = hook_release_package_export;
    hooks->package_probe = hook_package_probe;
    hooks->package_import = hook_package_import;
    hooks->package_export = hook_package_export;
    hooks->stage_script_import = hook_stage_script_import;
    hooks->export_script = hook_export_script;
    hooks->script_export_index = hook_script_export_index;
    hooks->script_document_json = hook_script_document_json;
    hooks->add_script_document = hook_add_script_document;
}
