#include "manotete/engine/online/json_writer.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"

// The core functions keep the child when they fail; this layer promises to
// take ownership in every outcome, so it releases the child on failure.

mano_status_t mano_json_writer_set_child(mano_json_t *object, const char *key,
                                         mano_json_t *child) {
    if (child == NULL) {
        return MANO_ERR_INVALID;
    }

    if (object == NULL || key == NULL) {
        mano_json_destroy(child);
        return MANO_ERR_INVALID;
    }

    const mano_status_t status = mano_json_set(object, key, strlen(key), child);

    // A child that is the object itself is refused without being consumed:
    // releasing it here would free the object the caller still holds.
    if (status != MANO_OK && child != object) {
        mano_json_destroy(child);
    }

    return status;
}

mano_status_t mano_json_writer_push_child(mano_json_t *array,
                                          mano_json_t *child) {
    if (child == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_status_t status = mano_json_array_push(array, child);

    if (status != MANO_OK) {
        mano_json_destroy(child);
    }

    return status;
}

mano_status_t mano_json_writer_set_string(mano_json_t *object, const char *key,
                                          const char *value,
                                          size_t value_size) {
    if (object == NULL || key == NULL || (value == NULL && value_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    mano_json_t *node = mano_json_create_string(value, value_size);

    if (node == NULL) {
        return MANO_ERR_ALLOC;
    }

    return mano_json_writer_set_child(object, key, node);
}

mano_status_t mano_json_writer_set_bool(mano_json_t *object, const char *key,
                                        bool value) {
    if (object == NULL || key == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_json_t *node = mano_json_create_bool(value);

    if (node == NULL) {
        return MANO_ERR_ALLOC;
    }

    return mano_json_writer_set_child(object, key, node);
}

mano_status_t mano_json_writer_set_number(mano_json_t *object, const char *key,
                                          double value) {
    if (object == NULL || key == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_json_t *node = mano_json_create_number(value);

    if (node == NULL) {
        return MANO_ERR_ALLOC;
    }

    return mano_json_writer_set_child(object, key, node);
}

mano_status_t mano_json_writer_push_string(mano_json_t *array,
                                           const char *value,
                                           size_t value_size) {
    if (array == NULL || (value == NULL && value_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    mano_json_t *node = mano_json_create_string(value, value_size);

    if (node == NULL) {
        return MANO_ERR_ALLOC;
    }

    return mano_json_writer_push_child(array, node);
}
