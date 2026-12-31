#include "manotete/tools/format/outcome.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Report entries are keyed (phase, group, batch, file, seq) and emitted in
// sorted order; a negative batch marks a preflight message that precedes the
// batches.
typedef struct outcome_t {
    long long key_phase;
    long long key_group;
    long long key_batch;
    long long key_file;
    long long key_seq;
    size_t text_index;
    bool failed;
    char *message;
} outcome_t;

struct mano_outcome_list {
    outcome_t *items;
    size_t count;
    size_t capacity;
};

const char *mano_outcome_describe_status(mano_status_t status) {
    switch (status) {
    case MANO_ERROR_NOT_FOUND:
        return "No such file or directory";
    case MANO_ERROR_TOO_LARGE:
        return "file too large";
    case MANO_ERROR_NOT_TEXT:
        return "not text";
    case MANO_ERROR_IO:
        return "I/O error";
    case MANO_ERROR_INVALID_UTF8:
        return "not valid UTF-8 text";
    default:
        return "read failed";
    }
}

mano_outcome_list_t *mano_outcome_list_create(void) {
    return calloc(1U, sizeof(mano_outcome_list_t));
}

static mano_status_t push_outcome(mano_outcome_list_t *list,
                                  outcome_t outcome) {
    if (list->count == list->capacity) {
        size_t grown = list->capacity ? list->capacity * 2U : 64U;
        outcome_t *moved = realloc(list->items, grown * sizeof(outcome_t));

        if (!moved) {
            free(outcome.message);
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        list->items = moved;
        list->capacity = grown;
    }

    list->items[list->count++] = outcome;
    return MANO_OK;
}

mano_status_t mano_outcome_push_failure(mano_outcome_list_t *list,
                                        long long phase, long long group,
                                        long long batch, long long file,
                                        size_t text_index, char *message) {
    outcome_t outcome;
    memset(&outcome, 0, sizeof(outcome));
    outcome.key_phase = phase;
    outcome.key_group = group;
    outcome.key_batch = batch;
    outcome.key_file = file;
    outcome.key_seq = 0;
    outcome.text_index = text_index;
    outcome.failed = true;
    outcome.message = message;
    return push_outcome(list, outcome);
}

mano_status_t mano_outcome_push_final_failure(mano_outcome_list_t *list,
                                              size_t text_index,
                                              const char *message) {
    size_t size = strlen(message) + 2U;
    char *copy = malloc(size);

    if (!copy) {
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    snprintf(copy, size, "%s\n", message);

    return mano_outcome_push_failure(list, 2, 0, 0, (long long)text_index,
                                     text_index, copy);
}

size_t mano_outcome_list_failed_count(const mano_outcome_list_t *list) {
    size_t failed = 0;

    for (size_t index = 0; index < list->count; index++) {
        if (list->items[index].failed) {
            failed++;
        }
    }

    return failed;
}

void mano_outcome_list_destroy(mano_outcome_list_t *list) {
    if (!list) {
        return;
    }

    for (size_t index = 0; index < list->count; index++) {
        free(list->items[index].message);
    }

    free(list->items);
    free(list);
}

char *mano_outcome_strip_copy(const char *text) {
    if (!text) {
        return NULL;
    }

    const char *start = text;

    while (*start == ' ' || *start == '\t' || *start == '\r' ||
           *start == '\n') {
        start++;
    }

    size_t length = strlen(start);

    while (length > 0U &&
           (start[length - 1U] == ' ' || start[length - 1U] == '\t' ||
            start[length - 1U] == '\r' || start[length - 1U] == '\n')) {
        length--;
    }

    if (length == 0U) {
        return NULL;
    }

    char *copy = malloc(length + 1U);

    if (copy) {
        memcpy(copy, start, length);
        copy[length] = '\0';
    }

    return copy;
}

char *mano_outcome_join_lines(const char *head, const char *tail) {
    size_t size = strlen(head) + strlen(tail) + 2U;
    char *joined = malloc(size);

    if (joined) {
        snprintf(joined, size, "%s\n%s", head, tail);
    }

    return joined;
}

static int compare_outcomes(const void *left, const void *right) {
    const outcome_t *first = left;
    const outcome_t *second = right;

    if (first->key_phase != second->key_phase) {
        return first->key_phase < second->key_phase ? -1 : 1;
    }

    if (first->key_group != second->key_group) {
        return first->key_group < second->key_group ? -1 : 1;
    }

    if (first->key_batch != second->key_batch) {
        return first->key_batch < second->key_batch ? -1 : 1;
    }

    if (first->key_file != second->key_file) {
        return first->key_file < second->key_file ? -1 : 1;
    }

    if (first->key_seq != second->key_seq) {
        return first->key_seq < second->key_seq ? -1 : 1;
    }

    return 0;
}

// qsort is not stable on every platform, so the nearly sorted list is insertion
// sorted to keep ties in generation order.
static void sort_outcomes(mano_outcome_list_t *list) {
    for (size_t index = 1; index < list->count; index++) {
        outcome_t value = list->items[index];
        size_t position = index;

        while (position > 0U &&
               compare_outcomes(&list->items[position - 1U], &value) > 0) {
            list->items[position] = list->items[position - 1U];
            position--;
        }

        list->items[position] = value;
    }
}

// The display form of a path: relative to the root, POSIX separators.
static const char *relative_path(const char *root, const char *path) {
    size_t root_size = strlen(root);

    if (strncmp(path, root, root_size) == 0 &&
        (path[root_size] == '\\' || path[root_size] == '/')) {
        return path + root_size + 1U;
    }

    return path;
}

// Indices insertion sorted by path keeps the report in file order.
static void sort_indices(const mano_text_file_t *files, size_t *indices,
                         size_t count) {
    for (size_t index = 1; index < count; index++) {
        size_t value = indices[index];
        size_t position = index;

        while (position > 0U && strcmp(files[indices[position - 1U]].path,
                                       files[value].path) > 0) {
            indices[position] = indices[position - 1U];
            position--;
        }

        indices[position] = value;
    }
}

void mano_outcome_report(const char *root, mano_outcome_list_t *list,
                         const mano_targets_t *targets, const bool *changed,
                         const mano_counts_t *counts) {
    // Concurrent runs produce entries in generation order, so the list is
    // sorted in place first to keep the output deterministic.
    sort_outcomes(list);

    // Failure messages go to stderr in key order, before any listing.
    for (size_t index = 0; index < list->count; index++) {
        const outcome_t *outcome = &list->items[index];

        if (outcome->failed && outcome->message) {
            fprintf(stderr, "%s", outcome->message);
        }
    }

    fflush(stderr);

    const mano_text_file_t *files = targets->text_files;

    size_t *indices =
        malloc((targets->text_count + list->count + 1U) * sizeof(size_t));

    size_t listed_count = 0;
    size_t failed_count = 0;

    if (!indices) {
        return;
    }

    for (size_t index = 0; index < targets->text_count; index++) {
        if (changed[index]) {
            indices[listed_count++] = index;
        }
    }

    sort_indices(files, indices, listed_count);

    for (size_t index = 0; index < listed_count; index++) {
        printf("[formatted] %s\n",
               relative_path(root, files[indices[index]].path));
    }

    for (size_t index = 0; index < list->count; index++) {
        if (list->items[index].failed) {
            indices[failed_count++] = list->items[index].text_index;
        }
    }

    sort_indices(files, indices, failed_count);

    for (size_t index = 0; index < failed_count; index++) {
        if (indices[index] < targets->text_count) {
            printf("[failed]   %s\n",
                   relative_path(root, files[indices[index]].path));
        }
    }

    free(indices);

    if (listed_count + failed_count > 0U) {
        printf("\n");
    }

    printf("skipped  : %zu file(s)\n", counts->skipped);
    printf("formatted: %zu file(s)\n", counts->formatted);
    printf("failed   : %zu file(s)\n", counts->failed);
    printf("unchanged: %zu file(s)\n", counts->unchanged);
    printf("newline  : %zu file(s)\n", counts->newline);
}
