#include "manotete/game/data/rename.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/rename_transaction.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/store_types.h"
#include "manotete/game/data/text.h"

#include "locales_embedded.h"

typedef struct rename_ops {
    void (*rewrite)(void *entity, const mano_id_pair_t *rename);

    void (*assign)(void *entity, const char *name, size_t name_size,
                   bool moved);

    bool (*save)(const mano_store_t *data, const void *entity);
    void (*restore)(void *entity, const void *original);
} rename_ops_t;

static const char *validate_name(const char *value, size_t value_size) {
    if (value_size == 0U) {
        return mano_locale_instance_tr(mano_i18n_embedded_key_errNameEmpty);
    }

    if (!mano_name_usable(value, value_size)) {
        return mano_locale_instance_tr(mano_i18n_embedded_key_errNameInvalid);
    }

    return "";
}

static const char *trimmed_name(const char *name, size_t name_size, char **out,
                                size_t *out_size) {
    const char *invalid = validate_name(name, name_size);

    if (invalid[0] != '\0') {
        return invalid;
    }

    const mano_text_result_t value = mano_name_trim(name, name_size);

    if (value.status != MANO_OK) {
        return mano_locale_instance_tr(mano_i18n_embedded_key_errRenameFailed);
    }

    invalid = validate_name(value.text, strlen(value.text));

    if (invalid[0] != '\0') {
        free(value.text);
        return invalid;
    }

    *out = value.text;
    *out_size = strlen(value.text);
    return "";
}

static char *category_path(const mano_store_t *data, const char *category,
                           size_t category_size, const char *id,
                           size_t id_size) {
    const mano_text_result_t relative =
        mano_file_join(category, category_size, id, id_size);

    if (relative.status != MANO_OK) {
        return NULL;
    }

    const mano_text_result_t full =
        mano_store_path(data, relative.text, strlen(relative.text));

    free(relative.text);
    return full.text;
}

static bool move_category(const mano_store_t *data, const char *category,
                          size_t category_size, const char *old_id,
                          size_t old_id_size, const char *new_id,
                          size_t new_id_size) {
    char *source =
        category_path(data, category, category_size, old_id, old_id_size);

    char *destination =
        category_path(data, category, category_size, new_id, new_id_size);

    const bool moved = source != NULL && destination != NULL &&
                       mano_rename_directory(source, strlen(source),
                                             destination, strlen(destination));

    free(source);
    free(destination);
    return moved;
}

static bool cascades_scripts(const mano_store_t *store) {
    return store != NULL && mano_store_scripts(store) != NULL;
}

static const char *
commit_rename(mano_store_t *data, void *target, const void *original,
              const mano_script_list_t *scripts, const char *old_id,
              size_t old_id_size, const char *new_id, size_t new_id_size,
              const char *category, size_t category_size,
              const rename_ops_t *ops, bool cascades, bool cascade_characters) {
    const bool moved =
        old_id_size != new_id_size ||
        (old_id_size != 0U && memcmp(old_id, new_id, old_id_size) != 0);

    const mano_id_pair_t rename = {(char *)old_id, (char *)new_id};
    bool saved = true;

    if (moved) {
        ops->rewrite(target, &rename);
    }

    ops->assign(target, new_id, new_id_size, moved);
    saved = ops->save(data, target);

    if (moved && cascades) {
        saved = mano_rename_transaction_save_script_renames(
                    data, &rename, cascade_characters) &&
                saved;
    }

    if (saved) {
        return "";
    }

    if (moved) {
        (void)move_category(data, category, category_size, new_id, new_id_size,
                            old_id, old_id_size);
    }

    ops->restore(target, original);
    (void)ops->save(data, original);

    if (moved && cascades) {
        mano_rename_transaction_restore_scripts(data, scripts);
    }

    return mano_locale_instance_tr(mano_i18n_embedded_key_errRenameFailed);
}

static void character_rewrite(void *entity, const mano_id_pair_t *rename) {
    mano_entity_paths_rewrite_character_paths(entity, rename);
}

static void character_assign(void *entity, const char *name, size_t name_size,
                             bool moved) {
    mano_character_t *target = entity;

    if (moved) {
        (void)mano_text_assign(&target->id, name, name_size);
    }

    (void)mano_text_assign(&target->name, name, name_size);
}

static bool character_save(const mano_store_t *data, const void *entity) {
    return mano_store_character_save(data, entity);
}

static void character_restore(void *entity, const void *original) {
    mano_character_destroy(entity);
    (void)mano_character_clone(original, entity);
}

const char *mano_rename_character(const mano_store_t *store, size_t index,
                                  const char *name, size_t name_size) {
    if (store == NULL || index >= mano_store_characters(store)->count) {
        return mano_locale_instance_tr(mano_i18n_embedded_key_errRenameFailed);
    }

    char *value = NULL;
    size_t value_size = 0U;
    const char *invalid = trimmed_name(name, name_size, &value, &value_size);

    if (invalid[0] != '\0') {
        return invalid;
    }

    mano_character_t *target = mano_store_character_at(store, index);
    const char *old_id = target->id;
    const size_t old_id_size = old_id != NULL ? strlen(old_id) : 0U;

    if (old_id_size == value_size &&
        (old_id_size == 0U || memcmp(old_id, value, old_id_size) == 0) &&
        ((target->name == NULL && value_size == 0U) ||
         (target->name != NULL && strcmp(target->name, value) == 0))) {
        free(value);
        return "";
    }

    if (mano_store_character_name_taken(store, value, value_size, old_id,
                                        old_id_size)) {
        free(value);

        return mano_locale_instance_tr(
            mano_i18n_embedded_key_errNameDuplicateCharacter);
    }

    const bool moved =
        old_id_size != value_size ||
        (old_id_size != 0U && memcmp(old_id, value, old_id_size) != 0);

    mano_character_t original = {0};

    if (mano_character_clone(target, &original) != MANO_OK) {
        free(value);
        return mano_locale_instance_tr(mano_i18n_embedded_key_errRenameFailed);
    }

    if (moved && !move_category(store, "characters", sizeof("characters") - 1U,
                                old_id, old_id_size, value, value_size)) {
        mano_character_destroy(&original);
        free(value);
        return mano_locale_instance_tr(mano_i18n_embedded_key_errRenameFailed);
    }

    const mano_script_list_t *scripts = mano_store_scripts(store);
    const mano_script_list_t empty_scripts = {NULL, 0U, 0U};

    const rename_ops_t ops = {character_rewrite, character_assign,
                              character_save, character_restore};

    const char *result =
        commit_rename(store, target, &original,
                      cascades_scripts(store) ? scripts : &empty_scripts,
                      old_id, old_id_size, value, value_size, "characters",
                      sizeof("characters") - 1U, &ops, true, true);

    mano_character_destroy(&original);
    free(value);
    return result;
}

static void map_rewrite(void *entity, const mano_id_pair_t *rename) {
    mano_entity_paths_rewrite_map_paths(entity, rename);
}

static void map_assign(void *entity, const char *name, size_t name_size,
                       bool moved) {
    mano_map_t *target = entity;

    if (moved) {
        (void)mano_text_assign(&target->id, name, name_size);
    }

    (void)mano_text_assign(&target->name, name, name_size);
}

static bool map_save(const mano_store_t *data, const void *entity) {
    return mano_store_map_save(data, entity);
}

static void map_restore(void *entity, const void *original) {
    mano_map_destroy(entity);
    (void)mano_map_clone(original, entity);
}

const char *mano_rename_map(const mano_store_t *store, size_t index,
                            const char *name, size_t name_size) {
    if (store == NULL || index >= mano_store_maps(store)->count) {
        return mano_locale_instance_tr(mano_i18n_embedded_key_errRenameFailed);
    }

    char *value = NULL;
    size_t value_size = 0U;
    const char *invalid = trimmed_name(name, name_size, &value, &value_size);

    if (invalid[0] != '\0') {
        return invalid;
    }

    mano_map_t *target = mano_store_map_at(store, index);
    const char *old_id = target->id;
    const size_t old_id_size = old_id != NULL ? strlen(old_id) : 0U;

    if (old_id_size == value_size &&
        (old_id_size == 0U || memcmp(old_id, value, old_id_size) == 0) &&
        ((target->name == NULL && value_size == 0U) ||
         (target->name != NULL && strcmp(target->name, value) == 0))) {
        free(value);
        return "";
    }

    if (mano_store_map_name_taken(store, value, value_size, old_id,
                                  old_id_size)) {
        free(value);

        return mano_locale_instance_tr(
            mano_i18n_embedded_key_errNameDuplicateMap);
    }

    const bool moved =
        old_id_size != value_size ||
        (old_id_size != 0U && memcmp(old_id, value, old_id_size) != 0);

    mano_map_t original = {0};

    if (mano_map_clone(target, &original) != MANO_OK) {
        free(value);
        return mano_locale_instance_tr(mano_i18n_embedded_key_errRenameFailed);
    }

    if (moved && !move_category(store, "maps", sizeof("maps") - 1U, old_id,
                                old_id_size, value, value_size)) {
        mano_map_destroy(&original);
        free(value);
        return mano_locale_instance_tr(mano_i18n_embedded_key_errRenameFailed);
    }

    const mano_script_list_t *scripts = mano_store_scripts(store);
    const mano_script_list_t empty_scripts = {NULL, 0U, 0U};
    const rename_ops_t ops = {map_rewrite, map_assign, map_save, map_restore};

    const char *result = commit_rename(
        store, target, &original,
        cascades_scripts(store) ? scripts : &empty_scripts, old_id, old_id_size,
        value, value_size, "maps", sizeof("maps") - 1U, &ops, true, false);

    mano_map_destroy(&original);
    free(value);
    return result;
}

static void script_rewrite(void *entity, const mano_id_pair_t *rename) {
    mano_entity_paths_rewrite_script_voice_paths(entity, rename);
}

static void script_assign(void *entity, const char *name, size_t name_size,
                          bool moved) {
    mano_script_document_t *target = entity;

    if (moved) {
        (void)mano_text_assign(&target->id, name, name_size);
    }

    (void)mano_text_assign(&target->name, name, name_size);
}

static bool script_save(const mano_store_t *data, const void *entity) {
    // The folder move already carries the snapshot tree to its new name, so
    // only the sidecar documents need their paths repointed.
    (void)mano_script_snapshot_write(data, entity);
    return mano_store_script_save_document(data, entity);
}

static void script_restore(void *entity, const void *original) {
    mano_script_document_destroy(entity);
    (void)mano_script_document_clone(original, entity);
}

const char *mano_rename_script(const mano_store_t *store, size_t index,
                               const char *name, size_t name_size) {
    if (store == NULL || index >= mano_store_scripts(store)->count) {
        return mano_locale_instance_tr(mano_i18n_embedded_key_errRenameFailed);
    }

    char *value = NULL;
    size_t value_size = 0U;
    const char *invalid = trimmed_name(name, name_size, &value, &value_size);

    if (invalid[0] != '\0') {
        return invalid;
    }

    if (!mano_script_name_available(store, value, value_size, true, index)) {
        free(value);

        return mano_locale_instance_tr(
            mano_i18n_embedded_key_scriptErrorNameTaken);
    }

    mano_script_document_t *target = mano_store_script_at(store, index);
    const char *old_id = target->id;
    const size_t old_id_size = old_id != NULL ? strlen(old_id) : 0U;

    if (old_id_size == value_size &&
        (old_id_size == 0U || memcmp(old_id, value, old_id_size) == 0) &&
        ((target->name == NULL && value_size == 0U) ||
         (target->name != NULL && strcmp(target->name, value) == 0))) {
        free(value);
        return "";
    }

    const bool moved =
        old_id_size != value_size ||
        (old_id_size != 0U && memcmp(old_id, value, old_id_size) != 0);

    mano_script_document_t original = {0};

    if (mano_script_document_clone(target, &original) != MANO_OK) {
        free(value);
        return mano_locale_instance_tr(mano_i18n_embedded_key_errRenameFailed);
    }

    if (moved && !move_category(store, "scripts", sizeof("scripts") - 1U,
                                old_id, old_id_size, value, value_size)) {
        mano_script_document_destroy(&original);
        free(value);
        return mano_locale_instance_tr(mano_i18n_embedded_key_errRenameFailed);
    }

    const mano_script_list_t empty_scripts = {NULL, 0U, 0U};

    const rename_ops_t ops = {script_rewrite, script_assign, script_save,
                              script_restore};

    const char *result = commit_rename(
        store, target, &original, &empty_scripts, old_id, old_id_size, value,
        value_size, "scripts", sizeof("scripts") - 1U, &ops, false, false);

    mano_script_document_destroy(&original);
    free(value);
    return result;
}
