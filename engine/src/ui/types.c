#include "manotete/engine/ui/types.h"

#include <stdio.h>

#include "manotete/engine/core/hash.h"

mano_text_style_t mano_make_text_style(int size, mano_color_t tint,
                                       mano_text_align_t align,
                                       float line_height,
                                       mano_font_face_t face) {
    const mano_text_style_t style = {
        .size = size,
        .face = face,
        .tint = tint,
        .align = align,
        .wrap = false,
        .ellipsis = false,
        .line_gap = 0.0F,
        .line_height = line_height,
        .center_vertical = false,
        .reveal = -1.0F,
    };

    return style;
}

mano_corners_t mano_uniform_corners(float value) {
    const mano_corners_t result = {
        .top_left = value,
        .top_right = value,
        .bottom_right = value,
        .bottom_left = value,
    };

    return result;
}

mano_widget_id_t mano_widget_key(const char *name, size_t size) {
    if (name == NULL) {
        return 0U;
    }

    return mano_hash_fnv1a_string(name, size);
}

mano_widget_id_t mano_widget_key_index(const char *name, size_t size,
                                       size_t index) {
    char suffix[24];
    const int written = snprintf(suffix, sizeof(suffix), "#%zu", index);

    if (written <= 0) {
        return mano_widget_key(name, size);
    }

    const uint64_t seed = mano_hash_fnv1a_string(
        suffix, (size_t)written < sizeof(suffix) ? (size_t)written
                                                 : sizeof(suffix) - 1U);

    if (name == NULL) {
        return seed;
    }

    return mano_hash_fnv1a_bytes(name, size, seed);
}

mano_widget_id_t mano_widget_key_suffix(mano_widget_suffix_t key) {
    // The suffix seeds the prefix so a row keyed by its own text cannot collide
    // with the same prefix hashed alone.
    const uint64_t seed =
        key.suffix != NULL ? mano_hash_fnv1a_string(key.suffix, key.suffix_size)
                           : MANO_HASH_FNV1A_OFFSET;

    if (key.prefix == NULL) {
        return seed;
    }

    return mano_hash_fnv1a_bytes(key.prefix, key.prefix_size, seed);
}
