#include "manotete/game/recording/manifest.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/recording/package_json_io.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_io.h"
#include "manotete/game/recording/recording_text.h"

typedef struct field_text {
    const char *key;
    size_t key_size;
    char **out;
} field_text_t;

void mano_manifest_init(mano_manifest_t *manifest) {
    memset(manifest, 0, sizeof(*manifest));
}

void mano_manifest_destroy(mano_manifest_t *manifest) {
    if (manifest == NULL) {
        return;
    }

    free(manifest->name);
    free(manifest->room_name);
    free(manifest->map_id);
    free(manifest->map_name);
    free(manifest->thumbnail);
    memset(manifest, 0, sizeof(*manifest));
}

mano_status_t mano_manifest_clone(mano_manifest_t *manifest,
                                  const mano_manifest_t *source) {
    if (manifest == NULL || source == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_manifest_t copy;
    mano_manifest_init(&copy);

    copy.format_version = source->format_version;
    copy.protocol_version = source->protocol_version;
    copy.start_ms = source->start_ms;
    copy.end_ms = source->end_ms;
    copy.duration_ms = source->duration_ms;
    copy.voice_synthesis = source->voice_synthesis;
    copy.recovered = source->recovered;

    const char *texts[5] = {source->name, source->room_name, source->map_id,
                            source->map_name, source->thumbnail};

    char **targets[5] = {&copy.name, &copy.room_name, &copy.map_id,
                         &copy.map_name, &copy.thumbnail};

    for (size_t index = 0; index < 5U; ++index) {
        if (texts[index] != NULL) {
            mano_text_result_t owned =
                mano_recording_text_copy(texts[index], strlen(texts[index]));

            if (owned.status != MANO_OK) {
                mano_manifest_destroy(&copy);
                return owned.status;
            }

            *targets[index] = owned.text;
        }
    }

    mano_manifest_destroy(manifest);
    *manifest = copy;
    return MANO_OK;
}

static bool read_required_texts(const mano_json_t *root,
                                mano_manifest_t *result) {
    const field_text_t fields[] = {
        {"name", sizeof("name") - 1U, &result->name},
        {"room_name", sizeof("room_name") - 1U, &result->room_name},
        {"map_id", sizeof("map_id") - 1U, &result->map_id},
        {"map_name", sizeof("map_name") - 1U, &result->map_name},
        {"thumbnail", sizeof("thumbnail") - 1U, &result->thumbnail},
    };

    for (size_t index = 0; index < sizeof(fields) / sizeof(fields[0]);
         ++index) {
        const mano_json_t *value =
            mano_json_get(root, fields[index].key, fields[index].key_size);

        if (value == NULL || value->kind != MANO_JSON_STRING ||
            mano_json_fields_text_or(root, fields[index].key,
                                     fields[index].key_size,
                                     fields[index].out) != MANO_OK) {
            return false;
        }
    }

    return true;
}

bool mano_manifest_read(const char *directory, size_t directory_size,
                        mano_manifest_t *out, char **error) {
    if (out == NULL) {
        return false;
    }

    mano_manifest_destroy(out);
    mano_manifest_init(out);

    mano_package_json_io_t *io = mano_package_json_io_create();
    mano_json_t *root = NULL;

    bool ok = io != NULL &&
              mano_package_json_io_read_json(
                  io, directory, directory_size, MANO_RECORDING_MANIFEST_NAME,
                  sizeof(MANO_RECORDING_MANIFEST_NAME) - 1U, &root, error);

    if (ok) {
        int64_t version = 0;
        int64_t protocol_version = 0;
        int64_t start_ms = 0;
        int64_t end_ms = 0;
        int64_t duration_ms = 0;

        ok = mano_json_fields_required_integer(root, "format_version",
                                               sizeof("format_version") - 1U,
                                               &version) &&
             mano_format_version_supported((int)version) &&
             mano_json_fields_required_integer(root, "protocol_version",
                                               sizeof("protocol_version") - 1U,
                                               &protocol_version) &&
             read_required_texts(root, out) &&
             mano_json_fields_required_integer(
                 root, "start_ms", sizeof("start_ms") - 1U, &start_ms) &&
             mano_json_fields_required_integer(
                 root, "end_ms", sizeof("end_ms") - 1U, &end_ms) &&
             mano_json_fields_required_integer(root, "duration_ms",
                                               sizeof("duration_ms") - 1U,
                                               &duration_ms) &&
             duration_ms >= 0 &&
             mano_json_fields_required_boolean(root, "voice_synthesis",
                                               sizeof("voice_synthesis") - 1U,
                                               &out->voice_synthesis) &&
             mano_json_fields_required_boolean(
                 root, "recovered", sizeof("recovered") - 1U, &out->recovered);

        if (ok) {
            out->format_version = (int)version;
            out->protocol_version = (int)protocol_version;
            out->start_ms = start_ms;
            out->end_ms = end_ms;
            out->duration_ms = (uint64_t)duration_ms;
        }
    }

    mano_json_destroy(root);
    mano_package_json_io_destroy(io);

    if (!ok) {
        mano_manifest_destroy(out);

        return mano_recording_io_fail(error, "packageErrorFormat",
                                      sizeof("packageErrorFormat") - 1U);
    }

    return true;
}

bool mano_manifest_format_version(const char *directory, size_t directory_size,
                                  int *out) {
    if (out == NULL) {
        return false;
    }

    mano_package_json_io_t *io = mano_package_json_io_create();
    mano_json_t *root = NULL;

    bool ok = io != NULL &&
              mano_package_json_io_read_json(
                  io, directory, directory_size, MANO_RECORDING_MANIFEST_NAME,
                  sizeof(MANO_RECORDING_MANIFEST_NAME) - 1U, &root, NULL);

    int64_t version = 0;

    if (ok) {
        ok = mano_json_fields_required_integer(
            root, "format_version", sizeof("format_version") - 1U, &version);
    }

    if (ok) {
        *out = (int)version;
    }

    mano_json_destroy(root);
    mano_package_json_io_destroy(io);
    return ok;
}

static bool set_number(mano_json_t *root, const char *key, double number) {
    mano_json_t *value = mano_json_create_number(number);

    if (value == NULL) {
        return false;
    }

    return mano_json_set(root, key, strlen(key), value) == MANO_OK;
}

static bool set_text(mano_json_t *root, const char *key, const char *text) {
    const char *value = text != NULL ? text : "";
    mano_json_t *node = mano_json_create_string(value, strlen(value));

    if (node == NULL) {
        return false;
    }

    return mano_json_set(root, key, strlen(key), node) == MANO_OK;
}

static bool set_bool(mano_json_t *root, const char *key, bool value) {
    mano_json_t *node = mano_json_create_bool(value);

    if (node == NULL) {
        return false;
    }

    return mano_json_set(root, key, strlen(key), node) == MANO_OK;
}

bool mano_manifest_write(const char *directory, size_t directory_size,
                         const mano_manifest_t *value, char **error) {
    if (value == NULL) {
        return false;
    }

    mano_json_t *root = mano_json_create_object();

    if (root == NULL) {
        return false;
    }

    bool ok =
        set_number(root, "format_version", (double)value->format_version) &&
        set_number(root, "protocol_version", (double)value->protocol_version) &&
        set_text(root, "name", value->name) &&
        set_text(root, "room_name", value->room_name) &&
        set_text(root, "map_id", value->map_id) &&
        set_text(root, "map_name", value->map_name) &&
        set_number(root, "start_ms", (double)value->start_ms) &&
        set_number(root, "end_ms", (double)value->end_ms) &&
        set_number(root, "duration_ms", (double)value->duration_ms) &&
        set_text(root, "thumbnail", value->thumbnail) &&
        set_bool(root, "voice_synthesis", value->voice_synthesis) &&
        set_bool(root, "recovered", value->recovered);

    if (ok) {
        mano_package_json_io_t *io = mano_package_json_io_create();

        ok = io != NULL &&
             mano_package_json_io_write_json(
                 io, directory, directory_size, MANO_RECORDING_MANIFEST_NAME,
                 sizeof(MANO_RECORDING_MANIFEST_NAME) - 1U, root, error);

        mano_package_json_io_destroy(io);
    }

    mano_json_destroy(root);

    if (!ok) {
        return mano_recording_io_fail(error, "packageErrorSave",
                                      sizeof("packageErrorSave") - 1U);
    }

    return true;
}
