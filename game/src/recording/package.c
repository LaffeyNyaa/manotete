#include "manotete/game/recording/package.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/package_archive.h"
#include "manotete/game/recording/recording_io.h"
#include "manotete/game/recording/recording_text.h"
#include "manotete/game/recording/temp_file.h"

static bool write_archive(const char *output, size_t output_size,
                          const char *directory, size_t directory_size) {
    bool is_dir = false;

    if (mano_file_io_is_directory(directory, directory_size, &is_dir) !=
            MANO_OK ||
        !is_dir) {
        return false;
    }

    mano_archive_entry_list_t *entries = mano_archive_entry_list_create();

    if (entries == NULL) {
        return false;
    }

    bool ok = mano_package_archive_add_directory_entries(
        entries, directory, directory_size, directory, directory_size);

    if (ok) {
        ok = mano_archive_write(output, output_size, entries) == MANO_OK;
    }

    mano_archive_entry_list_destroy(entries);
    return ok;
}

bool mano_package_export_archive(const char *directory, size_t directory_size,
                                 const char *output, size_t output_size,
                                 char **error) {
    free(*error);
    *error = NULL;

    if (directory == NULL || output == NULL || directory_size == 0U ||
        output_size == 0U) {
        return mano_recording_text_fail(error, "packageErrorOpen",
                                        sizeof("packageErrorOpen") - 1U);
    }

    if (mano_file_io_is_content_uri(output, output_size)) {
        mano_text_result_t staged_path = mano_package_archive_temporary_path(
            ".manotete_uri_export_", sizeof(".manotete_uri_export_") - 1U);

        if (staged_path.status != MANO_OK) {
            return mano_recording_text_fail(error, "packageErrorSave",
                                            sizeof("packageErrorSave") - 1U);
        }

        mano_temp_file_t *temporary =
            mano_temp_file_create(staged_path.text, strlen(staged_path.text));

        free(staged_path.text);

        if (temporary == NULL) {
            return mano_recording_text_fail(error, "packageErrorSave",
                                            sizeof("packageErrorSave") - 1U);
        }

        const char *path = mano_temp_file_path(temporary);
        bool ok = write_archive(path, strlen(path), directory, directory_size);

        if (ok) {
            mano_file_path_pair_t pair = {path, strlen(path), output,
                                          output_size};

            ok = mano_file_io_copy(&pair) == MANO_OK;
        }

        mano_temp_file_destroy(temporary);

        if (!ok) {
            return mano_recording_text_fail(error, "packageErrorSave",
                                            sizeof("packageErrorSave") - 1U);
        }

        return true;
    }

    mano_text_result_t parent = mano_file_parent_path(output, output_size);

    if (parent.status == MANO_OK && parent.text[0] != '\0') {
        mano_file_io_make_dir(parent.text, strlen(parent.text));
    }

    free(parent.text);

    mano_text_result_t staged_path = mano_file_temp_path(output, output_size);

    if (staged_path.status != MANO_OK) {
        return mano_recording_text_fail(error, "packageErrorSave",
                                        sizeof("packageErrorSave") - 1U);
    }

    mano_temp_file_t *staged =
        mano_temp_file_create(staged_path.text, strlen(staged_path.text));

    free(staged_path.text);

    if (staged == NULL) {
        return mano_recording_text_fail(error, "packageErrorSave",
                                        sizeof("packageErrorSave") - 1U);
    }

    const char *path = mano_temp_file_path(staged);
    bool ok = write_archive(path, strlen(path), directory, directory_size);

    if (ok) {
        mano_file_path_pair_t pair = {path, strlen(path), output, output_size};
        ok = mano_file_io_rename(&pair) == MANO_OK;
    }

    if (ok) {
        mano_temp_file_release(staged);
    }

    mano_temp_file_destroy(staged);

    if (!ok) {
        return mano_recording_text_fail(error, "packageErrorSave",
                                        sizeof("packageErrorSave") - 1U);
    }

    return true;
}

bool mano_package_import_archive(const char *source, size_t source_size,
                                 const char *root, size_t root_size,
                                 mano_package_entry_result_t *result) {
    if (result == NULL || root == NULL || root_size == 0U) {
        return false;
    }

    free(result->recording);
    free(result->error);
    result->recording = NULL;
    result->error = NULL;

    mano_temp_file_t *temporary = mano_temp_file_create(NULL, 0U);
    mano_archive_entry_list_t *entries = NULL;
    mano_package_extract_result_t extracted = {0};

    bool ok = temporary != NULL &&
              mano_package_archive_read_import_entries(
                  source, source_size, temporary, &entries, result);

    if (ok) {
        ok = mano_package_archive_extract_import(
            root, root_size, result->recording, strlen(result->recording),
            entries, &extracted);

        free(result->recording);
        result->recording = extracted.target;
        extracted.target = NULL;

        if (!ok) {
            free(result->error);
            result->error = extracted.error;
        } else {
            free(extracted.error);
        }
    }

    mano_archive_entry_list_destroy(entries);
    mano_temp_file_destroy(temporary);
    return ok;
}
