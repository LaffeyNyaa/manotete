#include "manotete/game/ui/error_report.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/failure_queue.h"
#include "manotete/game/core/game.h"

static const char *error_key(size_t *size, const char *key) {
    *size = strlen(key);
    return key;
}

static const char *failure_message_key(mano_file_operation_t operation,
                                       size_t *size) {
    switch (operation) {
    case MANO_FILE_OPERATION_WRITE:
        return error_key(size, "errFileWrite");
    case MANO_FILE_OPERATION_REMOVE:
        return error_key(size, "errFileRemove");
    case MANO_FILE_OPERATION_MAKE_DIR:
        return error_key(size, "errFileMkdir");
    case MANO_FILE_OPERATION_COPY:
        return error_key(size, "errFileCopy");
    }

    return error_key(size, "errFileOperation");
}

const char *
mano_error_report_failure_message_key(mano_file_operation_t operation) {
    size_t size = 0U;
    return failure_message_key(operation, &size);
}

mano_text_result_t mano_error_report_format_path(const char *text,
                                                 size_t text_size,
                                                 const char *path,
                                                 size_t path_size) {
    mano_text_result_t result = {.status = MANO_ERR_ALLOC, .text = NULL};

    if (text == NULL && text_size != 0U) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    if (path == NULL && path_size != 0U) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    const char *placeholder = NULL;

    for (size_t index = 0U; index + 1U < text_size; ++index) {
        if (text[index] == '{' && text[index + 1U] == '}') {
            placeholder = text + index;
            break;
        }
    }

    const size_t prefix =
        placeholder == NULL ? text_size : (size_t)(placeholder - text);

    const size_t total = prefix + path_size +
                         (placeholder == NULL ? 0U : text_size - prefix - 2U);

    char *out = malloc(total + 1U);

    if (out == NULL) {
        return result;
    }

    memcpy(out, text, prefix);
    memcpy(out + prefix, path, path_size);

    if (placeholder != NULL) {
        const size_t tail = text_size - prefix - 2U;
        memcpy(out + prefix + path_size, placeholder + 2U, tail);
    }

    out[total] = '\0';
    result.status = MANO_OK;
    result.text = out;
    return result;
}

void mano_error_report_show(const mano_game_t *game, const char *title,
                            size_t title_size, const char *message,
                            size_t message_size) {
    mano_game_show_error(game, title, title_size, message, message_size);
}

void mano_error_report_pump_file_failures(const mano_game_t *game) {
    const mano_locale_t *locale = mano_locale_instance();
    mano_file_failure_queue_t *queue = mano_file_failure_queue_instance();
    mano_file_failure_record_t record = {0};
    bool taken = false;

    while (mano_file_failure_queue_take(queue, &record, &taken) == MANO_OK &&
           taken) {
        size_t key_size = 0U;
        const char *key = failure_message_key(record.operation, &key_size);
        const char *template_text = mano_locale_tr(locale, key, key_size);

        const size_t template_size =
            template_text == NULL ? 0U : strlen(template_text);

        const char *path = record.path == NULL ? "" : record.path;

        const mano_text_result_t formatted = mano_error_report_format_path(
            template_text, template_size, path, strlen(path));

        size_t title_size = 0U;
        const char *title = error_key(&title_size, "errFileOperation");
        const char *title_text = mano_locale_tr(locale, title, title_size);

        const char *message =
            formatted.status == MANO_OK ? formatted.text : template_text;

        mano_game_show_error(game, title_text,
                             title_text == NULL ? 0U : strlen(title_text),
                             message, message == NULL ? 0U : strlen(message));

        free(formatted.text);
        free(record.path);
        free(record.detail);
        memset(&record, 0, sizeof(record));
    }
}

void mano_screen_host_pump_file_failures(const mano_screen_host_t *host) {
    if (host == NULL) {
        return;
    }

    mano_error_report_pump_file_failures(mano_screen_host_owner(host));
}
