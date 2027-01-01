#include "manotete/game/script/package_tree.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/text.h"

void mano_string_list_destroy(mano_string_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0; index < list->count; ++index) {
        free(list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static mano_status_t mano_tree_push_path(mano_string_list_t *out,
                                         const char *text, size_t size) {
    if (mano_list_reserve((void **)&out->items, &out->capacity, out->count + 1U,
                          sizeof(char *)) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (size != 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    out->items[out->count++] = copy;

    return MANO_OK;
}

typedef struct mano_tree_walk_context {
    const char *directory;
    size_t directory_size;
    const char *base;
    size_t base_size;
    mano_string_list_t *out;
    mano_status_t status;
} mano_tree_walk_context_t;

static bool mano_tree_entry_visitor(const char *name, size_t name_size,
                                    bool is_directory, void *user) {
    mano_tree_walk_context_t *context = user;

    mano_text_result_t child = mano_file_join(
        context->directory, context->directory_size, name, name_size);

    if (child.status != MANO_OK) {
        context->status = child.status;
        return false;
    }

    char *relative = NULL;
    size_t relative_size = 0U;

    if (context->base_size == 0U) {
        relative = malloc(name_size + 1U);

        if (relative == NULL) {
            free(child.text);
            context->status = MANO_ERR_ALLOC;
            return false;
        }

        if (name_size != 0U) {
            memcpy(relative, name, name_size);
        }

        relative[name_size] = '\0';
        relative_size = name_size;
    } else {
        // `base` is NUL-terminated because it came from a prior relative path.
        const size_t total = context->base_size + 1U + name_size;
        relative = malloc(total + 1U);

        if (relative == NULL) {
            free(child.text);
            context->status = MANO_ERR_ALLOC;
            return false;
        }

        memcpy(relative, context->base, context->base_size);
        relative[context->base_size] = '/';

        if (name_size != 0U) {
            memcpy(relative + context->base_size + 1U, name, name_size);
        }

        relative[total] = '\0';
        relative_size = total;
    }

    if (is_directory) {
        const mano_package_tree_walk_t nested = {
            .directory = child.text,
            .directory_size = strlen(child.text),
            .base = relative,
            .base_size = relative_size,
        };

        context->status =
            mano_package_tree_collect_files(&nested, context->out);
    } else {
        context->status =
            mano_tree_push_path(context->out, relative, relative_size);
    }

    free(relative);
    free(child.text);

    return context->status == MANO_OK;
}

mano_status_t
mano_package_tree_collect_files(const mano_package_tree_walk_t *walk,
                                mano_string_list_t *out) {
    if (walk == NULL || out == NULL ||
        (walk->directory == NULL && walk->directory_size != 0U) ||
        (walk->base == NULL && walk->base_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    mano_tree_walk_context_t context = {
        .directory = walk->directory,
        .directory_size = walk->directory_size,
        .base = walk->base,
        .base_size = walk->base_size,
        .out = out,
        .status = MANO_OK,
    };

    const mano_status_t status = mano_file_io_entries(
        walk->directory, walk->directory_size, "", 0U,
        MANO_FILE_ENTRY_FILTER_ALL, mano_tree_entry_visitor, &context);

    return status == MANO_OK ? context.status : status;
}
