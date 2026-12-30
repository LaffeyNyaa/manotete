#include "manotete/game/core/dialog_host.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/failure_queue.h"
#include "manotete/game/core/settings.h"

struct mano_dialog_host {
    const mano_game_hooks_t *hooks;
    SDL_Mutex *dialog_mutex;
    char *dialog_path;
    char *filter_name;
    char *filter_pattern;
    SDL_DialogFileFilter filter;
    mano_dialog_kind_t dialog_type;
    bool error_open;
};

static const char *failure_message_key(mano_file_operation_t operation) {
    switch (operation) {
    case MANO_FILE_OPERATION_WRITE:
        return "errFileWrite";
    case MANO_FILE_OPERATION_REMOVE:
        return "errFileRemove";
    case MANO_FILE_OPERATION_MAKE_DIR:
        return "errFileMkdir";
    case MANO_FILE_OPERATION_COPY:
        return "errFileCopy";
    }

    return "errFileOperation";
}

static void dialog_callback(void *userdata, const char *const *filelist,
                            int filter) {
    (void)filter;
    mano_dialog_host_t *host = userdata;

    if (host == NULL || host->dialog_mutex == NULL) {
        return;
    }

    const bool failed = filelist == NULL;

    SDL_LockMutex(host->dialog_mutex);

    if (failed || *filelist == NULL || **filelist == '\0') {
        host->dialog_type = MANO_DIALOG_KIND_NONE;
        (void)mano_settings_set_text(&host->dialog_path, NULL, 0U);
    } else {
        (void)mano_settings_set_text(&host->dialog_path, *filelist,
                                     strlen(*filelist));
    }

    SDL_UnlockMutex(host->dialog_mutex);

    // A cancel reports an empty list, so only a NULL list is a real failure
    // and carries the SDL error worth logging.
    if (failed) {
        const char *error = SDL_GetError();

        if (error != NULL && *error != '\0') {
            mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logDialogFailed",
                                  error);
        }
    }
}

static bool set_dialog_filter(mano_dialog_host_t *host, const char *filter_key,
                              size_t filter_key_size, const char *pattern,
                              size_t pattern_size) {
    const char *localized =
        mano_locale_tr(mano_locale_instance(), filter_key, filter_key_size);

    if (localized != NULL) {
        if (mano_settings_set_text(&host->filter_name, localized,
                                   strlen(localized)) != MANO_OK) {
            return false;
        }
    } else if (mano_settings_set_text(&host->filter_name, NULL, 0U) !=
               MANO_OK) {
        return false;
    }

    if (mano_settings_set_text(&host->filter_pattern, pattern, pattern_size) !=
        MANO_OK) {
        return false;
    }

    host->filter.name = host->filter_name;
    host->filter.pattern = host->filter_pattern;
    return true;
}

static void release_dialog(mano_dialog_host_t *host);

static bool prepare_dialog(mano_dialog_host_t *host, mano_dialog_kind_t kind,
                           const char *filter_key, size_t filter_key_size,
                           const char *pattern, size_t pattern_size) {
    SDL_LockMutex(host->dialog_mutex);

    if (host->dialog_type != MANO_DIALOG_KIND_NONE) {
        SDL_UnlockMutex(host->dialog_mutex);
        return false;
    }

    host->dialog_type = kind;
    SDL_UnlockMutex(host->dialog_mutex);

    if (!set_dialog_filter(host, filter_key, filter_key_size, pattern,
                           pattern_size)) {
        release_dialog(host);
        return false;
    }

    return true;
}

static void release_dialog(mano_dialog_host_t *host) {
    SDL_LockMutex(host->dialog_mutex);
    host->dialog_type = MANO_DIALOG_KIND_NONE;
    (void)mano_settings_set_text(&host->dialog_path, NULL, 0U);
    SDL_UnlockMutex(host->dialog_mutex);
}

mano_dialog_host_t *mano_dialog_host_create(const mano_game_hooks_t *hooks) {
    if (hooks == NULL) {
        return NULL;
    }

    mano_dialog_host_t *host = calloc(1U, sizeof(*host));

    if (host == NULL) {
        return NULL;
    }

    host->hooks = hooks;
    host->dialog_type = MANO_DIALOG_KIND_NONE;
    host->dialog_mutex = SDL_CreateMutex();

    if (host->dialog_mutex == NULL) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logUnexpectedError",
                              SDL_GetError());

        free(host);
        return NULL;
    }

    return host;
}

void mano_dialog_host_destroy(mano_dialog_host_t *host) {
    if (host == NULL) {
        return;
    }

    if (host->dialog_mutex != NULL) {
        SDL_DestroyMutex(host->dialog_mutex);
    }

    free(host->dialog_path);
    free(host->filter_name);
    free(host->filter_pattern);
    free(host);
}

void mano_dialog_host_open_dialog(mano_dialog_host_t *host,
                                  mano_dialog_kind_t kind,
                                  const char *filter_key,
                                  size_t filter_key_size, const char *pattern,
                                  size_t pattern_size) {
    if (host == NULL || !prepare_dialog(host, kind, filter_key, filter_key_size,
                                        pattern, pattern_size)) {
        return;
    }

    SDL_ShowOpenFileDialog(dialog_callback, host, NULL, &host->filter, 1, NULL,
                           false);
}

void mano_dialog_host_open_save_dialog(
    mano_dialog_host_t *host, mano_dialog_kind_t kind, const char *filter_key,
    size_t filter_key_size, const char *pattern, size_t pattern_size,
    const char *suggested_name, size_t suggested_name_size) {
    if (host == NULL || !prepare_dialog(host, kind, filter_key, filter_key_size,
                                        pattern, pattern_size)) {
        return;
    }

#ifdef _WIN32
    // SDL treats a bare name as SetFileName only, preserving the last folder.
    char *default_location = NULL;

    if (suggested_name != NULL && suggested_name_size > 0U) {
        default_location = malloc(suggested_name_size + 1U);

        if (default_location != NULL) {
            memcpy(default_location, suggested_name, suggested_name_size);
            default_location[suggested_name_size] = '\0';
        }
    }
#else
    (void)suggested_name;
    (void)suggested_name_size;
    char *default_location = NULL;
#endif

    SDL_ShowSaveFileDialog(dialog_callback, host, NULL, &host->filter, 1,
                           default_location);

    free(default_location);
}

void mano_dialog_host_process_dialog_result(mano_dialog_host_t *host) {
    if (host == NULL) {
        return;
    }

    char *path = NULL;
    mano_dialog_kind_t kind = MANO_DIALOG_KIND_NONE;

    SDL_LockMutex(host->dialog_mutex);

    if (host->dialog_type != MANO_DIALOG_KIND_NONE &&
        host->dialog_path != NULL && *host->dialog_path != '\0') {
        path = host->dialog_path;
        host->dialog_path = NULL;
        kind = host->dialog_type;
        host->dialog_type = MANO_DIALOG_KIND_NONE;
    } else {
        (void)mano_settings_set_text(&host->dialog_path, NULL, 0U);
    }

    SDL_UnlockMutex(host->dialog_mutex);

    if (path != NULL) {
        if (host->hooks->on_dialog_job != NULL) {
            host->hooks->on_dialog_job(host->hooks->user, kind, path,
                                       strlen(path));
        }

        free(path);
    }
}

void mano_dialog_host_show_error(mano_dialog_host_t *host, const char *title,
                                 size_t title_size, const char *message,
                                 size_t message_size) {
    if (host == NULL || host->hooks->on_error == NULL) {
        return;
    }

    host->hooks->on_error(host->hooks->user, title, title_size, message,
                          message_size);
}

void mano_dialog_host_pump_file_failures(mano_dialog_host_t *host) {
    if (host == NULL) {
        return;
    }

    mano_file_failure_queue_t *queue = mano_file_failure_queue_instance();
    mano_file_failure_record_t record = {0};
    bool taken = false;

    while (mano_file_failure_queue_take(queue, &record, &taken) == MANO_OK &&
           taken) {
        const char *key = failure_message_key(record.operation);

        const char *title =
            mano_locale_tr(mano_locale_instance(), "errFileOperation",
                           sizeof("errFileOperation") - 1U);

        const mano_text_result_t body =
            mano_locale_format(mano_locale_instance(), key,
                               record.path != NULL ? record.path : "");

        mano_dialog_host_show_error(
            host, title != NULL ? title : "",
            title != NULL ? strlen(title) : 0U,
            body.status == MANO_OK && body.text != NULL ? body.text : "",
            body.status == MANO_OK && body.text != NULL ? strlen(body.text)
                                                        : 0U);

        free(body.text);
        free(record.path);
        free(record.detail);
    }
}

bool mano_dialog_host_error_open(const mano_dialog_host_t *host) {
    return host != NULL && host->error_open;
}

void mano_dialog_host_set_error_open(mano_dialog_host_t *host, bool value) {
    if (host != NULL) {
        host->error_open = value;
    }
}

SDL_Mutex *mano_dialog_host_mutex(const mano_dialog_host_t *host) {
    return host != NULL ? host->dialog_mutex : NULL;
}

mano_dialog_kind_t
mano_dialog_host_active_kind(const mano_dialog_host_t *host) {
    return host != NULL ? host->dialog_type : MANO_DIALOG_KIND_NONE;
}

void mano_dialog_host_set_active_kind(mano_dialog_host_t *host,
                                      mano_dialog_kind_t kind) {
    if (host != NULL) {
        host->dialog_type = kind;
    }
}

char *mano_dialog_host_path(mano_dialog_host_t *host) {
    return host != NULL ? host->dialog_path : NULL;
}

const char *mano_dialog_host_filter_name(const mano_dialog_host_t *host) {
    return host != NULL ? host->filter_name : NULL;
}

const char *mano_dialog_host_filter_pattern(const mano_dialog_host_t *host) {
    return host != NULL ? host->filter_pattern : NULL;
}

const SDL_DialogFileFilter *
mano_dialog_host_filter(const mano_dialog_host_t *host) {
    return host != NULL ? &host->filter : NULL;
}
