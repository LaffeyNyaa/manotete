#include "manotete/apps/android_asset_extractor.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"

struct mano_android_asset_extractor {
    char *base;
    char *version;
};

static bool assets_current(const mano_android_asset_extractor_t *extractor) {
    if (extractor->base == NULL || extractor->version == NULL) {
        return false;
    }

    mano_text_result_t marker = mano_file_join(
        extractor->base, strlen(extractor->base), "assets.version", 14U);

    if (marker.status != MANO_OK) {
        return false;
    }

    mano_text_result_t stored =
        mano_file_io_read_text(marker.text, strlen(marker.text));

    free(marker.text);

    if (stored.status != MANO_OK) {
        return false;
    }

    const bool same = strcmp(stored.text, extractor->version) == 0;
    free(stored.text);
    return same;
}

static void
write_asset_marker(const mano_android_asset_extractor_t *extractor) {
    if (extractor->base == NULL || extractor->version == NULL) {
        return;
    }

    mano_text_result_t marker = mano_file_join(
        extractor->base, strlen(extractor->base), "assets.version", 14U);

    if (marker.status != MANO_OK) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logAssetExtractFailed",
                              "assets.version");

        return;
    }

    const mano_status_t status =
        mano_file_io_write_text(marker.text, strlen(marker.text),
                                extractor->version, strlen(extractor->version));

    if (status != MANO_OK) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logAssetExtractFailed",
                              "assets.version");
    }

    free(marker.text);
}

static mano_status_t extract_asset(const char *base, size_t base_size,
                                   const char *name, size_t name_size) {
    mano_text_result_t source = mano_file_join("assets", 6U, name, name_size);

    mano_text_result_t assets_dir =
        mano_file_join(base, base_size, "assets", 6U);

    mano_text_result_t target = {MANO_ERR_ALLOC, NULL};
    mano_text_result_t parent = {MANO_ERR_ALLOC, NULL};

    if (assets_dir.status == MANO_OK) {
        target = mano_file_join(assets_dir.text, strlen(assets_dir.text), name,
                                name_size);
    }

    if (target.status == MANO_OK) {
        parent = mano_file_parent_path(target.text, strlen(target.text));
    }

    mano_status_t status = MANO_ERR_IO;

    if (parent.status == MANO_OK) {
        status = parent.text[0] == '\0' ||
                         mano_file_io_make_dir(parent.text,
                                               strlen(parent.text)) == MANO_OK
                     ? MANO_OK
                     : MANO_ERR_IO;
    }

    if (status == MANO_OK) {
        if (source.status == MANO_OK) {
            const mano_bytes_result_t data =
                mano_file_io_read(source.text, strlen(source.text));

            if (data.status == MANO_OK) {
                status = mano_file_io_write(target.text, strlen(target.text),
                                            data.data, data.size) == MANO_OK
                             ? MANO_OK
                             : MANO_ERR_IO;

                free(data.data);
            } else {
                status = data.status;
            }
        } else {
            status = source.status;
        }
    }

    free(parent.text);
    free(target.text);
    free(assets_dir.text);
    free(source.text);
    return status;
}

mano_android_asset_extractor_t *mano_android_asset_extractor_create(void) {
    return calloc(1U, sizeof(mano_android_asset_extractor_t));
}

void mano_android_asset_extractor_destroy(
    mano_android_asset_extractor_t *extractor) {
    if (extractor == NULL) {
        return;
    }

    free(extractor->base);
    free(extractor->version);
    free(extractor);
}

void mano_android_asset_extractor_extract(
    mano_android_asset_extractor_t *extractor, const char *version,
    size_t version_size) {
    if (extractor == NULL || version == NULL) {
        return;
    }

    const char *raw_base = SDL_GetBasePath();

    if (raw_base == NULL) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logAssetExtractFailed",
                              SDL_GetError());

        return;
    }

    const size_t base_size = strlen(raw_base);
    char *base = malloc(base_size + 1U);
    char *owned_version = malloc(version_size + 1U);

    if (base == NULL || owned_version == NULL) {
        free(base);
        free(owned_version);
        return;
    }

    memcpy(base, raw_base, base_size + 1U);
    memcpy(owned_version, version, version_size);
    owned_version[version_size] = '\0';
    free(extractor->base);
    free(extractor->version);
    extractor->base = base;
    extractor->version = owned_version;

    if (assets_current(extractor)) {
        return;
    }

    mano_text_result_t list_path =
        mano_file_join("assets", 6U, "assets.list", 11U);

    mano_text_result_t list = {MANO_ERR_ALLOC, NULL};

    if (list_path.status == MANO_OK) {
        list = mano_file_io_read_text(list_path.text, strlen(list_path.text));
    }

    free(list_path.text);

    if (list.status != MANO_OK) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logAssetExtractFailed",
                              "assets.list");

        return;
    }

    bool ok = true;
    size_t cursor = 0;
    const size_t size = strlen(list.text);

    while (cursor < size) {
        size_t end = cursor;

        while (end < size && list.text[end] != '\n') {
            ++end;
        }

        size_t stop = end;

        if (stop > cursor && list.text[stop - 1U] == '\r') {
            --stop;
        }

        if (stop > cursor) {
            const size_t name_size = stop - cursor;
            char *name = malloc(name_size + 1U);

            if (name == NULL) {
                ok = false;
                break;
            }

            memcpy(name, list.text + cursor, name_size);
            name[name_size] = '\0';

            if (extract_asset(extractor->base, base_size, name, name_size) !=
                MANO_OK) {
                mano_log_message_args(MANO_LOG_LEVEL_ERROR,
                                      "logAssetExtractFailed", name);

                ok = false;
            }

            free(name);
        }

        cursor = end + 1U;
    }

    free(list.text);

    if (ok) {
        write_asset_marker(extractor);
    }
}
