#include "manotete/game/recording/temp_file.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/recording_text.h"

struct mano_temp_file {
    char *file_path;
};

mano_temp_file_t *mano_temp_file_create(const char *path, size_t path_size) {
    mano_temp_file_t *file = malloc(sizeof(*file));

    if (file == NULL) {
        return NULL;
    }

    file->file_path = NULL;

    if (path != NULL && path_size != 0U) {
        mano_text_result_t owned = mano_recording_text_copy(path, path_size);

        if (owned.status != MANO_OK) {
            free(file);
            return NULL;
        }

        file->file_path = owned.text;
    }

    return file;
}

void mano_temp_file_destroy(mano_temp_file_t *file) {
    if (file == NULL) {
        return;
    }

    if (file->file_path != NULL) {
        mano_file_io_remove_quiet(file->file_path, strlen(file->file_path));
        free(file->file_path);
    }

    free(file);
}

mano_status_t mano_temp_file_set(mano_temp_file_t *file, const char *path,
                                 size_t path_size) {
    if (file == NULL || (path == NULL && path_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    mano_text_result_t owned = mano_recording_text_copy(path, path_size);

    if (owned.status != MANO_OK) {
        return owned.status;
    }

    if (file->file_path != NULL) {
        mano_file_io_remove_quiet(file->file_path, strlen(file->file_path));
        free(file->file_path);
    }

    file->file_path = owned.text;
    return MANO_OK;
}

void mano_temp_file_release(mano_temp_file_t *file) {
    if (file != NULL) {
        free(file->file_path);
        file->file_path = NULL;
    }
}

const char *mano_temp_file_path(const mano_temp_file_t *file) {
    return file == NULL || file->file_path == NULL ? "" : file->file_path;
}
