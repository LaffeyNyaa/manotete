#include "manotete/game/recording/package_json_io.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/recording_text.h"

struct mano_package_json_io {
    char *text;
    size_t text_capacity;
};

mano_package_json_io_t *mano_package_json_io_create(void) {
    return calloc(1U, sizeof(mano_package_json_io_t));
}

void mano_package_json_io_destroy(mano_package_json_io_t *io) {
    if (io == NULL) {
        return;
    }

    free(io->text);
    free(io);
}

bool mano_package_json_io_ensure_directory(mano_package_json_io_t *io,
                                           const char *directory,
                                           size_t directory_size,
                                           char **error) {
    if (directory == NULL || directory_size == 0U ||
        mano_file_io_make_dir(directory, directory_size) != MANO_OK) {
        return mano_recording_text_fail(error, "packageErrorSave",
                                        sizeof("packageErrorSave") - 1U);
    }

    (void)io;
    return true;
}

bool mano_package_json_io_read_json(mano_package_json_io_t *io,
                                    const char *directory,
                                    size_t directory_size, const char *name,
                                    size_t name_size, mano_json_t **out,
                                    char **error) {
    if (io == NULL || out == NULL || directory == NULL || name == NULL) {
        return mano_recording_text_fail(error, "packageErrorOpen",
                                        sizeof("packageErrorOpen") - 1U);
    }

    mano_text_result_t path =
        mano_file_join(directory, directory_size, name, name_size);

    if (path.status != MANO_OK) {
        return mano_recording_text_fail(error, "packageErrorOpen",
                                        sizeof("packageErrorOpen") - 1U);
    }

    bool exists = false;

    bool ok =
        mano_file_io_exists(path.text, strlen(path.text), &exists) == MANO_OK &&
        exists;

    if (ok) {
        mano_text_result_t text =
            mano_file_io_read_text(path.text, strlen(path.text));

        if (text.status != MANO_OK) {
            ok = false;
        } else {
            free(io->text);
            io->text = text.text;
            io->text_capacity = strlen(text.text) + 1U;

            mano_json_t *parsed = NULL;

            if (mano_json_parse(text.text, strlen(text.text), &parsed) !=
                    MANO_OK ||
                parsed->kind != MANO_JSON_OBJECT) {
                mano_json_destroy(parsed);
                ok = false;
            } else {
                mano_json_destroy(*out);
                *out = parsed;
            }
        }
    }

    free(path.text);

    if (!ok) {
        return mano_recording_text_fail(
            error, exists ? "packageErrorFormat" : "packageErrorOpen",
            exists ? sizeof("packageErrorFormat") - 1U
                   : sizeof("packageErrorOpen") - 1U);
    }

    return true;
}

bool mano_package_json_io_write_json(mano_package_json_io_t *io,
                                     const char *directory,
                                     size_t directory_size, const char *name,
                                     size_t name_size, const mano_json_t *root,
                                     char **error) {
    if (!mano_package_json_io_ensure_directory(io, directory, directory_size,
                                               error)) {
        return false;
    }

    mano_text_result_t path =
        mano_file_join(directory, directory_size, name, name_size);

    if (path.status != MANO_OK) {
        return mano_recording_text_fail(error, "packageErrorSave",
                                        sizeof("packageErrorSave") - 1U);
    }

    mano_text_result_t dumped = mano_json_dump(root);

    bool ok = dumped.status == MANO_OK &&
              mano_file_io_write_atomic_text(path.text, strlen(path.text),
                                             dumped.text,
                                             strlen(dumped.text)) == MANO_OK;

    free(dumped.text);
    free(path.text);

    if (!ok) {
        return mano_recording_text_fail(error, "packageErrorSave",
                                        sizeof("packageErrorSave") - 1U);
    }

    return true;
}
