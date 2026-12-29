#include "manotete/engine/online/dashscope_json_reader.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/online/dashscope_types.h"
#include "manotete/engine/online/text_buffer.h"

// Copies a string member of `object` into a new owned string; a missing or
// non-string member yields an empty string, and NULL reports an allocation
// failure.
static char *read_text(const mano_json_t *object, const char *key,
                       size_t key_size) {
    const mano_json_t *value = mano_json_get(object, key, key_size);

    if (value == NULL || value->kind != MANO_JSON_STRING) {
        return mano_text_duplicate("", 0U);
    }

    return mano_text_duplicate(value->text, value->text_size);
}

mano_status_t
mano_dashscope_json_reader_voice_entry_of(const mano_json_t *item,
                                          mano_dashscope_voice_entry_t *out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_dashscope_voice_entry_t entry = {NULL, NULL, NULL};

    // A non-object item still yields an entry with three empty strings.
    if (item != NULL && item->kind == MANO_JSON_OBJECT) {
        entry.voice_id = read_text(item, "voice_id", 8U);
        entry.target_model = read_text(item, "target_model", 12U);
        entry.status = read_text(item, "status", 6U);
    } else {
        entry.voice_id = mano_text_duplicate("", 0U);
        entry.target_model = mano_text_duplicate("", 0U);
        entry.status = mano_text_duplicate("", 0U);
    }

    if (entry.voice_id == NULL || entry.target_model == NULL ||
        entry.status == NULL) {
        free(entry.voice_id);
        free(entry.target_model);
        free(entry.status);
        return MANO_ERR_ALLOC;
    }

    *out = entry;
    return MANO_OK;
}

bool mano_dashscope_json_reader_failed(const mano_json_t *body) {
    if (body == NULL || body->kind != MANO_JSON_OBJECT) {
        return false;
    }

    // A top-level `code` is DashScope's error envelope; any member counts,
    // whatever its value.
    if (mano_json_has(body, "code", 4U)) {
        return true;
    }

    const mano_json_t *output = mano_json_get(body, "output", 6U);

    if (output == NULL || output->kind != MANO_JSON_OBJECT) {
        return false;
    }

    const mano_json_t *success = mano_json_get(output, "success", 7U);

    if (success != NULL && success->kind == MANO_JSON_BOOL &&
        !success->value.boolean) {
        return true;
    }

    return mano_json_has(output, "error", 5U);
}
