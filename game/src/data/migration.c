#include "manotete/game/data/migration.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/migration_renamer.h"
#include "manotete/game/data/migration_transaction.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/store_types.h"
#include "manotete/game/data/text.h"

#include "locales_embedded.h"

typedef struct name_plan {
    char **desired;
    size_t count;
    size_t capacity;
    mano_id_pair_list_t changed;
} name_plan_t;

typedef struct planning_context {
    name_plan_t *plan;
    const char *fallback;
    size_t fallback_size;
} planning_context_t;

static const char *localized(const char *key) {
    const mano_locale_t *locale = mano_locale_instance();
    return locale != NULL ? mano_locale_tr(locale, key, strlen(key)) : NULL;
}

static void plan_destroy(name_plan_t *plan) {
    for (size_t index = 0U; index < plan->count; ++index) {
        free(plan->desired[index]);
    }

    free(plan->desired);

    for (size_t index = 0U; index < plan->changed.count; ++index) {
        mano_id_pair_destroy(&plan->changed.items[index]);
    }

    free(plan->changed.items);
    *plan = (name_plan_t){NULL, 0U, 0U, {NULL, 0U, 0U}};
}

static bool plan_append(name_plan_t *plan, const char *id, const char *desired,
                        size_t desired_size) {
    char *copy = NULL;

    if (mano_text_copy(desired, desired_size, &copy) != MANO_OK ||
        mano_list_reserve((void **)&plan->desired, &plan->capacity,
                          plan->count + 1U, sizeof(char *)) != MANO_OK) {
        free(copy);
        return false;
    }

    plan->desired[plan->count] = copy;
    plan->count += 1U;

    if (id == NULL || strcmp(id, desired) == 0) {
        return true;
    }

    if (mano_list_reserve((void **)&plan->changed.items,
                          &plan->changed.capacity, plan->changed.count + 1U,
                          sizeof(mano_id_pair_t)) != MANO_OK) {
        return false;
    }

    mano_id_pair_t pair = {NULL, NULL};

    if (mano_text_clone(id, &pair.from) != MANO_OK ||
        mano_text_clone(desired, &pair.to) != MANO_OK) {
        mano_id_pair_destroy(&pair);
        return false;
    }

    plan->changed.items[plan->changed.count] = pair;
    plan->changed.count += 1U;
    return true;
}

static bool unique_desired(mano_asset_list_t *taken, const char *raw,
                           size_t raw_size, const char *fallback,
                           size_t fallback_size, char **out) {
    const mano_text_result_t repaired =
        mano_name_repair(raw, raw_size, fallback, fallback_size);

    char *desired = NULL;

    if (repaired.status != MANO_OK) {
        return false;
    }

    const mano_status_t status = mano_migration_renamer_unique_name(
        taken, repaired.text, strlen(repaired.text), &desired);

    free(repaired.text);

    if (status != MANO_OK) {
        free(desired);
        return false;
    }

    *out = desired;
    return true;
}

static bool plan_characters(const mano_character_list_t *items,
                            const char *fallback, size_t fallback_size,
                            name_plan_t *plan) {
    mano_asset_list_t taken = {NULL, 0U, 0U};
    bool ok = true;

    for (size_t index = 0U; index < items->count && ok; ++index) {
        const mano_character_t *item = &items->items[index];

        const char *raw =
            item->name != NULL && item->name[0] != '\0' ? item->name : item->id;

        char *desired = NULL;

        ok = unique_desired(&taken, raw, raw != NULL ? strlen(raw) : 0U,
                            fallback, fallback_size, &desired);

        if (ok) {
            ok = plan_append(plan, item->id, desired, strlen(desired));
            free(desired);
        }
    }

    for (size_t index = 0U; index < taken.count; ++index) {
        free(taken.items[index]);
    }

    free(taken.items);
    return ok;
}

static bool plan_maps(const mano_map_list_t *items, const char *fallback,
                      size_t fallback_size, name_plan_t *plan) {
    mano_asset_list_t taken = {NULL, 0U, 0U};
    bool ok = true;

    for (size_t index = 0U; index < items->count && ok; ++index) {
        const mano_map_t *item = &items->items[index];

        const char *raw =
            item->name != NULL && item->name[0] != '\0' ? item->name : item->id;

        char *desired = NULL;

        ok = unique_desired(&taken, raw, raw != NULL ? strlen(raw) : 0U,
                            fallback, fallback_size, &desired);

        if (ok) {
            ok = plan_append(plan, item->id, desired, strlen(desired));
            free(desired);
        }
    }

    for (size_t index = 0U; index < taken.count; ++index) {
        free(taken.items[index]);
    }

    free(taken.items);
    return ok;
}

static bool plan_scripts(const mano_script_list_t *items, const char *fallback,
                         size_t fallback_size, name_plan_t *plan) {
    mano_asset_list_t taken = {NULL, 0U, 0U};
    bool ok = true;

    for (size_t index = 0U; index < items->count && ok; ++index) {
        const mano_script_document_t *item = &items->items[index];

        const char *raw =
            item->name != NULL && item->name[0] != '\0' ? item->name : item->id;

        char *desired = NULL;

        ok = unique_desired(&taken, raw, raw != NULL ? strlen(raw) : 0U,
                            fallback, fallback_size, &desired);

        if (ok) {
            ok = plan_append(plan, item->id, desired, strlen(desired));
            free(desired);
        }
    }

    for (size_t index = 0U; index < taken.count; ++index) {
        free(taken.items[index]);
    }

    free(taken.items);
    return ok;
}

static bool any_character_dirty(const mano_character_list_t *items,
                                const name_plan_t *plan) {
    for (size_t index = 0U; index < items->count; ++index) {
        const char *desired = plan->desired[index];

        if (mano_migration_renamer_character_name_changed(
                &items->items[index], desired, strlen(desired))) {
            return true;
        }
    }

    return false;
}

static bool any_map_dirty(const mano_map_list_t *items,
                          const name_plan_t *plan) {
    for (size_t index = 0U; index < items->count; ++index) {
        const char *desired = plan->desired[index];

        if (mano_migration_renamer_map_name_changed(&items->items[index],
                                                    desired, strlen(desired))) {
            return true;
        }
    }

    return false;
}

static bool any_script_dirty(const mano_script_list_t *items,
                             const name_plan_t *plan) {
    for (size_t index = 0U; index < items->count; ++index) {
        const char *desired = plan->desired[index];

        if (mano_migration_renamer_script_name_changed(
                &items->items[index], desired, strlen(desired))) {
            return true;
        }
    }

    return false;
}

static bool collect_ids(const char **ids, size_t count,
                        mano_asset_list_t *out) {
    for (size_t index = 0U; index < count; ++index) {
        char *copy = NULL;

        if (mano_text_copy(ids[index],
                           ids[index] != NULL ? strlen(ids[index]) : 0U,
                           &copy) != MANO_OK ||
            mano_list_reserve((void **)&out->items, &out->capacity,
                              out->count + 1U, sizeof(char *)) != MANO_OK) {
            free(copy);
            return false;
        }

        out->items[out->count] = copy;
        out->count += 1U;
    }

    return true;
}

static void asset_list_destroy(mano_asset_list_t *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index]);
    }

    free(list->items);
    *list = (mano_asset_list_t){NULL, 0U, 0U};
}

static bool stage_category(mano_store_t *data,
                           mano_migration_transaction_t *journal,
                           const char *category, size_t category_size,
                           const char **ids, size_t count,
                           const name_plan_t *plan) {
    mano_asset_list_t current = {NULL, 0U, 0U};
    mano_asset_list_t desired = {NULL, 0U, 0U};
    bool ok = collect_ids(ids, count, &current);

    for (size_t index = 0U; ok && index < count; ++index) {
        char *copy = NULL;

        if (mano_text_copy(plan->desired[index], strlen(plan->desired[index]),
                           &copy) != MANO_OK ||
            mano_list_reserve((void **)&desired.items, &desired.capacity,
                              desired.count + 1U, sizeof(char *)) != MANO_OK) {
            free(copy);
            ok = false;
            break;
        }

        desired.items[desired.count] = copy;
        desired.count += 1U;
    }

    if (ok) {
        ok = mano_migration_renamer_stage_folder_moves(
            data, journal, category, category_size, &current, &desired);
    }

    asset_list_destroy(&current);
    asset_list_destroy(&desired);
    return ok;
}

mano_startup_renames_t mano_migration_migrate_store(mano_store_t *data) {
    mano_startup_renames_t empty = {0};

    if (data == NULL) {
        return empty;
    }

    const char *character_fallback =
        localized(mano_i18n_embedded_key_characterNew);

    const char *map_fallback = localized(mano_i18n_embedded_key_mapNew);
    const char *script_fallback = localized(mano_i18n_embedded_key_scriptNew);

    name_plan_t character_plan = {NULL, 0U, 0U, {NULL, 0U, 0U}};
    name_plan_t map_plan = {NULL, 0U, 0U, {NULL, 0U, 0U}};
    name_plan_t script_plan = {NULL, 0U, 0U, {NULL, 0U, 0U}};

    const mano_character_list_t *characters = mano_store_characters(data);
    const mano_map_list_t *maps = mano_store_maps(data);
    const mano_script_list_t *scripts = mano_store_scripts(data);

    if (characters == NULL || maps == NULL || scripts == NULL ||
        !plan_characters(characters, character_fallback,
                         character_fallback != NULL ? strlen(character_fallback)
                                                    : 0U,
                         &character_plan) ||
        !plan_maps(maps, map_fallback,
                   map_fallback != NULL ? strlen(map_fallback) : 0U,
                   &map_plan) ||
        !plan_scripts(scripts, script_fallback,
                      script_fallback != NULL ? strlen(script_fallback) : 0U,
                      &script_plan)) {
        plan_destroy(&character_plan);
        plan_destroy(&map_plan);
        plan_destroy(&script_plan);
        return empty;
    }

    const bool dirty = any_character_dirty(characters, &character_plan) ||
                       any_map_dirty(maps, &map_plan) ||
                       any_script_dirty(scripts, &script_plan);

    if (!dirty) {
        plan_destroy(&character_plan);
        plan_destroy(&map_plan);
        plan_destroy(&script_plan);
        return empty;
    }

    mano_migration_transaction_t *journal = NULL;

    if (mano_migration_transaction_create(data, &journal) != MANO_OK) {
        plan_destroy(&character_plan);
        plan_destroy(&map_plan);
        plan_destroy(&script_plan);
        return empty;
    }

    const char **character_ids = calloc(characters->count, sizeof(char *));
    const char **map_ids = calloc(maps->count, sizeof(char *));
    const char **script_ids = calloc(scripts->count, sizeof(char *));

    for (size_t index = 0U; index < characters->count; ++index) {
        character_ids[index] = characters->items[index].id;
    }

    for (size_t index = 0U; index < maps->count; ++index) {
        map_ids[index] = maps->items[index].id;
    }

    for (size_t index = 0U; index < scripts->count; ++index) {
        script_ids[index] = scripts->items[index].id;
    }

    bool ok = character_ids != NULL && map_ids != NULL && script_ids != NULL;

    if (ok) {
        ok = stage_category(data, journal, "characters",
                            sizeof("characters") - 1U, character_ids,
                            characters->count, &character_plan) &&
             stage_category(data, journal, "maps", sizeof("maps") - 1U, map_ids,
                            maps->count, &map_plan) &&
             stage_category(data, journal, "scripts", sizeof("scripts") - 1U,
                            script_ids, scripts->count, &script_plan);
    }

    free(character_ids);
    free(map_ids);
    free(script_ids);

    if (!ok || !mano_migration_transaction_commit(journal)) {
        mano_migration_transaction_rollback(journal, data);
        mano_migration_transaction_destroy(journal);
        plan_destroy(&character_plan);
        plan_destroy(&map_plan);
        plan_destroy(&script_plan);
        return empty;
    }

    bool saved = true;
    mano_character_list_t *mutable_characters = mano_store_characters_mut(data);
    mano_map_list_t *mutable_maps = mano_store_maps_mut(data);

    for (size_t index = 0U; index < characters->count; ++index) {
        const char *desired = character_plan.desired[index];

        saved = mano_migration_renamer_rename_character(
                    data, &mutable_characters->items[index], desired,
                    strlen(desired)) &&
                saved;
    }

    for (size_t index = 0U; index < maps->count; ++index) {
        const char *desired = map_plan.desired[index];

        saved =
            mano_migration_renamer_rename_map(data, &mutable_maps->items[index],
                                              desired, strlen(desired)) &&
            saved;
    }

    // Reference rewrites run over every script, not only the renamed ones.
    mano_script_list_t *mutable_scripts = mano_store_scripts_mut(data);

    for (size_t index = 0U; index < scripts->count; ++index) {
        const char *desired = script_plan.desired[index];

        saved =
            mano_migration_renamer_rename_script(
                data, &mutable_scripts->items[index], desired, strlen(desired),
                &character_plan.changed, &map_plan.changed) &&
            saved;
    }

    if (!saved) {
        mano_migration_transaction_rollback(journal, data);
        mano_migration_transaction_destroy(journal);
        plan_destroy(&character_plan);
        plan_destroy(&map_plan);
        plan_destroy(&script_plan);
        return empty;
    }

    mano_migration_transaction_destroy(journal);
    plan_destroy(&map_plan);
    plan_destroy(&script_plan);

    mano_startup_renames_t renames = {0};
    renames.characters = character_plan.changed;
    character_plan.changed = (mano_id_pair_list_t){NULL, 0U, 0U};
    plan_destroy(&character_plan);
    return renames;
}
