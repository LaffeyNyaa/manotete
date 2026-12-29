#include "manotete/game/script/room_snapshot.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"
#include "manotete/game/script/snapshot_packer.h"

void mano_room_snapshot_file_destroy(mano_room_snapshot_file_t *file) {
    if (file == NULL) {
        return;
    }

    free(file->rel);
    file->rel = NULL;
    file->required = false;
}

void mano_room_snapshot_file_list_destroy(
    mano_room_snapshot_file_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0; index < list->count; ++index) {
        mano_room_snapshot_file_destroy(&list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

void mano_room_snapshot_result_destroy(mano_room_snapshot_result_t *result) {
    if (result == NULL) {
        return;
    }

    free(result->detail);
    result->detail = NULL;
    result->status = MANO_ROOM_SNAPSHOT_OK;
}

void mano_room_snapshot_source_destroy(mano_room_snapshot_source_t *source) {
    if (source == NULL) {
        return;
    }

    free(source->user_dir);
    source->user_dir = NULL;

    for (size_t index = 0; index < source->characters.count; ++index) {
        mano_character_destroy(&source->characters.items[index]);
    }

    free(source->characters.items);
    source->characters.items = NULL;
    source->characters.count = 0U;
    source->characters.capacity = 0U;

    for (size_t index = 0; index < source->maps.count; ++index) {
        mano_map_destroy(&source->maps.items[index]);
    }

    free(source->maps.items);
    source->maps.items = NULL;
    source->maps.count = 0U;
    source->maps.capacity = 0U;

    for (size_t index = 0; index < source->scripts.count; ++index) {
        mano_script_document_destroy(&source->scripts.items[index]);
    }

    free(source->scripts.items);
    source->scripts.items = NULL;
    source->scripts.count = 0U;
    source->scripts.capacity = 0U;
}

static const mano_map_t *
mano_snapshot_find_bound_map(const mano_map_list_t *maps, const char *id,
                             size_t id_size) {
    if (id == NULL || id_size == 0U) {
        return NULL;
    }

    for (size_t index = 0; index < maps->count; ++index) {
        if (mano_text_equals(maps->items[index].id, id, id_size)) {
            return &maps->items[index];
        }
    }

    return NULL;
}

static const mano_script_document_t *
mano_snapshot_find_script(const mano_script_list_t *scripts, const char *name,
                          size_t name_size) {
    for (size_t index = 0; index < scripts->count; ++index) {
        if (mano_text_equals(scripts->items[index].name, name, name_size)) {
            return &scripts->items[index];
        }
    }

    for (size_t index = 0; index < scripts->count; ++index) {
        if (mano_text_equals(scripts->items[index].id, name, name_size)) {
            return &scripts->items[index];
        }
    }

    return NULL;
}

mano_status_t
mano_room_snapshot_capture_source(const mano_store_t *data,
                                  mano_room_snapshot_source_t *out) {
    if (data == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    out->user_dir = NULL;
    out->characters = (mano_character_list_t){NULL, 0U, 0U};
    out->maps = (mano_map_list_t){NULL, 0U, 0U};
    out->scripts = (mano_script_list_t){NULL, 0U, 0U};

    if (mano_text_clone(mano_store_user_dir(data), &out->user_dir) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    const mano_character_list_t *characters = mano_store_characters(data);
    const mano_map_list_t *maps = mano_store_maps(data);
    const mano_script_list_t *scripts = mano_store_scripts(data);

    if (mano_list_reserve((void **)&out->characters.items,
                          &out->characters.capacity, characters->count,
                          sizeof(mano_character_t)) != MANO_OK ||
        mano_list_reserve((void **)&out->maps.items, &out->maps.capacity,
                          maps->count, sizeof(mano_map_t)) != MANO_OK ||
        mano_list_reserve((void **)&out->scripts.items, &out->scripts.capacity,
                          scripts->count,
                          sizeof(mano_script_document_t)) != MANO_OK) {
        mano_room_snapshot_source_destroy(out);
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0; index < characters->count; ++index) {
        if (mano_character_clone(
                &characters->items[index],
                &out->characters.items[out->characters.count]) != MANO_OK) {
            mano_room_snapshot_source_destroy(out);
            return MANO_ERR_ALLOC;
        }

        ++out->characters.count;
    }

    for (size_t index = 0; index < maps->count; ++index) {
        if (mano_map_clone(&maps->items[index],
                           &out->maps.items[out->maps.count]) != MANO_OK) {
            mano_room_snapshot_source_destroy(out);
            return MANO_ERR_ALLOC;
        }

        ++out->maps.count;
    }

    for (size_t index = 0; index < scripts->count; ++index) {
        if (mano_script_document_clone(
                &scripts->items[index],
                &out->scripts.items[out->scripts.count]) != MANO_OK) {
            mano_room_snapshot_source_destroy(out);
            return MANO_ERR_ALLOC;
        }

        ++out->scripts.count;
    }

    return MANO_OK;
}

mano_status_t mano_room_snapshot_files(const mano_script_document_t *script,
                                       const mano_map_t *bound_map,
                                       const mano_character_t *characters,
                                       size_t character_count,
                                       mano_room_snapshot_file_list_t *out) {
    return mano_snapshot_packer_plan_files(script, bound_map, characters,
                                           character_count, out);
}

mano_room_snapshot_result_t
mano_room_snapshot_build(const mano_room_snapshot_source_t *source,
                         const char *script_name, size_t script_name_size,
                         const char *output_path, size_t output_path_size) {
    if (source == NULL || script_name == NULL || output_path == NULL) {
        return (mano_room_snapshot_result_t){MANO_ROOM_SNAPSHOT_SCRIPT_MISSING,
                                             NULL};
    }

    const mano_script_document_t *found = mano_snapshot_find_script(
        &source->scripts, script_name, script_name_size);

    if (found == NULL) {
        char *detail = NULL;
        (void)mano_text_copy(script_name, script_name_size, &detail);

        return (mano_room_snapshot_result_t){MANO_ROOM_SNAPSHOT_SCRIPT_MISSING,
                                             detail};
    }

    // The script's own snapshot fills the gaps the packer's library leaves: a
    // character the library lost and a bound map it never had travel inside the
    // script, with their files under the script's snapshot folder.
    mano_character_list_t cast = {NULL, 0U, 0U};

    if (mano_list_reserve((void **)&cast.items, &cast.capacity,
                          source->characters.count +
                              found->snapshot.characters.count,
                          sizeof(mano_character_t)) != MANO_OK) {
        return (mano_room_snapshot_result_t){MANO_ROOM_SNAPSHOT_FAILED, NULL};
    }

    for (size_t index = 0; index < source->characters.count; ++index) {
        if (mano_character_clone(&source->characters.items[index],
                                 &cast.items[cast.count]) != MANO_OK) {
            for (size_t prior = 0; prior < cast.count; ++prior) {
                mano_character_destroy(&cast.items[prior]);
            }

            free(cast.items);

            return (mano_room_snapshot_result_t){MANO_ROOM_SNAPSHOT_FAILED,
                                                 NULL};
        }

        ++cast.count;
    }

    for (size_t index = 0; index < found->snapshot.characters.count; ++index) {
        const mano_character_t *captured =
            &found->snapshot.characters.items[index];

        const char *id = captured->id;

        if (mano_snapshot_packer_find_character(cast.items, cast.count, id,
                                                id != NULL ? strlen(id) : 0U) !=
            NULL) {
            continue;
        }

        if (mano_character_clone(captured, &cast.items[cast.count]) ==
            MANO_OK) {
            ++cast.count;
        }
    }

    const char *map_id = found->map_id;

    const mano_map_t *bound_map = mano_snapshot_find_bound_map(
        &source->maps, map_id, map_id != NULL ? strlen(map_id) : 0U);

    if (bound_map == NULL && found->snapshot.has_bound_map) {
        bound_map = &found->snapshot.bound_map;
    }

    mano_snapshot_writer_t writer;
    mano_snapshot_writer_init(&writer);

    (void)mano_snapshot_packer_add_snapshot_documents(&writer, found, bound_map,
                                                      cast.items, cast.count);

    if (!mano_snapshot_packer_failed(&writer)) {
        mano_room_snapshot_file_list_t files = {NULL, 0U, 0U};

        if (mano_room_snapshot_files(found, bound_map, cast.items, cast.count,
                                     &files) == MANO_OK) {
            for (size_t index = 0;
                 index < files.count && !mano_snapshot_packer_failed(&writer);
                 ++index) {
                mano_snapshot_packer_add_snapshot_file(&writer, source,
                                                       &files.items[index]);
            }
        }

        mano_room_snapshot_file_list_destroy(&files);
    }

    mano_room_snapshot_result_t result = {MANO_ROOM_SNAPSHOT_OK, NULL};

    if (mano_snapshot_packer_failed(&writer)) {
        result = writer.result;
        writer.result.status = MANO_ROOM_SNAPSHOT_OK;
        writer.result.detail = NULL;
    } else {
        result = mano_snapshot_packer_write_archive(&writer, output_path,
                                                    output_path_size);
    }

    mano_snapshot_writer_destroy(&writer);

    for (size_t index = 0; index < cast.count; ++index) {
        mano_character_destroy(&cast.items[index]);
    }

    free(cast.items);

    return result;
}
