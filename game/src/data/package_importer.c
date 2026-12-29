#include "manotete/game/data/package_importer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/package.h"
#include "manotete/game/data/package_importer_internal.h"
#include "manotete/game/data/package_shared.h"
#include "manotete/game/data/package_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"

#include "locales_embedded.h"

#define MANO_JSON_FIELD(key) key, sizeof(key) - 1U

static const char *localized(const char *key) {
    const mano_locale_t *locale = mano_locale_instance();
    return locale != NULL ? mano_locale_tr(locale, key, strlen(key)) : NULL;
}

static mano_package_result_t fail(const char *key) {
    return (mano_package_result_t){false, mano_package_io_fail(key)};
}

static bool entity_present(const mano_store_t *data, mano_package_kind_t kind,
                           const char *id) {
    if (data == NULL || id == NULL) {
        return false;
    }

    const char *category =
        kind == MANO_PACKAGE_KIND_MAP ? "maps" : "characters";

    const size_t category_size = strlen(category);
    const size_t id_size = strlen(id);
    char *relative = malloc(category_size + 1U + id_size + 1U);

    if (relative == NULL) {
        return false;
    }

    memcpy(relative, category, category_size);
    relative[category_size] = '/';
    memcpy(relative + category_size + 1U, id, id_size);
    relative[category_size + 1U + id_size] = '\0';

    const mano_text_result_t full =
        mano_store_path(data, relative, strlen(relative));

    free(relative);

    if (full.status == MANO_OK) {
        bool is_directory = false;
        bool exists = false;

        if (mano_file_io_is_directory(full.text, strlen(full.text),
                                      &is_directory) == MANO_OK &&
            is_directory) {
            free(full.text);
            return true;
        }

        if (mano_file_io_exists(full.text, strlen(full.text), &exists) ==
                MANO_OK &&
            exists) {
            free(full.text);
            return true;
        }
    }

    free(full.text);

    if (kind == MANO_PACKAGE_KIND_MAP) {
        const mano_map_list_t *maps = mano_store_maps(data);

        for (size_t index = 0U; maps != NULL && index < maps->count; ++index) {
            if (strcmp(maps->items[index].id, id) == 0) {
                return true;
            }
        }
    } else {
        const mano_character_list_t *characters = mano_store_characters(data);

        for (size_t index = 0U; characters != NULL && index < characters->count;
             ++index) {
            if (strcmp(characters->items[index].id, id) == 0) {
                return true;
            }
        }
    }

    return false;
}

static bool entries_in_plan(const mano_archive_entry_list_t *entries,
                            const mano_package_staging_t *plan) {
    const size_t prefix_size = sizeof(MANO_PACKAGE_ASSET_PREFIX) - 1U;

    for (size_t index = 0U; index < mano_archive_entry_list_count(entries);
         ++index) {
        const mano_archive_entry_t *entry =
            mano_archive_entry_list_at(entries, index);

        if (entry == NULL || entry->name_size == 0U ||
            entry->name[entry->name_size - 1U] == '/' ||
            strcmp(entry->name, MANO_PACKAGE_MANIFEST_NAME) == 0) {
            continue;
        }

        if (entry->name_size <= prefix_size ||
            memcmp(entry->name, MANO_PACKAGE_ASSET_PREFIX, prefix_size) != 0) {
            return false;
        }

        const char *relative = entry->name + prefix_size;
        const size_t relative_size = entry->name_size - prefix_size;
        bool listed = false;

        for (size_t other = 0U; other < plan->count; ++other) {
            if (strlen(plan->items[other].original) == relative_size &&
                memcmp(plan->items[other].original, relative, relative_size) ==
                    0) {
                listed = true;
                break;
            }
        }

        if (!listed) {
            return false;
        }
    }

    return true;
}

static const mano_archive_entry_t *
find_asset_entry(const mano_archive_entry_list_t *entries,
                 const char *relative) {
    const size_t prefix_size = sizeof(MANO_PACKAGE_ASSET_PREFIX) - 1U;
    const size_t relative_size = strlen(relative);
    const size_t wanted_size = prefix_size + relative_size;
    char *wanted = malloc(wanted_size + 1U);

    if (wanted == NULL) {
        return NULL;
    }

    memcpy(wanted, MANO_PACKAGE_ASSET_PREFIX, prefix_size);
    memcpy(wanted + prefix_size, relative, relative_size);
    wanted[wanted_size] = '\0';

    const mano_archive_entry_t *found = NULL;

    for (size_t index = 0U; index < mano_archive_entry_list_count(entries);
         ++index) {
        const mano_archive_entry_t *entry =
            mano_archive_entry_list_at(entries, index);

        if (entry != NULL && strcmp(entry->name, wanted) == 0) {
            found = entry;
            break;
        }
    }

    free(wanted);
    return found;
}

static bool append_payload(mano_package_staging_t *plan, const char *relative,
                           const char *staged,
                           const mano_archive_entry_t *entry) {
    unsigned char *copy = NULL;

    if (entry->data_size != 0U) {
        copy = malloc(entry->data_size);

        if (copy == NULL) {
            return false;
        }

        memcpy(copy, entry->data, entry->data_size);
    }

    char *original = NULL;
    char *staged_copy = NULL;

    if (mano_text_copy(relative, strlen(relative), &original) != MANO_OK ||
        mano_text_copy(staged, strlen(staged), &staged_copy) != MANO_OK ||
        mano_list_reserve((void **)&plan->items, &plan->capacity,
                          plan->count + 1U,
                          sizeof(mano_package_payload_t)) != MANO_OK) {
        free(copy);
        free(original);
        free(staged_copy);
        return false;
    }

    plan->items[plan->count].original = original;
    plan->items[plan->count].staged = staged_copy;
    plan->items[plan->count].data = copy;
    plan->items[plan->count].size = entry->data_size;
    plan->count += 1U;
    return true;
}

static bool stage_asset_plan(const mano_archive_entry_list_t *entries,
                             const mano_json_t *assets_json,
                             mano_package_staging_t *plan,
                             const mano_package_slot_t *target,
                             const char *id) {
    if (assets_json == NULL || assets_json->kind != MANO_JSON_ARRAY) {
        return false;
    }

    const size_t to_size = strlen(plan->to_root);

    for (const mano_json_t *node = assets_json->child; node != NULL;
         node = node->next) {
        if (node->kind != MANO_JSON_STRING || node->text == NULL) {
            return false;
        }

        const char *relative = node->text;
        const size_t relative_size = node->text_size;

        if (!mano_package_io_is_entity_asset(relative, relative_size,
                                             plan->from_root,
                                             plan->from_root_size)) {
            return false;
        }

        bool duplicate = false;

        for (size_t index = 0U; index < plan->count; ++index) {
            if (strlen(plan->items[index].original) == relative_size &&
                memcmp(plan->items[index].original, relative, relative_size) ==
                    0) {
                duplicate = true;
                break;
            }
        }

        if (duplicate) {
            continue;
        }

        const mano_archive_entry_t *asset = find_asset_entry(entries, relative);

        if (asset == NULL) {
            return false;
        }

        const size_t tail_size = relative_size - plan->from_root_size;

        const size_t staged_size =
            target->category_size + 1U + strlen(id) + 1U + tail_size;

        char *staged = malloc(staged_size + 1U);

        if (staged == NULL) {
            return false;
        }

        size_t offset = 0U;
        memcpy(staged + offset, target->category, target->category_size);
        offset += target->category_size;
        staged[offset] = '/';
        offset += 1U;
        memcpy(staged + offset, id, strlen(id));
        offset += strlen(id);
        staged[offset] = '/';
        offset += 1U;
        memcpy(staged + offset, relative + plan->from_root_size, tail_size);
        staged[staged_size] = '\0';

        const bool appended = append_payload(plan, relative, staged, asset);
        free(staged);

        if (!appended) {
            return false;
        }
    }

    const size_t entity_size = to_size + target->entity_file_size;
    char *entity = malloc(entity_size + 1U);

    if (entity == NULL) {
        return false;
    }

    memcpy(entity, plan->to_root, to_size);
    memcpy(entity + to_size, target->entity_file, target->entity_file_size);
    entity[entity_size] = '\0';
    free(plan->entity_relative);
    plan->entity_relative = entity;
    return true;
}

mano_package_result_t mano_package_importer_import_entity(
    const mano_store_t *data, const char *package_path,
    size_t package_path_size, bool overwrite, char **imported_id,
    mano_package_kind_t expected, mano_package_slot_t target) {
    if (data == NULL || package_path == NULL || imported_id == NULL) {
        return fail(mano_i18n_embedded_key_packageErrorFormat);
    }

    *imported_id = NULL;
    mano_archive_entry_list_t *entries = NULL;
    mano_json_t *manifest = NULL;
    mano_package_info_t info = {0};

    char *error = mano_package_io_load_package(package_path, package_path_size,
                                               &entries, &manifest, &info);

    if (error != NULL) {
        return (mano_package_result_t){false, error};
    }

    if (info.kind != expected) {
        mano_json_destroy(manifest);
        mano_archive_entry_list_destroy(entries);
        mano_package_info_destroy(&info);
        return fail(mano_i18n_embedded_key_packageErrorType);
    }

    const size_t category_size = target.category_size;

    const size_t source_size =
        info.source_id != NULL ? strlen(info.source_id) : 0U;

    const size_t id_size = info.id != NULL ? strlen(info.id) : 0U;
    const size_t root_size = category_size + 1U + source_size + 1U;
    const size_t to_root_size = category_size + 1U + id_size + 1U;

    mano_package_staging_t plan = {NULL, 0U, NULL, NULL, NULL, 0U, 0U};
    plan.from_root = malloc(root_size + 1U);
    plan.to_root = malloc(to_root_size + 1U);

    if (plan.from_root == NULL || plan.to_root == NULL) {
        mano_package_import_staging_destroy(&plan);
        mano_json_destroy(manifest);
        mano_archive_entry_list_destroy(entries);
        mano_package_info_destroy(&info);
        return fail(mano_i18n_embedded_key_packageErrorAsset);
    }

    memcpy(plan.from_root, target.category, category_size);
    plan.from_root[category_size] = '/';
    memcpy(plan.from_root + category_size + 1U, info.source_id, source_size);
    plan.from_root[category_size + 1U + source_size] = '/';
    plan.from_root[root_size] = '\0';
    plan.from_root_size = root_size;

    memcpy(plan.to_root, target.category, category_size);
    plan.to_root[category_size] = '/';
    memcpy(plan.to_root + category_size + 1U, info.id, id_size);
    plan.to_root[category_size + 1U + id_size] = '/';
    plan.to_root[to_root_size] = '\0';

    const mano_json_t *assets_json =
        mano_json_get(manifest, MANO_JSON_FIELD("assets"));

    bool ok = stage_asset_plan(entries, assets_json, &plan, &target, info.id);

    if (ok) {
        bool has_entity = false;

        for (size_t index = 0U; index < plan.count; ++index) {
            if (strcmp(plan.items[index].original, plan.entity_relative) == 0) {
                has_entity = true;
                break;
            }
        }

        ok = has_entity && entries_in_plan(entries, &plan);
    }

    const mano_path_prefix_pair_t prefixes = {
        plan.from_root, plan.from_root_size, plan.to_root, to_root_size};

    if (ok) {
        ok = mano_package_import_rewrite_payloads(&plan, expected, prefixes,
                                                  info.id);
    }

    if (ok) {
        const bool name_clash =
            expected == MANO_PACKAGE_KIND_MAP
                ? mano_store_map_name_taken(data, info.id, id_size, info.id,
                                            id_size)
                : mano_store_character_name_taken(data, info.id, id_size,
                                                  info.id, id_size);

        if (name_clash) {
            const char *key =
                expected == MANO_PACKAGE_KIND_MAP
                    ? localized(mano_i18n_embedded_key_errNameDuplicateMap)
                    : localized(
                          mano_i18n_embedded_key_errNameDuplicateCharacter);

            free(error);

            error = mano_package_io_fail_named(
                key, info.name, info.name != NULL ? strlen(info.name) : 0U);

            ok = false;
        } else if (entity_present(data, expected, info.id) && !overwrite) {
            free(error);

            error = mano_package_io_fail(
                mano_i18n_embedded_key_packageErrorConflict);

            ok = false;
        }
    }

    mano_json_destroy(manifest);
    mano_archive_entry_list_destroy(entries);

    if (!ok) {
        mano_package_import_staging_destroy(&plan);
        mano_package_info_destroy(&info);
        return (mano_package_result_t){false, error};
    }

    mano_package_commit_dirs_t dirs = {NULL, NULL, NULL, NULL, NULL};

    ok = mano_package_import_make_commit_dirs(data, &target, info.id, &dirs) &&
         mano_package_import_commit(&dirs, &plan);

    if (dirs.temporary_root != NULL) {
        (void)mano_file_io_remove_tree_quiet(dirs.temporary_root,
                                             strlen(dirs.temporary_root));
    }

    mano_package_import_commit_dirs_destroy(&dirs);

    if (!ok) {
        free(error);
        mano_package_import_staging_destroy(&plan);
        mano_package_info_destroy(&info);
        return fail(mano_i18n_embedded_key_packageErrorImport);
    }

    *imported_id = info.id;
    info.id = NULL;
    info.name = NULL;
    info.source_id = NULL;
    mano_package_info_destroy(&info);
    mano_package_import_staging_destroy(&plan);
    free(error);
    return (mano_package_result_t){true, NULL};
}
