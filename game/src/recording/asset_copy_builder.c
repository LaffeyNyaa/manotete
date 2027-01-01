#include "manotete/game/recording/asset_copy_builder.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/asset_index.h"
#include "manotete/game/recording/recording_text.h"

char *mano_asset_copy_builder_file_name_of(const char *path, size_t path_size) {
    if (path == NULL || path_size == 0U) {
        return NULL;
    }

    size_t slash = path_size;

    for (size_t i = path_size; i > 0U; --i) {
        if (path[i - 1U] == '/' || path[i - 1U] == '\\') {
            slash = i;
            break;
        }
    }

    return mano_recording_text_copy(path + slash, path_size - slash).text;
}

void mano_asset_copy_list_destroy(mano_asset_copy_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t i = 0U; i < list->count; ++i) {
        free(list->items[i].source);
        free(list->items[i].rel);
    }

    free(list->items);
    memset(list, 0, sizeof(*list));
}

bool mano_asset_copy_builder_add_copy(mano_asset_copy_list_t *copies,
                                      const char *source, size_t source_size,
                                      const char *rel, size_t rel_size) {
    if (copies == NULL || source == NULL || rel == NULL || source_size == 0U ||
        rel_size == 0U) {
        return false;
    }

    for (size_t i = 0U; i < copies->count; ++i) {
        if (strlen(copies->items[i].rel) == rel_size &&
            memcmp(copies->items[i].rel, rel, rel_size) == 0) {
            return false;
        }
    }

    if (copies->count == copies->capacity) {
        size_t next = copies->capacity == 0U ? 8U : copies->capacity * 2U;

        mano_asset_copy_t *items =
            realloc(copies->items, next * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        copies->items = items;
        copies->capacity = next;
    }

    mano_text_result_t src = mano_recording_text_copy(source, source_size);
    mano_text_result_t dst = mano_recording_text_copy(rel, rel_size);

    if (src.status != MANO_OK || dst.status != MANO_OK) {
        free(src.text);
        free(dst.text);
        return false;
    }

    copies->items[copies->count].source = src.text;
    copies->items[copies->count].rel = dst.text;
    ++copies->count;
    return true;
}

char *
mano_asset_copy_builder_add_map_asset(const struct mano_asset_index *index,
                                      const char *map_id, size_t map_id_size,
                                      const char *source, size_t source_size,
                                      const mano_asset_copy_list_t *copies) {
    if (source == NULL || source_size == 0U) {
        return NULL;
    }

    const char *rel = mano_asset_index_find(index, source, source_size);

    if (rel != NULL) {
        if (mano_asset_copy_builder_add_copy(copies, source, source_size, rel,
                                             strlen(rel))) {
            return mano_recording_text_copy(rel, strlen(rel)).text;
        }

        return NULL;
    }

    char *name = mano_asset_copy_builder_file_name_of(source, source_size);

    if (name == NULL || name[0] == '\0' || map_id == NULL ||
        map_id_size == 0U) {
        free(name);
        return NULL;
    }

    char *built = malloc(map_id_size + 6U + strlen(name) + 1U);

    if (built == NULL) {
        free(name);
        return NULL;
    }

    memcpy(built, "maps/", 5U);
    memcpy(built + 5U, map_id, map_id_size);
    memcpy(built + 5U + map_id_size, "/", 1U);
    memcpy(built + 6U + map_id_size, name, strlen(name) + 1U);
    free(name);

    if (!mano_asset_copy_builder_add_copy(copies, source, source_size, built,
                                          strlen(built))) {
        free(built);
        return NULL;
    }

    return built;
}

void mano_asset_copy_builder_make_directories(const char *directory,
                                              size_t directory_size) {
    if (directory == NULL || directory_size == 0U) {
        return;
    }

    (void)mano_file_io_make_dir(directory, directory_size);
}

void mano_asset_copy_builder_warn_copy_failed(const char *rel,
                                              size_t rel_size) {
    const char *detail = SDL_GetError();
    char *name = mano_recording_text_copy(rel, rel_size).text;

    mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logFileCopyFailed",
                          name != NULL ? name : "",
                          detail != NULL ? detail : "");

    free(name);
}
