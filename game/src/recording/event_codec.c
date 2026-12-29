#include "manotete/game/recording/event_codec.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/recording/event_types.h"

void mano_event_codec_set_wire_text(char *out, size_t capacity,
                                    const char *text, size_t size) {
    if (capacity == 0U) {
        return;
    }

    size_t copy = size < capacity - 1U ? size : capacity - 1U;

    if (copy != 0U && text != NULL) {
        memcpy(out, text, copy);
    }

    out[copy] = '\0';
}

void mano_event_codec_set_wire_cstr(char *out, size_t capacity,
                                    const char *text) {
    mano_event_codec_set_wire_text(out, capacity, text,
                                   text == NULL ? 0U : strlen(text));
}

bool mano_event_codec_set_number(mano_json_t *root, const char *key,
                                 double value) {
    mano_json_t *node = mano_json_create_number(value);

    if (node == NULL) {
        return false;
    }

    return mano_json_set(root, key, strlen(key), node) == MANO_OK;
}

bool mano_event_codec_set_bool(mano_json_t *root, const char *key, bool value) {
    mano_json_t *node = mano_json_create_bool(value);

    if (node == NULL) {
        return false;
    }

    return mano_json_set(root, key, strlen(key), node) == MANO_OK;
}

bool mano_event_codec_set_text(mano_json_t *root, const char *key,
                               const char *text) {
    const char *value = text != NULL ? text : "";
    mano_json_t *node = mano_json_create_string(value, strlen(value));

    if (node == NULL) {
        return false;
    }

    return mano_json_set(root, key, strlen(key), node) == MANO_OK;
}

bool mano_event_codec_set_byte_array(mano_json_t *root, const char *key,
                                     const uint8_t *values, size_t count) {
    mano_json_t *array = mano_json_create_array();

    if (array == NULL) {
        return false;
    }

    for (size_t index = 0; index < count; ++index) {
        mano_json_t *node = mano_json_create_number((double)values[index]);

        if (node == NULL || mano_json_array_push(array, node) != MANO_OK) {
            mano_json_destroy(node);
            mano_json_destroy(array);
            return false;
        }
    }

    if (mano_json_set(root, key, strlen(key), array) != MANO_OK) {
        mano_json_destroy(array);
        return false;
    }

    return true;
}

void mano_event_codec_read_byte_array(const mano_json_t *root, const char *key,
                                      uint8_t *out, size_t count) {
    const mano_json_t *array = mano_json_get(root, key, strlen(key));

    if (array == NULL || array->kind != MANO_JSON_ARRAY) {
        return;
    }

    size_t index = 0U;

    for (const mano_json_t *item = array->child; item != NULL && index < count;
         item = item->next, ++index) {
        out[index] = mano_json_fields_byte_value(item, 0U);
    }
}

int32_t mano_event_codec_read_scene(const mano_json_t *root, bool *has_scene) {
    int32_t stored = mano_json_fields_int32_or(
        root, "scene", sizeof("scene") - 1U, MANO_NO_SCENE_JOURNAL_VALUE);

    if (stored >= 0) {
        *has_scene = true;
        return stored;
    }

    *has_scene = false;
    return 0;
}
