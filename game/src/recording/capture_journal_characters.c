#include "manotete/game/recording/capture_journal_characters.h"

#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/recording/definition_codec.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_io.h"
#include "manotete/game/recording/recording_text.h"

#define MANO_CAPTURE_CHARACTER_MAX_ATTEMPTS 3U

struct mano_capture_character_writer {
    char *directory;
    mtx_t mutex;
    char **lines;
    size_t count;
    size_t capacity;
    bool in_flight;
    size_t attempts;

    void (*report_failure)(void *context, const char *reason,
                           size_t reason_size);

    void *context;
};

static void character_writer_clear(mano_capture_character_writer_t *writer) {
    for (size_t i = 0U; i < writer->count; ++i) {
        free(writer->lines[i]);
    }

    free(writer->lines);
    writer->lines = NULL;
    writer->count = 0U;
    writer->capacity = 0U;
}

static void
character_writer_report(const mano_capture_character_writer_t *writer,
                        const char *key, size_t key_size) {
    if (writer->report_failure == NULL) {
        return;
    }

    mano_text_result_t text = mano_recording_text_localized(key, key_size);

    if (text.status == MANO_OK) {
        writer->report_failure(writer->context, text.text, strlen(text.text));
        free(text.text);
    }
}

mano_capture_character_writer_t *mano_capture_character_writer_create(
    char *directory,
    void (*report_failure)(void *context, const char *reason,
                           size_t reason_size),
    void *context) {
    if (directory == NULL) {
        return NULL;
    }

    mano_capture_character_writer_t *writer = calloc(1U, sizeof(*writer));

    if (writer == NULL) {
        free(directory);
        return NULL;
    }

    if (mtx_init(&writer->mutex, mtx_plain) != thrd_success) {
        free(directory);
        free(writer);
        return NULL;
    }

    writer->directory = directory;
    writer->report_failure = report_failure;
    writer->context = context;
    return writer;
}

void mano_capture_character_writer_destroy(
    mano_capture_character_writer_t *writer) {
    if (writer == NULL) {
        return;
    }

    (void)mtx_lock(&writer->mutex);
    character_writer_clear(writer);
    (void)mtx_unlock(&writer->mutex);
    mtx_destroy(&writer->mutex);
    free(writer->directory);
    free(writer);
}

bool mano_capture_character_writer_append(
    mano_capture_character_writer_t *writer,
    const mano_recording_character_definition_t *value,
    bool (*submit)(void *context, void (*run)(void *), void *run_context),
    void *submit_context) {
    if (writer == NULL || value == NULL) {
        return false;
    }

    mano_json_t *json = mano_definition_codec_character_to_json(value);

    if (json == NULL) {
        return false;
    }

    mano_text_result_t dumped = mano_json_dump(json);
    mano_json_destroy(json);

    if (dumped.status != MANO_OK) {
        return false;
    }

    size_t size = strlen(dumped.text);
    char *line = malloc(size + 1U);

    if (line == NULL) {
        free(dumped.text);
        return false;
    }

    memcpy(line, dumped.text, size);
    line[size] = '\0';
    free(dumped.text);

    (void)mtx_lock(&writer->mutex);

    if (writer->count == writer->capacity) {
        size_t next = writer->capacity == 0U ? 8U : writer->capacity * 2U;
        char **lines = realloc(writer->lines, next * sizeof(*lines));

        if (lines == NULL) {
            (void)mtx_unlock(&writer->mutex);
            free(line);
            return false;
        }

        writer->lines = lines;
        writer->capacity = next;
    }

    writer->lines[writer->count++] = line;
    bool in_flight = writer->in_flight;

    if (!in_flight) {
        writer->in_flight = true;
    }

    (void)mtx_unlock(&writer->mutex);

    if (in_flight) {
        return true;
    }

    if (submit != NULL &&
        submit(submit_context, mano_capture_character_writer_run, writer)) {
        return true;
    }

    (void)mtx_lock(&writer->mutex);
    character_writer_clear(writer);
    writer->in_flight = false;
    (void)mtx_unlock(&writer->mutex);

    character_writer_report(writer, "packageErrorSave",
                            sizeof("packageErrorSave") - 1U);

    return false;
}

void mano_capture_character_writer_run(void *context) {
    mano_capture_character_writer_t *writer = context;

    for (;;) {
        (void)mtx_lock(&writer->mutex);
        char **batch = writer->lines;
        size_t count = writer->count;
        writer->lines = NULL;
        writer->count = 0U;
        writer->capacity = 0U;

        if (count == 0U) {
            writer->in_flight = false;
            writer->attempts = 0U;
        }

        (void)mtx_unlock(&writer->mutex);

        if (count == 0U) {
            free(batch);
            return;
        }

        // Append the encoded batch in order so a failure leaves the log
        // unchanged.
        size_t written = 0U;
        bool failed = false;
        mano_recording_text_list_t lines = {0};

        for (size_t i = 0U; i < count; ++i) {
            if (mano_recording_text_list_push(&lines, batch[i],
                                              strlen(batch[i])) != MANO_OK) {
                break;
            }
        }

        if (lines.count == count) {
            mano_text_result_t path =
                mano_file_join(writer->directory, strlen(writer->directory),
                               MANO_RECORDING_CHARACTERS_NAME,
                               sizeof(MANO_RECORDING_CHARACTERS_NAME) - 1U);

            if (path.status == MANO_OK) {
                if (mano_recording_io_append_lines(path.text, strlen(path.text),
                                                   &lines)) {
                    written = count;
                } else {
                    failed = true;
                }

                free(path.text);
            } else {
                failed = true;
            }
        } else {
            failed = true;
        }

        mano_recording_text_list_destroy(&lines);

        if (failed) {
            (void)mtx_lock(&writer->mutex);

            bool exhausted =
                ++writer->attempts >= MANO_CAPTURE_CHARACTER_MAX_ATTEMPTS;

            size_t requeued = exhausted ? 0U : count - written;
            size_t total = requeued + writer->count;

            char **combined =
                total > 0U ? calloc(total, sizeof(*combined)) : NULL;

            if (combined != NULL) {
                size_t at = 0U;

                for (size_t i = written; i < count; ++i) {
                    combined[at++] = batch[i];
                    batch[i] = NULL;
                }

                for (size_t i = 0U; i < writer->count; ++i) {
                    combined[at++] = writer->lines[i];
                }

                character_writer_clear(writer);
                writer->lines = combined;
                writer->count = at;
                writer->capacity = total;
            } else {
                character_writer_clear(writer);
            }

            writer->in_flight = false;

            if (exhausted) {
                writer->attempts = 0U;
            }

            (void)mtx_unlock(&writer->mutex);

            for (size_t i = 0U; i < count; ++i) {
                free(batch[i]);
            }

            free(batch);

            character_writer_report(writer, "packageErrorSave",
                                    sizeof("packageErrorSave") - 1U);

            return;
        }

        (void)mtx_lock(&writer->mutex);
        writer->attempts = 0U;
        (void)mtx_unlock(&writer->mutex);

        for (size_t i = 0U; i < count; ++i) {
            free(batch[i]);
        }

        free(batch);
    }
}
