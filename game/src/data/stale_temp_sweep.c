#include "manotete/game/data/stale_temp_sweep.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"

static bool hex_token(const char *text, size_t size) {
    for (size_t index = 0U; index < size; ++index) {
        const char symbol = text[index];

        if (!((symbol >= '0' && symbol <= '9') ||
              (symbol >= 'a' && symbol <= 'f'))) {
            return false;
        }
    }

    return true;
}

static bool contains_text(const char *haystack, size_t haystack_size,
                          const char *needle, size_t needle_size) {
    if (needle_size == 0U || needle_size > haystack_size) {
        return false;
    }

    for (size_t index = 0U; index + needle_size <= haystack_size; ++index) {
        if (memcmp(haystack + index, needle, needle_size) == 0) {
            return true;
        }
    }

    return false;
}

static bool name_matches(const char *name, size_t name_size,
                         const mano_stale_entry_rule_t *rule) {
    if (rule == NULL || name == NULL || name_size == 0U ||
        (name_size == 1U && name[0] == '.') ||
        (name_size == 2U && name[0] == '.' && name[1] == '.') ||
        memchr(name, '/', name_size) != NULL ||
        memchr(name, '\\', name_size) != NULL) {
        return false;
    }

    const size_t prefix_size = rule->prefix_size;
    const size_t suffix_size = rule->suffix_size;

    if (name_size < prefix_size + suffix_size ||
        (prefix_size != 0U && (rule->prefix == NULL ||
                               memcmp(name, rule->prefix, prefix_size) != 0)) ||
        (suffix_size != 0U &&
         (rule->suffix == NULL || memcmp(name + name_size - suffix_size,
                                         rule->suffix, suffix_size) != 0))) {
        return false;
    }

    const size_t head = prefix_size;
    const size_t middle_size = name_size - head - suffix_size;
    const char *middle = name + head;
    const size_t marker_size = rule->marker_size;

    if (rule->head_token_length != 0U &&
        (middle_size < rule->head_token_length ||
         !hex_token(middle, rule->head_token_length))) {
        return false;
    }

    if (rule->token_length == 0U) {
        return marker_size == 0U ||
               contains_text(middle, middle_size, rule->marker, marker_size);
    }

    if (middle_size < rule->token_length) {
        return false;
    }

    const size_t tail = middle_size - rule->token_length;

    if (!hex_token(middle + tail, rule->token_length)) {
        return false;
    }

    // A prefix-only rule names the whole entry: prefix + token and nothing
    // else, so a user's own file that merely starts the same way is untouched.
    if (marker_size == 0U) {
        return middle_size == rule->token_length;
    }

    return contains_text(middle, middle_size, rule->marker, marker_size);
}

static bool removable(const char *path, size_t path_size,
                      const mano_stale_entry_rule_t *rule) {
    mano_file_info_t info = {MANO_FILE_KIND_MISSING, 0U, 0};

    if (mano_file_io_info(path, path_size, &info) != MANO_OK) {
        return false;
    }

    if (rule->directory) {
        return info.kind == MANO_FILE_KIND_DIRECTORY;
    }

    return info.kind == MANO_FILE_KIND_FILE;
}

static bool old_enough(const char *path, size_t path_size,
                       const mano_stale_entry_rule_t *rule) {
    if (rule->min_age_seconds <= 0) {
        return true;
    }

    mano_file_info_t info = {MANO_FILE_KIND_MISSING, 0U, 0};

    if (mano_file_io_info(path, path_size, &info) != MANO_OK ||
        info.modified <= 0) {
        return false;
    }

    const time_t now = time(NULL);

    if (now <= (time_t)info.modified) {
        return false;
    }

    return (int64_t)(now - (time_t)info.modified) >= rule->min_age_seconds;
}

typedef struct sweep_context {
    const mano_stale_entry_rule_t *rule;
    size_t removed;
    const char *directory;
    size_t directory_size;
} sweep_context_t;

static bool sweep_visitor(const char *name, size_t name_size, bool is_directory,
                          void *user) {
    (void)is_directory;
    sweep_context_t *context = user;

    if (!name_matches(name, name_size, context->rule)) {
        return true;
    }

    const mano_text_result_t path = mano_file_join(
        context->directory, context->directory_size, name, name_size);

    if (path.status != MANO_OK) {
        return true;
    }

    const size_t path_size = strlen(path.text);

    if (removable(path.text, path_size, context->rule) &&
        old_enough(path.text, path_size, context->rule)) {
        const mano_status_t status =
            context->rule->directory
                ? mano_file_io_remove_tree_quiet(path.text, path_size)
                : mano_file_io_remove_quiet(path.text, path_size);

        if (status == MANO_OK) {
            context->removed += 1U;
        }
    }

    free(path.text);
    return true;
}

size_t mano_stale_temp_sweep_sweep(const char *directory, size_t directory_size,
                                   const mano_stale_entry_rule_t *rule) {
    if (directory == NULL || directory_size == 0U || rule == NULL) {
        return 0U;
    }

    sweep_context_t context = {rule, 0U, directory, directory_size};

    (void)mano_file_io_entries(directory, directory_size, "", 0U,
                               MANO_FILE_ENTRY_FILTER_ALL, sweep_visitor,
                               &context);

    return context.removed;
}

typedef struct folder_entry {
    char *path;
    size_t size;
} folder_entry_t;

typedef struct folder_list {
    folder_entry_t *items;
    size_t count;
    size_t capacity;
    const char *path;
    size_t path_size;
} folder_list_t;

static bool collect_directory(const char *name, size_t name_size,
                              bool is_directory, void *user) {
    folder_list_t *folders = user;

    if (!is_directory) {
        return true;
    }

    const mano_text_result_t joined =
        mano_file_join(folders->path, folders->path_size, name, name_size);

    if (joined.status != MANO_OK) {
        return true;
    }

    const size_t size = strlen(joined.text);
    mano_file_info_t info = {MANO_FILE_KIND_MISSING, 0U, 0};

    // Only a real directory is entered: a link or junction would carry the
    // sweep outside the library it was told to clean.
    if (mano_file_io_info(joined.text, size, &info) != MANO_OK ||
        info.kind != MANO_FILE_KIND_DIRECTORY) {
        free(joined.text);
        return true;
    }

    folder_entry_t *items =
        realloc(folders->items, (folders->count + 1U) * sizeof(folder_entry_t));

    if (items == NULL) {
        free(joined.text);
        return false;
    }

    folders->items = items;
    folders->items[folders->count].path = joined.text;
    folders->items[folders->count].size = size;
    folders->count += 1U;
    return true;
}

size_t mano_stale_temp_sweep_sweep_tree(const char *directory,
                                        size_t directory_size,
                                        const mano_stale_entry_rule_t *rule,
                                        size_t max_depth) {
    if (directory == NULL || directory_size == 0U || rule == NULL) {
        return 0U;
    }

    size_t removed =
        mano_stale_temp_sweep_sweep(directory, directory_size, rule);

    if (max_depth == 0U) {
        return removed;
    }

    folder_list_t folders = {NULL, 0U, 0U, directory, directory_size};

    (void)mano_file_io_entries(directory, directory_size, "", 0U,
                               MANO_FILE_ENTRY_FILTER_DIRECTORIES,
                               collect_directory, &folders);

    for (size_t index = 0U; index < folders.count; ++index) {
        removed += mano_stale_temp_sweep_sweep_tree(folders.items[index].path,
                                                    folders.items[index].size,
                                                    rule, max_depth - 1U);

        free(folders.items[index].path);
    }

    free(folders.items);
    return removed;
}
