#include "manotete/game/recording/recording_mutation.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/package.h"
#include "manotete/game/recording/package_archive.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_text.h"

static bool valid_directory_name(const char *name, size_t size) {
    if (size == 0U || (size == 1U && name[0] == '.') ||
        (size == 2U && name[0] == '.' && name[1] == '.')) {
        return false;
    }

    for (size_t index = 0; index < size; ++index) {
        if (name[index] == '/' || name[index] == '\\') {
            return false;
        }
    }

    return true;
}

bool mano_recording_mutation_fail_job(mano_mutation_job_t *job,
                                      const char *detail, size_t detail_size,
                                      const char *fallback_key,
                                      size_t fallback_key_size) {
    if (job == NULL) {
        return false;
    }

    free(job->error);
    job->error = NULL;

    if (detail != NULL && detail_size != 0U) {
        job->error = malloc(detail_size + 1U);

        if (job->error != NULL) {
            memcpy(job->error, detail, detail_size);
            job->error[detail_size] = '\0';
            return false;
        }
    }

    mano_text_result_t message =
        mano_recording_text_localized(fallback_key, fallback_key_size);

    if (message.status == MANO_OK) {
        job->error = message.text;
    }

    return false;
}

bool mano_recording_mutation_fail_key(const mano_mutation_job_t *job,
                                      const char *text_key,
                                      size_t text_key_size) {
    return mano_recording_mutation_fail_job(job, NULL, 0U, text_key,
                                            text_key_size);
}

typedef struct name_check_context {
    const char *root;
    size_t root_size;
    const char *name;
    const char *own_directory;
    bool taken;
} name_check_context_t;

static bool name_check_visitor(const char *candidate, size_t candidate_size,
                               bool is_directory, void *user) {
    name_check_context_t *context = (name_check_context_t *)user;

    if (!is_directory) {
        return true;
    }

    char *candidate_text = malloc(candidate_size + 1U);

    if (candidate_text == NULL) {
        return false;
    }

    memcpy(candidate_text, candidate, candidate_size);
    candidate_text[candidate_size] = '\0';

    mano_text_result_t path = mano_file_join(context->root, context->root_size,
                                             candidate_text, candidate_size);

    bool same = path.status == MANO_OK &&
                strcmp(path.text, context->own_directory) != 0 &&
                SDL_strcasecmp(candidate_text, context->name) == 0;

    free(path.text);
    free(candidate_text);

    if (same) {
        context->taken = true;
        return false;
    }

    return true;
}

static bool name_taken(const char *root, size_t root_size, const char *name,
                       size_t name_size, const char *own_directory) {
    (void)name_size;

    name_check_context_t context = {root, root_size, name, own_directory,
                                    false};

    mano_file_io_entries(root, root_size, "", 0U, MANO_FILE_ENTRY_FILTER_ALL,
                         name_check_visitor, &context);

    return context.taken;
}

bool mano_recording_mutation_discard(const char *root, size_t root_size,
                                     const char *directory,
                                     size_t directory_size) {
    bool trashed = mano_trash_recording(
        (mano_trash_request_t){root, root_size, directory, directory_size});

    if (!trashed &&
        mano_file_io_remove_tree_quiet(directory, directory_size) != MANO_OK) {
        return false;
    }

    mano_sweep_trash(root, root_size);
    return true;
}

bool mano_recording_mutation_rename(const char *root, size_t root_size,
                                    const mano_mutation_job_t *job) {
    if (job == NULL || job->target == NULL) {
        return false;
    }

    size_t offset = 0U;
    size_t length = 0U;

    mano_utf8_trim_ascii(job->target, strlen(job->target), &offset, &length);
    char *name = malloc(length + 1U);

    if (name == NULL) {
        return mano_recording_mutation_fail_key(job, "errNameEmpty",
                                                sizeof("errNameEmpty") - 1U);
    }

    memcpy(name, job->target + offset, length);
    name[length] = '\0';

    if (length == 0U) {
        free(name);

        return mano_recording_mutation_fail_key(job, "errNameEmpty",
                                                sizeof("errNameEmpty") - 1U);
    }

    if (!valid_directory_name(name, length)) {
        free(name);

        return mano_recording_mutation_fail_key(
            job, "packageErrorFormat", sizeof("packageErrorFormat") - 1U);
    }

    mano_manifest_t meta;
    mano_manifest_init(&meta);
    char *error = NULL;

    bool ok = mano_manifest_read(job->directory, strlen(job->directory), &meta,
                                 &error);

    if (!ok) {
        free(error);
        free(name);

        return mano_recording_mutation_fail_job(
            job, NULL, 0U, "recordingErrorOpen",
            sizeof("recordingErrorOpen") - 1U);
    }

    if (name_taken(root, root_size, name, length, job->directory)) {
        free(name);
        mano_manifest_destroy(&meta);

        return mano_recording_mutation_fail_key(
            job, "packageErrorConflict", sizeof("packageErrorConflict") - 1U);
    }

    if (strcmp(name, job->name) == 0) {
        free(meta.name);
        meta.name = NULL;
        mano_text_result_t copy = mano_recording_text_copy(name, length);

        if (copy.status == MANO_OK) {
            meta.name = copy.text;

            ok = mano_manifest_write(job->directory, strlen(job->directory),
                                     &meta, &error);
        } else {
            ok = false;
        }

        free(error);
        free(name);
        mano_manifest_destroy(&meta);

        if (!ok) {
            return mano_recording_mutation_fail_key(
                job, "packageErrorSave", sizeof("packageErrorSave") - 1U);
        }

        return true;
    }

    mano_text_result_t target = mano_file_join(root, root_size, name, length);

    if (target.status != MANO_OK) {
        free(name);
        mano_manifest_destroy(&meta);

        return mano_recording_mutation_fail_key(
            job, "packageErrorSave", sizeof("packageErrorSave") - 1U);
    }

    bool case_only = SDL_strcasecmp(name, job->name) == 0;
    char *staged = NULL;

    if (case_only) {
        mano_text_result_t temp =
            mano_file_temp_path(target.text, strlen(target.text));

        if (temp.status == MANO_OK) {
            staged = temp.text;
        }
    } else {
        staged = target.text;
        target.text = NULL;
    }

    if (staged == NULL) {
        free(name);
        free(target.text);
        mano_manifest_destroy(&meta);

        return mano_recording_mutation_fail_key(
            job, "packageErrorSave", sizeof("packageErrorSave") - 1U);
    }

    mano_file_path_pair_t first = {job->directory, strlen(job->directory),
                                   staged, strlen(staged)};

    ok = mano_file_io_rename(&first) == MANO_OK;

    if (ok && case_only) {
        mano_file_path_pair_t second = {staged, strlen(staged), target.text,
                                        strlen(target.text)};

        ok = mano_file_io_rename(&second) == MANO_OK;

        if (!ok) {
            mano_file_path_pair_t rollback = {
                staged, strlen(staged), job->directory, strlen(job->directory)};

            mano_file_io_rename(&rollback);
        }
    }

    if (ok) {
        free(meta.name);
        meta.name = NULL;
        mano_text_result_t copy = mano_recording_text_copy(name, length);

        if (copy.status == MANO_OK) {
            meta.name = copy.text;

            ok = mano_manifest_write(target.text, strlen(target.text), &meta,
                                     &error);
        } else {
            ok = false;
        }

        if (!ok) {
            if (case_only) {
                mano_file_path_pair_t back = {target.text, strlen(target.text),
                                              staged, strlen(staged)};

                mano_file_io_rename(&back);

                mano_file_path_pair_t home = {staged, strlen(staged),
                                              job->directory,
                                              strlen(job->directory)};

                mano_file_io_rename(&home);
            } else {
                mano_file_path_pair_t home = {target.text, strlen(target.text),
                                              job->directory,
                                              strlen(job->directory)};

                mano_file_io_rename(&home);
            }
        }
    }

    free(error);
    free(name);
    free(staged);
    free(target.text);
    mano_manifest_destroy(&meta);

    if (!ok) {
        return mano_recording_mutation_fail_key(
            job, "packageErrorSave", sizeof("packageErrorSave") - 1U);
    }

    return true;
}

bool mano_recording_mutation_import(const char *root, size_t root_size,
                                    const mano_mutation_job_t *job) {
    if (job == NULL) {
        return false;
    }

    mano_package_entry_result_t outcome = {0};

    bool ok = mano_package_import_archive(job->target, strlen(job->target),
                                          root, root_size, &outcome);

    if (!ok) {
        bool failed = mano_recording_mutation_fail_job(
            job, outcome.error,
            outcome.error == NULL ? 0U : strlen(outcome.error),
            "packageErrorImport", sizeof("packageErrorImport") - 1U);

        mano_package_entry_result_destroy(&outcome);
        return failed;
    }

    mano_prune_recordings(
        root, root_size, outcome.recording,
        outcome.recording == NULL ? 0U : strlen(outcome.recording));

    mano_package_entry_result_destroy(&outcome);
    return true;
}
