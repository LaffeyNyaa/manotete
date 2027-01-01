#include "manotete/game/recording/paths.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/activity_identity.h"
#include "manotete/game/recording/recording_text.h"

#define MANO_NS_PER_MS 1000000LL

typedef struct name_list {
    char **items;
    size_t count;
    size_t capacity;
} name_list_t;

static void name_list_destroy(name_list_t *list) {
    for (size_t index = 0; index < list->count; ++index) {
        free(list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static bool name_list_push(name_list_t *list, const char *text, size_t size) {
    if (list->count == list->capacity) {
        size_t next = list->capacity == 0U ? 8U : list->capacity * 2U;
        char **items = realloc(list->items, next * sizeof(char *));

        if (items == NULL) {
            return false;
        }

        list->items = items;
        list->capacity = next;
    }

    mano_text_result_t owned = mano_recording_text_copy(text, size);

    if (owned.status != MANO_OK) {
        return false;
    }

    list->items[list->count++] = owned.text;
    return true;
}

static bool illegal_file_name_character(unsigned char value) {
    if (value < 0x20U || value == 0x7FU) {
        return true;
    }

    switch (value) {
    case '<':
    case '>':
    case ':':
    case '"':
    case '/':
    case '\\':
    case '|':
    case '?':
    case '*':
        return true;
    default:
        return false;
    }
}

static mano_text_result_t sanitize_component(const char *text, size_t size,
                                             const char *fallback,
                                             size_t fallback_size) {
    char *buffer = malloc(size + 1U);

    if (buffer == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    for (size_t index = 0; index < size; ++index) {
        unsigned char value = (unsigned char)text[index];
        buffer[index] = illegal_file_name_character(value) ? '_' : (char)value;
    }

    buffer[size] = '\0';

    size_t offset = 0U;
    size_t length = 0U;

    mano_utf8_trim_ascii(buffer, size, &offset, &length);

    if (length == 0U) {
        free(buffer);
        return mano_recording_text_copy(fallback, fallback_size);
    }

    if (offset != 0U) {
        memmove(buffer, buffer + offset, length);
        buffer[length] = '\0';
    }

    return (mano_text_result_t){MANO_OK, buffer};
}

static bool lock_name_visitor(const char *name, size_t name_size,
                              bool is_directory, void *user) {
    if (is_directory) {
        return true;
    }

    const size_t prefix_size = sizeof(MANO_RECORDING_LOCK_FILE_PREFIX) - 1U;

    if (name_size < prefix_size ||
        memcmp(name, MANO_RECORDING_LOCK_FILE_PREFIX, prefix_size) != 0) {
        return true;
    }

    return name_list_push((name_list_t *)user, name, name_size);
}

static bool lock_names(const char *directory, size_t directory_size,
                       name_list_t *out) {
    return mano_file_io_entries(directory, directory_size, "", 0U,
                                MANO_FILE_ENTRY_FILTER_FILES, lock_name_visitor,
                                out) == MANO_OK;
}

static bool modified_ms(const char *path, size_t path_size, int64_t *out) {
    int64_t seconds = 0;

    if (mano_file_io_modified(path, path_size, &seconds) != MANO_OK) {
        return false;
    }

    *out = seconds * 1000LL;
    return true;
}

bool mano_format_version_supported(int version) {
    return version >= MANO_RECORDING_LEGACY_FORMAT_VERSION &&
           version <= MANO_RECORDING_FORMAT_VERSION;
}

bool mano_hidden_entry(const char *name, size_t name_size) {
    return name != NULL && name_size != 0U && name[0] == '.';
}

int64_t mano_wall_clock_ms(void) {
    SDL_Time ticks = 0;

    if (!SDL_GetCurrentTime(&ticks)) {
        return (int64_t)SDL_GetTicks();
    }

    return (int64_t)(ticks / MANO_NS_PER_MS);
}

mano_text_result_t mano_recordings_root(const char *user_dir,
                                        size_t user_dir_size) {
    return mano_file_join(user_dir, user_dir_size,
                          MANO_RECORDINGS_DIRECTORY_NAME,
                          sizeof(MANO_RECORDINGS_DIRECTORY_NAME) - 1U);
}

mano_text_result_t mano_recording_name(mano_recording_labels_t labels,
                                       int64_t unix_ms) {
    mano_text_result_t room = sanitize_component(labels.room, labels.room_size,
                                                 "room", sizeof("room") - 1U);

    if (room.status != MANO_OK) {
        return room;
    }

    mano_text_result_t map = sanitize_component(labels.map, labels.map_size,
                                                "map", sizeof("map") - 1U);

    if (map.status != MANO_OK) {
        free(room.text);
        return map;
    }

    int64_t millis = unix_ms % 1000LL;
    int64_t seconds = unix_ms / 1000LL;

    if (millis < 0) {
        millis += 1000LL;
        --seconds;
    }

    SDL_DateTime date = {0};
    SDL_Time ticks = (SDL_Time)seconds * (SDL_Time)1000000000LL;

    if (!SDL_TimeToDateTime(ticks, &date, true)) {
        memset(&date, 0, sizeof(date));
    }

    char stamp[64];

    snprintf(stamp, sizeof(stamp), "%04d-%02d-%02d_%02d-%02d-%02d-%03lld",
             date.year, date.month, date.day, date.hour, date.minute,
             date.second, (long long)millis);

    size_t total =
        strlen(room.text) + 1U + strlen(map.text) + 1U + strlen(stamp) + 1U;

    char *name = malloc(total);

    if (name == NULL) {
        free(room.text);
        free(map.text);
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    snprintf(name, total, "%s-%s-%s", room.text, map.text, stamp);
    free(room.text);
    free(map.text);
    return (mano_text_result_t){MANO_OK, name};
}

mano_text_result_t mano_numbered_recording_name(const char *base,
                                                size_t base_size,
                                                uint64_t index) {
    if (index <= 1ULL) {
        return mano_recording_text_copy(base, base_size);
    }

    char suffix[32];

    snprintf(suffix, sizeof(suffix), " (%llu)", (unsigned long long)index);

    size_t total = base_size + strlen(suffix) + 1U;
    char *name = malloc(total);

    if (name == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    if (base_size != 0U) {
        memcpy(name, base, base_size);
    }

    memcpy(name + base_size, suffix, strlen(suffix) + 1U);
    return (mano_text_result_t){MANO_OK, name};
}

mano_text_result_t mano_claim_recording_directory(const char *root,
                                                  size_t root_size,
                                                  const char *base,
                                                  size_t base_size) {
    if (mano_file_io_make_dir(root, root_size) != MANO_OK) {
        return (mano_text_result_t){MANO_OK, NULL};
    }

    for (uint64_t index = 1ULL; index <= MANO_RECORDING_MAX_NAME_CLAIMS;
         ++index) {
        mano_text_result_t candidate =
            mano_numbered_recording_name(base, base_size, index);

        if (candidate.status != MANO_OK) {
            return candidate;
        }

        mano_text_result_t path = mano_file_join(
            root, root_size, candidate.text, strlen(candidate.text));

        if (path.status != MANO_OK) {
            free(candidate.text);
            return path;
        }

        bool created = false;

        mano_status_t status = mano_file_io_make_dir_exclusive(
            path.text, strlen(path.text), &created);

        free(path.text);

        if (status == MANO_OK && created) {
            return candidate;
        }

        free(candidate.text);
    }

    return (mano_text_result_t){MANO_OK, NULL};
}

mano_text_result_t mano_trash_directory(const char *root, size_t root_size) {
    return mano_file_join(root, root_size, MANO_RECORDING_TRASH_DIRECTORY_NAME,
                          sizeof(MANO_RECORDING_TRASH_DIRECTORY_NAME) - 1U);
}

mano_text_result_t mano_entry_name(const char *path, size_t path_size) {
    size_t slash = path_size;

    while (slash > 0U) {
        --slash;

        if (path[slash] == '/' || path[slash] == '\\') {
            return mano_recording_text_copy(path + slash + 1U,
                                            path_size - slash - 1U);
        }
    }

    return mano_recording_text_copy(path, path_size);
}

mano_text_result_t mano_trash_entry_name(mano_trash_label_t label) {
    size_t total = label.name_size + 1U + label.token_size + 1U;
    char *name = malloc(total);

    if (name == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    size_t offset = 0U;

    if (label.name_size != 0U) {
        memcpy(name, label.name, label.name_size);
        offset = label.name_size;
    }

    name[offset++] = '.';

    if (label.token_size != 0U) {
        memcpy(name + offset, label.token, label.token_size);
        offset += label.token_size;
    }

    name[offset] = '\0';
    return (mano_text_result_t){MANO_OK, name};
}

bool mano_trash_recording(mano_trash_request_t request) {
    mano_text_result_t trash =
        mano_trash_directory(request.root, request.root_size);

    if (trash.status != MANO_OK) {
        return false;
    }

    bool created = false;

    if (mano_file_io_make_dir_exclusive(trash.text, strlen(trash.text),
                                        &created) != MANO_OK) {
        bool is_dir = false;

        if (mano_file_io_is_directory(trash.text, strlen(trash.text),
                                      &is_dir) != MANO_OK ||
            !is_dir) {
            free(trash.text);
            return false;
        }
    }

    mano_text_result_t base =
        mano_entry_name(request.directory, request.directory_size);

    mano_text_result_t token = mano_file_random_token(8U);

    if (base.status != MANO_OK || token.status != MANO_OK) {
        free(base.text);
        free(token.text);
        free(trash.text);
        return false;
    }

    size_t base_size = strlen(base.text);
    size_t token_size = strlen(token.text);

    mano_text_result_t entry = mano_trash_entry_name(
        (mano_trash_label_t){base.text, base_size, token.text, token_size});

    free(base.text);
    free(token.text);

    if (entry.status != MANO_OK) {
        free(trash.text);
        return false;
    }

    mano_text_result_t destination = mano_file_join(
        trash.text, strlen(trash.text), entry.text, strlen(entry.text));

    free(entry.text);

    if (destination.status != MANO_OK) {
        free(trash.text);
        return false;
    }

    mano_file_path_pair_t pair = {request.directory, request.directory_size,
                                  destination.text, strlen(destination.text)};

    bool ok = mano_file_io_rename(&pair) == MANO_OK;

    free(destination.text);
    free(trash.text);
    return ok;
}

typedef struct sweep_context {
    const char *trash;
    size_t trash_size;
} sweep_context_t;

static bool sweep_visitor(const char *name, size_t name_size, bool is_directory,
                          void *user) {
    sweep_context_t *context = (sweep_context_t *)user;

    mano_text_result_t path =
        mano_file_join(context->trash, context->trash_size, name, name_size);

    if (path.status != MANO_OK) {
        return true;
    }

    if (is_directory) {
        mano_file_io_remove_tree_quiet(path.text, strlen(path.text));
    } else {
        mano_file_io_remove_quiet(path.text, strlen(path.text));
    }

    free(path.text);
    return true;
}

void mano_sweep_trash(const char *root, size_t root_size) {
    mano_text_result_t trash = mano_trash_directory(root, root_size);

    if (trash.status != MANO_OK) {
        return;
    }

    sweep_context_t context = {trash.text, strlen(trash.text)};

    mano_file_io_entries(trash.text, strlen(trash.text), "", 0U,
                         MANO_FILE_ENTRY_FILTER_ALL, sweep_visitor, &context);

    free(trash.text);
}

const char *mano_activity_owner_token(const size_t *token_size) {
    return mano_activity_identity_token(token_size);
}

mano_activity_claim_t mano_take_activity_claim(const char *directory,
                                               size_t directory_size,
                                               uint64_t now_ticks) {
    size_t token_size = 0U;
    const char *token = mano_activity_owner_token(&token_size);

    size_t prefix_size = sizeof(MANO_RECORDING_LOCK_FILE_PREFIX) - 1U;
    size_t total = prefix_size + token_size + 1U;
    char *name = malloc(total);

    if (name == NULL) {
        return (mano_activity_claim_t){NULL,
                                       now_ticks + MANO_RECORDING_LOCK_BEAT_MS};
    }

    memcpy(name, MANO_RECORDING_LOCK_FILE_PREFIX, prefix_size);

    if (token_size != 0U) {
        memcpy(name + prefix_size, token, token_size);
    }

    name[prefix_size + token_size] = '\0';

    mano_text_result_t path = mano_file_join(directory, directory_size, name,
                                             prefix_size + token_size);

    free(name);

    if (path.status != MANO_OK) {
        return (mano_activity_claim_t){NULL,
                                       now_ticks + MANO_RECORDING_LOCK_BEAT_MS};
    }

    return (mano_activity_claim_t){path.text,
                                   now_ticks + MANO_RECORDING_LOCK_BEAT_MS};
}

void mano_activity_claim_destroy(mano_activity_claim_t *claim) {
    if (claim == NULL) {
        return;
    }

    free(claim->lock_path);
    claim->lock_path = NULL;
}

bool mano_activity_beat_due(mano_activity_claim_t *claim, uint64_t now_ticks) {
    if (claim == NULL || claim->lock_path == NULL ||
        now_ticks < claim->next_beat) {
        return false;
    }

    claim->next_beat = now_ticks + MANO_RECORDING_LOCK_BEAT_MS;
    return true;
}

void mano_write_activity_lock(const mano_activity_claim_t *claim) {
    if (claim == NULL || claim->lock_path == NULL) {
        return;
    }

    char body[64];

    snprintf(body, sizeof(body), "manotete %lld\n",
             (long long)mano_wall_clock_ms());

    mano_file_io_write_text_quiet(claim->lock_path, strlen(claim->lock_path),
                                  body, strlen(body));
}

void mano_drop_activity_lock(const mano_activity_claim_t *claim) {
    if (claim == NULL || claim->lock_path == NULL) {
        return;
    }

    mano_file_io_remove_quiet(claim->lock_path, strlen(claim->lock_path));
}

bool mano_activity_recent(mano_activity_clock_t clock, int64_t written_ms) {
    int64_t age = clock.now_ms - written_ms;

    if (age < 0) {
        return -age <= clock.skew_ms;
    }

    return age < clock.stale_ms;
}

bool mano_recording_locked(const char *directory, size_t directory_size) {
    mano_activity_clock_t clock = {mano_wall_clock_ms(),
                                   MANO_RECORDING_LOCK_STALE_MS,
                                   MANO_RECORDING_LOCK_SKEW_MS};

    name_list_t found = {0};
    name_list_t expired = {0};
    bool active = false;

    if (!lock_names(directory, directory_size, &found)) {
        active = true;
    }

    for (size_t index = 0; index < found.count; ++index) {
        mano_text_result_t path =
            mano_file_join(directory, directory_size, found.items[index],
                           strlen(found.items[index]));

        if (path.status != MANO_OK) {
            active = true;
            continue;
        }

        int64_t stamp = 0;

        if (!modified_ms(path.text, strlen(path.text), &stamp) ||
            mano_activity_recent(clock, stamp)) {
            active = true;
            free(path.text);
            continue;
        }

        if (!name_list_push(&expired, path.text, strlen(path.text))) {
            active = true;
        }

        free(path.text);
    }

    for (size_t index = 0; index < expired.count; ++index) {
        mano_text_result_t path =
            mano_file_join(directory, directory_size, expired.items[index],
                           strlen(expired.items[index]));

        if (path.status == MANO_OK) {
            mano_file_io_remove_quiet(path.text, strlen(path.text));
            free(path.text);
        }
    }

    name_list_destroy(&expired);
    name_list_destroy(&found);
    return active;
}

bool mano_recording_being_written(const char *directory,
                                  size_t directory_size) {
    bool done = false;

    mano_text_result_t done_path =
        mano_file_join(directory, directory_size, MANO_RECORDING_DONE_NAME,
                       sizeof(MANO_RECORDING_DONE_NAME) - 1U);

    if (done_path.status == MANO_OK) {
        mano_file_io_exists(done_path.text, strlen(done_path.text), &done);
        free(done_path.text);
    }

    if (done) {
        return false;
    }

    mano_text_result_t events_path =
        mano_file_join(directory, directory_size, MANO_RECORDING_EVENTS_NAME,
                       sizeof(MANO_RECORDING_EVENTS_NAME) - 1U);

    if (events_path.status != MANO_OK) {
        return false;
    }

    int64_t stamp = 0;
    bool ok = modified_ms(events_path.text, strlen(events_path.text), &stamp);

    free(events_path.text);

    mano_activity_clock_t clock = {mano_wall_clock_ms(),
                                   MANO_RECORDING_LOCK_STALE_MS,
                                   MANO_RECORDING_LOCK_SKEW_MS};

    return ok && mano_activity_recent(clock, stamp);
}
