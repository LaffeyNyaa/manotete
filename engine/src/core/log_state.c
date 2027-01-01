#include "manotete/engine/core/log_state.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/format.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/utf8.h"

// 16 MB per file keeps a whole troubleshooting session in a handful of files
// while bounding the folder at 8 x 16 MB = 128 MB, small enough to stay on any
// disk the game ships onto.
static const uint64_t MAX_LOG_FILE_BYTES = UINT64_C(16) * 1024U * 1024U;

// MSVC C mode has no VLA, so the sizes of stack arrays must be macros.
#define MANO_MAX_LOG_FILES 8U

#define MANO_LOG_NAME_CAPACITY 96U

#define MANO_LINE_SCRATCH_CAPACITY 4096U

#define MANO_LOG_HEAD_CAPACITY 64U

static const int MAX_CONSECUTIVE_WRITE_FAILURES = 3;

static const uint64_t FLUSH_INTERVAL_MS = 1000U;

static const char LOG_DIRECTORY_ENV[] = "MANO_LOG_DIR";

static const char LOG_TOKEN_DIGITS[] = "0123456789abcdef";

static const char LOG_UNAVAILABLE_KEY[] = "logFileUnavailable";

#define MANO_LOG_TOKEN_LENGTH 6U

struct mano_log_state {
    SDL_Mutex *mutex;
    FILE *stream;
    char *directory;
    mano_log_localizer_t localizer;
    void *localizer_context;
    uint64_t written_bytes;
    uint64_t last_flush;
    int consecutive_write_failures;
    bool attempted;
    bool open;
    bool closed;
    bool warned;
};

static size_t build_head(mano_log_level_t level,
                         const mano_log_calendar_t *stamp, char *out) {
    const int written =
        snprintf(out, MANO_LOG_HEAD_CAPACITY,
                 "[%04d-%02d-%02d %02d:%02d:%02d.%03d] [%s] ", stamp->year,
                 stamp->month, stamp->day, stamp->hour, stamp->minute,
                 stamp->second, stamp->millisecond, mano_log_level_name(level));

    if (written <= 0) {
        return 0U;
    }

    if ((size_t)written >= MANO_LOG_HEAD_CAPACITY) {
        return MANO_LOG_HEAD_CAPACITY - 1U;
    }

    return (size_t)written;
}

static void warn_open_failure(mano_log_state_t *state);

static void print_console(mano_log_level_t level, const char *head,
                          size_t head_size, const char *body,
                          size_t body_size) {
    FILE *sink = level == MANO_LOG_LEVEL_INFO ? stdout : stderr;

    if (head_size > 0U) {
        (void)fwrite(head, 1U, head_size, sink);
    }

    if (body_size > 0U) {
        (void)fwrite(body, 1U, body_size, sink);
    }

    (void)fputc('\n', sink);
    (void)fflush(sink);
}

static char *copy_string(const char *text) {
    const size_t size = strlen(text);
    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, text, size + 1U);
    return copy;
}

// Produces `directory/name` with the caller owning the result.
static char *join_path(const char *directory, const char *name) {
    const size_t directory_size = strlen(directory);
    const size_t name_size = strlen(name);

    if (directory_size > SIZE_MAX - 2U ||
        name_size > SIZE_MAX - directory_size - 2U) {
        return NULL;
    }

    char *path = malloc(directory_size + name_size + 2U);

    if (path == NULL) {
        return NULL;
    }

    memcpy(path, directory, directory_size);
    path[directory_size] = '/';
    memcpy(path + directory_size + 1U, name, name_size + 1U);
    return path;
}

static void build_log_name(char *out, const mano_log_calendar_t *stamp) {
    char token[MANO_LOG_TOKEN_LENGTH + 1U];

    for (size_t index = 0U; index < MANO_LOG_TOKEN_LENGTH; ++index) {
        token[index] = LOG_TOKEN_DIGITS[SDL_rand(16)];
    }

    token[MANO_LOG_TOKEN_LENGTH] = '\0';

    // The token keeps two windows launched in the same second apart: both would
    // otherwise append to one file and interleave their lines. The timestamp
    // stays the fixed-width prefix, so the newest-first name sort that keeps
    // the most recent files is unaffected.
    (void)snprintf(out, MANO_LOG_NAME_CAPACITY,
                   "%04d%02d%02d-%02d%02d%02d-%03d-%s.log", stamp->year,
                   stamp->month, stamp->day, stamp->hour, stamp->minute,
                   stamp->second, stamp->millisecond, token);
}

static int compare_names_descending(const void *left, const void *right) {
    const char *const *left_name = left;
    const char *const *right_name = right;
    return strcmp(*right_name, *left_name);
}

static void prune_logs(const char *directory, const char *current) {
    int count = 0;
    char **found = SDL_GlobDirectory(directory, "*.log", 0, &count);

    if (found == NULL) {
        return;
    }

    if (count <= 0) {
        SDL_free(found);
        return;
    }

    // A NULL entry carries no file name and cannot be compared, so the list is
    // compacted before sorting.
    size_t total = 0U;

    for (int at = 0; at < count; ++at) {
        if (found[at] != NULL) {
            found[total] = found[at];
            ++total;
        }
    }

    if (total <= MANO_MAX_LOG_FILES) {
        SDL_free(found);
        return;
    }

    qsort(found, total, sizeof(*found), compare_names_descending);

    for (size_t index = MANO_MAX_LOG_FILES; index < total; ++index) {
        const char *name = found[index];

        // The newest file is the one being written, so deleting it would lose
        // the current session's records.
        if (strcmp(name, current) == 0) {
            continue;
        }

        char *path = join_path(directory, name);

        if (path != NULL) {
            (void)remove(path);
            free(path);
        }
    }

    SDL_free(found);
}

// Resolves the log folder once per open; the caller releases the result with
// free.
static char *resolve_directory(void) {
    const char *relocated = SDL_getenv(LOG_DIRECTORY_ENV);

    if (relocated != NULL && relocated[0] != '\0') {
        return copy_string(relocated);
    }

    char *base = SDL_GetPrefPath("", "Manotete");

    if (base == NULL) {
        return NULL;
    }

    const size_t base_size = strlen(base);
    const char suffix[] = "logs";
    char *out = malloc(base_size + sizeof(suffix));

    if (out == NULL) {
        SDL_free(base);
        return NULL;
    }

    // A pref path already ends with a separator, so the subdirectory is joined
    // without adding a second one.
    memcpy(out, base, base_size);
    memcpy(out + base_size, suffix, sizeof(suffix));
    SDL_free(base);
    return out;
}

static FILE *open_append_file(const char *path) {
#if defined(_WIN32)
    FILE *file = NULL;

    if (fopen_s(&file, path, "ab") != 0) {
        return NULL;
    }

    return file;
#else
    return fopen(path, "ab");
#endif
}

static bool open_stream(mano_log_state_t *state) {
    char name[MANO_LOG_NAME_CAPACITY];

    const mano_log_calendar_t stamp = mano_log_now_calendar();

    build_log_name(name, &stamp);

    if (state->directory == NULL) {
        return false;
    }

    char *path = join_path(state->directory, name);

    if (path == NULL) {
        return false;
    }

    state->stream = open_append_file(path);
    free(path);

    if (state->stream == NULL) {
        return false;
    }

    state->written_bytes = 0U;
    state->consecutive_write_failures = 0;
    prune_logs(state->directory, name);
    return true;
}

static bool open_file(mano_log_state_t *state) {
    if (state->closed) {
        return false;
    }

    char *directory = resolve_directory();

    if (directory == NULL || directory[0] == '\0') {
        free(directory);
        return false;
    }

    if (!SDL_CreateDirectory(directory)) {
        free(directory);
        return false;
    }

    free(state->directory);
    state->directory = directory;
    return open_stream(state);
}

static void rotate_file(mano_log_state_t *state) {
    if (state->stream != NULL) {
        (void)fflush(state->stream);
        (void)fclose(state->stream);
        state->stream = NULL;
    }

    if (state->closed) {
        state->open = false;
        return;
    }

    state->open = open_stream(state);
}

static mano_status_t write_bytes(FILE *stream, const char *data, size_t size) {
    if (size == 0U) {
        return MANO_OK;
    }

    return fwrite(data, 1U, size, stream) == size ? MANO_OK : MANO_ERR_IO;
}

static void write_record(mano_log_state_t *state, const char *head,
                         size_t head_size, const char *body, size_t body_size) {
    if (!state->open || state->stream == NULL) {
        return;
    }

    const bool complete =
        write_bytes(state->stream, head, head_size) == MANO_OK &&
        write_bytes(state->stream, body, body_size) == MANO_OK &&
        fputc('\n', state->stream) != EOF;

    if (!complete) {
        ++state->consecutive_write_failures;

        if (state->consecutive_write_failures >=
            MAX_CONSECUTIVE_WRITE_FAILURES) {
            (void)fclose(state->stream);
            state->stream = NULL;
            state->open = false;
            warn_open_failure(state);
        }

        return;
    }

    state->consecutive_write_failures = 0;

    state->written_bytes +=
        (uint64_t)head_size + (uint64_t)body_size + UINT64_C(1);

    if (state->written_bytes >= MAX_LOG_FILE_BYTES) {
        rotate_file(state);
    }
}

static void maybe_flush(mano_log_state_t *state, mano_log_level_t level) {
    if (state->stream == NULL) {
        return;
    }

    const uint64_t now = SDL_GetTicks();
    const bool urgent = level == MANO_LOG_LEVEL_ERROR;

    if (!urgent && now - state->last_flush < FLUSH_INTERVAL_MS) {
        return;
    }

    state->last_flush = now;
    (void)fflush(state->stream);
}

static void warn_open_failure(mano_log_state_t *state) {
    if (state->warned) {
        return;
    }

    const char *error = SDL_GetError();

    if (error == NULL) {
        error = "";
    }

    state->warned = true;

    const char *localized = mano_log_state_localize(
        state, LOG_UNAVAILABLE_KEY, sizeof(LOG_UNAVAILABLE_KEY) - 1U);

    const char *template_text =
        localized != NULL ? localized : LOG_UNAVAILABLE_KEY;

    const mano_text_result_t rendered =
        mano_format_render(template_text, error);

    const char *body = rendered.status == MANO_OK && rendered.text != NULL
                           ? rendered.text
                           : template_text;

    char head[MANO_LOG_HEAD_CAPACITY];

    const mano_log_calendar_t stamp = mano_log_now_calendar();

    const size_t head_size = build_head(MANO_LOG_LEVEL_WARNING, &stamp, head);

    print_console(MANO_LOG_LEVEL_WARNING, head, head_size, body, strlen(body));

    free(rendered.text);
}

static void sdl_log_output(void *userdata, int category,
                           SDL_LogPriority priority, const char *message);

static void sdl_log_output(void *userdata, int category,
                           SDL_LogPriority priority, const char *message) {
    (void)userdata;

    if (message == NULL) {
        return;
    }

    mano_log_level_t level = MANO_LOG_LEVEL_INFO;

    if (priority == SDL_LOG_PRIORITY_WARN) {
        level = MANO_LOG_LEVEL_WARNING;
    } else if (priority == SDL_LOG_PRIORITY_ERROR ||
               priority == SDL_LOG_PRIORITY_CRITICAL) {
        level = MANO_LOG_LEVEL_ERROR;
    }

    const int needed = snprintf(NULL, 0U, "[SDL:%d] %s", category, message);

    if (needed <= 0) {
        return;
    }

    char *tagged = malloc((size_t)needed + 1U);

    if (tagged == NULL) {
        return;
    }

    (void)snprintf(tagged, (size_t)needed + 1U, "[SDL:%d] %s", category,
                   message);

    mano_log_write(level, tagged, (size_t)needed);
    free(tagged);
}

static bool first_line(const char *text, size_t *size, size_t *cursor,
                       const char **piece, size_t *piece_size) {
    while (*size > 0U &&
           (text[*size - 1U] == '\n' || text[*size - 1U] == '\r')) {
        --*size;
    }

    if (*cursor > *size) {
        return false;
    }

    size_t stop = *cursor;

    while (stop < *size && text[stop] != '\n') {
        ++stop;
    }

    size_t length = stop - *cursor;
    const char *data = text + *cursor;

    // A CRLF line ending ends the line rather than becoming a visible control,
    // so it is removed before the sanitizer sees it.
    if (length > 0U && data[length - 1U] == '\r') {
        --length;
    }

    *piece = data;
    *piece_size = length;
    *cursor = stop + 1U;
    return true;
}

static const char *sanitized_body(const char *piece, size_t piece_size,
                                  char *scratch, size_t capacity,
                                  size_t *body_size) {
    size_t written = 0U;

    // Network text reaches the log unfiltered, so terminal and bidirectional
    // controls are removed before a record is written.
    if (mano_utf8_sanitize_display(piece, piece_size, scratch, capacity,
                                   &written) == MANO_OK) {
        *body_size = written;
        return scratch;
    }

    // A line longer than the scratch buffer keeps its raw bytes rather than
    // losing content to the sanitizer's size limit.
    *body_size = piece_size;
    return piece;
}

mano_log_state_t *mano_log_state_create(void) {
    mano_log_state_t *state = calloc(1U, sizeof(*state));

    if (state == NULL) {
        return NULL;
    }

    state->mutex = SDL_CreateMutex();

    if (state->mutex == NULL) {
        free(state);
        return NULL;
    }

    return state;
}

void mano_log_state_destroy(mano_log_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_log_state_close(state);
    free(state->directory);
    SDL_DestroyMutex(state->mutex);
    free(state);
}

mano_log_state_t *mano_log_state_instance(void) {
    static mano_log_state_t *instance = NULL;
    static SDL_SpinLock gate = 0;

    if (instance != NULL) {
        return instance;
    }

    SDL_LockSpinlock(&gate);

    if (instance == NULL) {
        instance = mano_log_state_create();

        if (instance != NULL) {
            // The SDL output callback runs with SDL's own logging mutex held,
            // so it must never call back into SDL; registering it here keeps
            // that setup on the creating thread and outside the callback.
            SDL_SetLogOutputFunction(sdl_log_output, NULL);
        }
    }

    SDL_UnlockSpinlock(&gate);
    return instance;
}

void mano_log_state_set_localizer(mano_log_state_t *state,
                                  mano_log_localizer_t localizer,
                                  void *context) {
    if (state == NULL) {
        return;
    }

    SDL_LockMutex(state->mutex);
    state->localizer = localizer;
    state->localizer_context = context;
    SDL_UnlockMutex(state->mutex);
}

const char *mano_log_state_localize(const mano_log_state_t *state,
                                    const char *key, size_t key_size) {
    if (state == NULL || state->localizer == NULL || key == NULL) {
        return NULL;
    }

    return state->localizer(key, key_size, state->localizer_context);
}

void mano_log_state_write(mano_log_state_t *state, mano_log_level_t level,
                          const char *text, size_t size) {
    if (state == NULL) {
        return;
    }

    SDL_LockMutex(state->mutex);

    const char *source = text == NULL ? "" : text;

    if (text == NULL) {
        size = 0U;
    }

    const mano_log_calendar_t stamp = mano_log_now_calendar();

    char head[MANO_LOG_HEAD_CAPACITY];
    const size_t head_size = build_head(level, &stamp, head);
    char scratch[MANO_LINE_SCRATCH_CAPACITY];

    // The console sees every line before the file is opened, so the very first
    // record is not lost when the file cannot be created.
    size_t visible = size;
    size_t cursor = 0U;
    const char *piece = source;
    size_t piece_size = 0U;

    while (first_line(source, &visible, &cursor, &piece, &piece_size)) {
        size_t body_size = 0U;

        const char *body = sanitized_body(piece, piece_size, scratch,
                                          sizeof(scratch), &body_size);

        print_console(level, head, head_size, body, body_size);

        if (cursor > visible) {
            break;
        }
    }

    if (!state->attempted) {
        state->attempted = true;
        state->open = open_file(state);

        if (!state->open) {
            warn_open_failure(state);
        }
    }

    if (state->open && state->stream != NULL) {
        visible = size;
        cursor = 0U;

        while (first_line(source, &visible, &cursor, &piece, &piece_size)) {
            size_t body_size = 0U;

            const char *body = sanitized_body(piece, piece_size, scratch,
                                              sizeof(scratch), &body_size);

            write_record(state, head, head_size, body, body_size);

            if (cursor > visible) {
                break;
            }
        }

        maybe_flush(state, level);
    }

    SDL_UnlockMutex(state->mutex);
}

void mano_log_state_close(mano_log_state_t *state) {
    if (state == NULL) {
        return;
    }

    SDL_LockMutex(state->mutex);
    state->closed = true;

    if (state->stream != NULL) {
        (void)fflush(state->stream);
        (void)fclose(state->stream);
        state->stream = NULL;
    }

    state->open = false;
    SDL_UnlockMutex(state->mutex);
}
