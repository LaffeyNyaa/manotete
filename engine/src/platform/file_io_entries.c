#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/platform/file_api_adapter.h"
#include "manotete/engine/platform/file_io.h"

// Byte-wise glob matching: `*` and `?` never cross a path separator and the
// match is case-sensitive, the rule the previous backend used.
static bool glob_matches(const char *pattern, size_t pattern_size,
                         const char *text, size_t text_size) {
    size_t pattern_at = 0U;
    size_t text_at = 0U;
    size_t star_pattern = 0U;
    size_t star_text = 0U;
    bool has_star = false;

    while (text_at < text_size) {
        if (pattern_at < pattern_size && pattern[pattern_at] == '*') {
            has_star = true;
            star_pattern = pattern_at++;
            star_text = text_at;
            continue;
        }

        if (pattern_at < pattern_size && pattern[pattern_at] != '/' &&
            (pattern[pattern_at] == '?' ||
             pattern[pattern_at] == text[text_at])) {
            ++pattern_at;
            ++text_at;
            continue;
        }

        if (!has_star) {
            return false;
        }

        pattern_at = star_pattern + 1U;
        ++star_text;
        text_at = star_text;
    }

    while (pattern_at < pattern_size && pattern[pattern_at] == '*') {
        ++pattern_at;
    }

    return pattern_at == pattern_size;
}

// One collected entry: the name and the kind the enumeration already probed, so
// the scan never stats an entry twice.
typedef struct entry_item {
    char *name;
    size_t name_size;
    bool is_directory;
} entry_item;

// One scan's entries; sorting the names is what keeps ids in one order on every
// filesystem.
typedef struct entry_list {
    entry_item *items;
    size_t count;
    size_t capacity;
} entry_list;

static bool entry_list_append(entry_list *list, const char *name,
                              size_t name_size, bool is_directory) {
    if (list->count == list->capacity) {
        const size_t capacity =
            list->capacity == 0U ? 16U : list->capacity * 2U;

        entry_item *grown = realloc(list->items, capacity * sizeof(entry_item));

        if (grown == NULL) {
            return false;
        }

        list->items = grown;
        list->capacity = capacity;
    }

    char *copy = malloc(name_size + 1U);

    if (copy == NULL) {
        return false;
    }

    memcpy(copy, name, name_size);
    copy[name_size] = '\0';
    list->items[list->count++] = (entry_item){copy, name_size, is_directory};
    return true;
}

static void entry_list_release(entry_list *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index].name);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static int compare_entries(const void *left, const void *right) {
    const entry_item *left_item = left;
    const entry_item *right_item = right;
    return strcmp(left_item->name, right_item->name);
}

typedef struct collect_state {
    mano_file_entry_filter_t filter;
    entry_list entries;
    bool allocation_failed;
} collect_state;

static bool collect_entry(const char *name, size_t name_size, bool is_directory,
                          void *user) {
    collect_state *state = user;

    const bool wanted =
        state->filter == MANO_FILE_ENTRY_FILTER_ALL ||
        (state->filter == MANO_FILE_ENTRY_FILTER_FILES && !is_directory) ||
        (state->filter == MANO_FILE_ENTRY_FILTER_DIRECTORIES && is_directory);

    if (!wanted) {
        return true;
    }

    if (!entry_list_append(&state->entries, name, name_size, is_directory)) {
        state->allocation_failed = true;
        return false;
    }

    return true;
}

mano_status_t mano_file_io_entries(const char *directory, size_t directory_size,
                                   const char *pattern, size_t pattern_size,
                                   mano_file_entry_filter_t filter,
                                   mano_file_io_entry_visitor_t visitor,
                                   void *user) {
    if (visitor == NULL) {
        return MANO_ERR_INVALID;
    }

    if (directory == NULL && directory_size != 0U) {
        return MANO_ERR_INVALID;
    }

    const char *effective_pattern = pattern_size == 0U ? "*" : pattern;
    const size_t effective_size = pattern_size == 0U ? 1U : pattern_size;

    if (effective_pattern == NULL) {
        return MANO_ERR_INVALID;
    }

    collect_state state = {filter, {NULL, 0U, 0U}, false};

    const mano_status_t status = mano_file_api_enumerate(
        directory, directory_size, collect_entry, &state);

    if (state.allocation_failed) {
        entry_list_release(&state.entries);
        errno = ENOMEM;
        return MANO_ERR_ALLOC;
    }

    // A missing folder reads as empty: a library stays empty until its first
    // entry lands.
    if (status != MANO_OK && status != MANO_ERR_NOT_FOUND) {
        entry_list_release(&state.entries);
        return status;
    }

    if (state.entries.count > 1U) {
        qsort(state.entries.items, state.entries.count, sizeof(entry_item),
              compare_entries);
    }

    bool keep_going = true;

    for (size_t index = 0U; index < state.entries.count && keep_going;
         ++index) {
        const entry_item *item = &state.entries.items[index];

        if (glob_matches(effective_pattern, effective_size, item->name,
                         item->name_size)) {
            keep_going =
                visitor(item->name, item->name_size, item->is_directory, user);
        }
    }

    entry_list_release(&state.entries);
    return MANO_OK;
}
