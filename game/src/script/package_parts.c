#include "manotete/game/script/package_parts.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/text.h"

#include "locales_embedded.h"

void mano_pending_write_destroy(mano_pending_write_t *write) {
    if (write == NULL) {
        return;
    }

    free(write->path);
    free(write->original);
    write->path = NULL;
    write->had_original = false;
    write->original = NULL;
    write->size = 0U;
}

static char *mano_package_localized(const char *key) {
    const mano_locale_t *locale = mano_locale_instance();

    const char *text =
        locale != NULL ? mano_locale_tr(locale, key, strlen(key)) : NULL;

    const char *fallback = text != NULL ? text : "";
    char *owned = NULL;

    if (mano_text_copy(fallback, strlen(fallback), &owned) != MANO_OK) {
        return NULL;
    }

    return owned;
}

mano_script_package_result_t mano_script_package_fail(const char *key) {
    const mano_script_package_result_t result = {false,
                                                 mano_package_localized(key)};

    return result;
}

mano_script_package_result_t mano_script_package_fail_named(const char *key,
                                                            const char *name,
                                                            size_t name_size) {
    const mano_locale_t *locale = mano_locale_instance();
    char *owned_name = NULL;
    char *error = NULL;

    if (mano_text_copy(name != NULL ? name : "", name_size, &owned_name) ==
        MANO_OK) {
        const mano_text_result_t rendered =
            locale != NULL ? mano_locale_format(locale, key, owned_name)
                           : (mano_text_result_t){MANO_ERR_STATE, NULL};

        if (rendered.status == MANO_OK) {
            error = rendered.text;
        }

        free(owned_name);
    }

    if (error == NULL) {
        error = mano_package_localized(key);
    }

    const mano_script_package_result_t result = {false, error};

    return result;
}

bool mano_script_package_write_bytes(const char *path, size_t path_size,
                                     const uint8_t *data, size_t size) {
    if (path == NULL || (data == NULL && size != 0U)) {
        return false;
    }

    const mano_text_result_t parent = mano_file_parent_path(path, path_size);

    if (parent.status != MANO_OK) {
        return false;
    }

    const mano_status_t made =
        parent.text[0] != '\0'
            ? mano_file_io_make_dir(parent.text, strlen(parent.text))
            : MANO_OK;

    free(parent.text);

    if (made != MANO_OK) {
        return false;
    }

    return mano_file_io_write_atomic(path, path_size, data, size) == MANO_OK;
}
