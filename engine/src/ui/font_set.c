#include "manotete/engine/ui/font_set.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/font.h"
#include "manotete/engine/ui/font_blob_reader.h"

void mano_font_set_init(mano_font_set_t *fonts) {
    if (fonts == NULL) {
        return;
    }

    fonts->body = NULL;
    fonts->title = NULL;
    fonts->fallback = NULL;
}

void mano_font_set_release(mano_font_set_t *fonts) {
    if (fonts == NULL) {
        return;
    }

    // Two roles that name one file share one blob, so a role is released only
    // when no earlier role already took that exact blob.
    if (fonts->fallback != NULL && fonts->fallback != fonts->title &&
        fonts->fallback != fonts->body) {
        mano_font_blob_release(fonts->fallback);
    }

    if (fonts->title != NULL && fonts->title != fonts->body) {
        mano_font_blob_release(fonts->title);
    }

    if (fonts->body != NULL) {
        mano_font_blob_release(fonts->body);
    }

    mano_font_set_init(fonts);
}

bool mano_font_set_empty(const mano_font_set_t *fonts) {
    return fonts == NULL || (fonts->body == NULL && fonts->title == NULL &&
                             fonts->fallback == NULL);
}

static bool same_path(const char *path, const char *other) {
    if (path == NULL || other == NULL) {
        return path == other;
    }

    const size_t path_size = strlen(path);
    const size_t other_size = strlen(other);

    return path_size == other_size && path_size > 0U &&
           memcmp(path, other, path_size) == 0;
}

mano_status_t mano_load_font_set(mano_font_set_t *out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_font_set_init(out);

    mano_text_result_t body = mano_find_body_path();

    if (body.status != MANO_OK) {
        return body.status;
    }

    mano_text_result_t title = mano_find_title_path();

    if (title.status != MANO_OK) {
        free(body.text);
        return title.status;
    }

    mano_text_result_t fallback = mano_find_fallback_path();

    if (fallback.status != MANO_OK) {
        free(body.text);
        free(title.text);
        return fallback.status;
    }

    mano_status_t status = mano_font_blob_read(
        body.text == NULL ? "" : body.text,
        body.text == NULL ? 0U : strlen(body.text), true, &out->body);

    if (status == MANO_OK) {
        // Two roles that name one file share one blob, so the file is read once
        // and every rasterizer opens its faces on the same bytes.
        if (title.text == NULL || same_path(title.text, body.text)) {
            out->title = out->body;
        } else {
            status = mano_font_blob_read(title.text, strlen(title.text), false,
                                         &out->title);
        }
    }

    if (status == MANO_OK) {
        if (fallback.text == NULL || same_path(fallback.text, body.text)) {
            out->fallback = out->body;
        } else if (same_path(fallback.text, title.text)) {
            out->fallback = out->title;
        } else {
            status = mano_font_blob_read(fallback.text, strlen(fallback.text),
                                         false, &out->fallback);
        }
    }

    free(body.text);
    free(title.text);
    free(fallback.text);

    if (status != MANO_OK) {
        mano_font_set_release(out);
        return status;
    }

    return MANO_OK;
}
