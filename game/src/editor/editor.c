#include "manotete/game/editor/editor.h"

#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/text.h"

static const char *mano_editor_base_name(const char *path, size_t size) {
    size_t base = 0U;

    for (size_t index = 0; index < size; ++index) {
        if (path[index] == '/' || path[index] == '\\') {
            base = index + 1U;
        }
    }

    return path + base;
}

bool mano_editor_parse_finite_float(const char *text, size_t text_size,
                                    float *out) {
    if (out == NULL || (text == NULL && text_size != 0U)) {
        return false;
    }

    size_t offset = 0U;
    size_t length = 0U;

    mano_utf8_trim_ascii(text, text_size, &offset, &length);

    if (length == 0U) {
        return false;
    }

    char *owned = NULL;

    if (mano_text_copy(text + offset, length, &owned) != MANO_OK) {
        return false;
    }

    char *end = NULL;
    errno = 0;
    const float value = strtof(owned, &end);
    const size_t consumed = end != NULL ? (size_t)(end - owned) : 0U;
    const bool valid = errno != ERANGE && consumed == length && isfinite(value);

    if (valid) {
        *out = value;
    }

    free(owned);

    return valid;
}

bool mano_editor_parse_channel_value(const char *text, size_t text_size,
                                     int *out) {
    if (out == NULL || (text == NULL && text_size != 0U)) {
        return false;
    }

    size_t offset = 0U;
    size_t length = 0U;

    mano_utf8_trim_ascii(text, text_size, &offset, &length);

    if (length == 0U) {
        return false;
    }

    int value = 0;

    for (size_t index = 0; index < length; ++index) {
        const char character = text[offset + index];

        if (character < '0' || character > '9') {
            return false;
        }

        value = (value * 10) + (character - '0');

        if (value > 255) {
            return false;
        }
    }

    *out = value;

    return true;
}

bool mano_editor_preset_index_by_name(const mano_character_t *character,
                                      const char *name, size_t name_size,
                                      size_t *out) {
    if (character == NULL || name == NULL || out == NULL) {
        return false;
    }

    for (size_t index = 0; index < character->presets.count; ++index) {
        if (mano_text_equals(character->presets.items[index].name, name,
                             name_size)) {
            *out = index;
            return true;
        }
    }

    return false;
}

mano_text_result_t
mano_editor_unique_file(const char *directory, size_t directory_size,
                        const mano_file_name_parts_t *parts) {
    const mano_text_result_t failed = {MANO_ERR_INVALID, NULL};

    if (directory == NULL || directory_size == 0U || parts == NULL ||
        parts->prefix == NULL || parts->extension == NULL) {
        return failed;
    }

    for (size_t index = 1U; index < 100000U; ++index) {
        char name[MANO_PATH_CAPACITY + 64U];

        const int written = snprintf(
            name, sizeof(name), "%.*s_%03zu.%.*s", (int)parts->prefix_size,
            parts->prefix, index, (int)parts->extension_size, parts->extension);

        if (written <= 0 || (size_t)written >= sizeof(name)) {
            return (mano_text_result_t){MANO_ERR_RANGE, NULL};
        }

        const mano_text_result_t path =
            mano_file_join(directory, directory_size, name, (size_t)written);

        if (path.status != MANO_OK) {
            return path;
        }

        bool exists = false;

        if (mano_file_io_exists(path.text, strlen(path.text), &exists) !=
            MANO_OK) {
            free(path.text);
            return (mano_text_result_t){MANO_ERR_IO, NULL};
        }

        if (!exists) {
            return path;
        }

        free(path.text);
    }

    return (mano_text_result_t){MANO_OK, NULL};
}

mano_text_result_t mano_editor_relative_path(const char *category,
                                             size_t category_size,
                                             const char *id, size_t id_size,
                                             const char *absolute,
                                             size_t absolute_size) {
    if (category == NULL || id == NULL ||
        (absolute == NULL && absolute_size != 0U)) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    const char *base = mano_editor_base_name(absolute, absolute_size);
    const size_t base_size = absolute_size - (size_t)(base - absolute);
    const size_t total = category_size + 1U + id_size + 1U + base_size + 1U;
    char *result = malloc(total);

    if (result == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    size_t cursor = 0U;

    if (category_size != 0U) {
        memcpy(result + cursor, category, category_size);
        cursor += category_size;
    }

    result[cursor++] = '/';

    if (id_size != 0U) {
        memcpy(result + cursor, id, id_size);
        cursor += id_size;
    }

    result[cursor++] = '/';

    if (base_size != 0U) {
        memcpy(result + cursor, base, base_size);
        cursor += base_size;
    }

    result[cursor] = '\0';

    return (mano_text_result_t){MANO_OK, result};
}
