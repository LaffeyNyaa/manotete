#include "manotete/game/recording/playback_source_loader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_text.h"
#include "manotete/game/recording/replay_state.h"

static void source_loader_fail(mano_replay_derive_result_t *result,
                               const char *key, size_t key_size,
                               const char *detail, size_t detail_size) {
    free(result->error);
    free(result->detail);
    result->error = mano_recording_text_localized(key, key_size).text;
    result->detail = NULL;

    if (detail != NULL && detail_size > 0U) {
        result->detail = malloc(detail_size + 1U);

        if (result->detail != NULL) {
            memcpy(result->detail, detail, detail_size);
            result->detail[detail_size] = '\0';
        }
    }
}

bool mano_playback_source_loader_read_manifest(
    const char *directory, size_t directory_size, const mano_manifest_t *loaded,
    mano_replay_derive_result_t *result) {
    char *error = NULL;
    char *manifest_path = NULL;

    if (!mano_manifest_read(directory, directory_size, loaded, &error)) {
        const char *key = "recordingErrorOpen";
        size_t key_size = sizeof("recordingErrorOpen") - 1U;
        int version = 0;

        mano_text_result_t joined = mano_file_join(
            directory, directory_size, MANO_RECORDING_MANIFEST_NAME,
            sizeof(MANO_RECORDING_MANIFEST_NAME) - 1U);

        if (joined.status == MANO_OK) {
            manifest_path = joined.text;
        }

        if (mano_manifest_format_version(directory, directory_size, &version) &&
            !mano_format_version_supported(version)) {
            key = "recordingErrorVersion";
            key_size = sizeof("recordingErrorVersion") - 1U;
        } else if (manifest_path != NULL) {
            bool exists = false;

            (void)mano_file_io_exists(manifest_path, strlen(manifest_path),
                                      &exists);

            if (exists) {
                key = "recordingErrorCorrupt";
                key_size = sizeof("recordingErrorCorrupt") - 1U;
            }
        }

        source_loader_fail(result, key, key_size, error,
                           error != NULL ? strlen(error) : 0U);

        free(error);
        free(manifest_path);
        return false;
    }

    free(manifest_path);

    if (loaded->protocol_version > (int)MANO_RECORDING_PROTOCOL_VERSION) {
        char detail[128];

        int size = snprintf(detail, sizeof(detail),
                            "format_version=%d protocol_version=%d",
                            loaded->format_version, loaded->protocol_version);

        source_loader_fail(result, "recordingErrorVersion",
                           sizeof("recordingErrorVersion") - 1U, detail,
                           size > 0 ? (size_t)size : 0U);

        return false;
    }

    return true;
}

bool mano_playback_source_loader_read_source(
    const char *directory, size_t directory_size, const mano_manifest_t *loaded,
    mano_replay_derive_result_t *result, mano_replay_source_t **out_source) {
    char *error = NULL;
    mano_replay_source_t *source = calloc(1U, sizeof(*source));

    if (source == NULL) {
        return false;
    }

    if (!mano_replay_state_load(source, directory, directory_size, &error)) {
        source_loader_fail(result, "recordingErrorCorrupt",
                           sizeof("recordingErrorCorrupt") - 1U, error,
                           error != NULL ? strlen(error) : 0U);

        mano_replay_source_destroy(source);
        free(error);
        return false;
    }

    free(error);

    if (source->map.scenes.count == 0U) {
        source_loader_fail(result, "recordingErrorCorrupt",
                           sizeof("recordingErrorCorrupt") - 1U,
                           "map has no scene", sizeof("map has no scene") - 1U);

        mano_replay_source_destroy(source);
        return false;
    }

    if (loaded != NULL && loaded->duration_ms > 0U) {
        source->duration_ms = loaded->duration_ms;
    }

    *out_source = source;
    return true;
}
