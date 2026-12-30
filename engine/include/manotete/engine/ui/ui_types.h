#ifndef MANO_ENGINE_UI_UI_TYPES_H
#define MANO_ENGINE_UI_UI_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/rect_types.h"

/// A frame's logical extent in dp, the unit the toolkit lays out in; a pair of
/// bare ints would let width and height reach a resize in the wrong order.
typedef struct mano_dp_extent {
    int width;
    int height;
} mano_dp_extent_t;

/// A frame's extent in back-buffer pixels; kept apart from dp so the two never
/// land in the same argument list by accident.
typedef struct mano_pixel_extent {
    int width;
    int height;
} mano_pixel_extent_t;

/// How a run of text is aligned inside its box.
typedef enum mano_text_align {
    MANO_TEXT_ALIGN_LEFT = 0,
    MANO_TEXT_ALIGN_CENTER,
    MANO_TEXT_ALIGN_RIGHT
} mano_text_align_t;

/// Which face of the system font family a run is drawn with.
typedef enum mano_font_face {
    MANO_FONT_FACE_BODY = 0,
    MANO_FONT_FACE_TITLE
} mano_font_face_t;

/// How a run of text is painted inside its box. `reveal` counts code points
/// already shown by a typewriter effect; its fractional part fades the newest
/// glyph in, and a negative value shows the whole run.
typedef struct mano_text_style {
    int size;
    mano_font_face_t face;
    mano_color_t tint;
    mano_text_align_t align;
    bool wrap;
    bool ellipsis;
    float line_gap;

    /// Line box height in dp; zero derives it from the font size.
    float line_height;

    bool center_vertical;
    float reveal;
} mano_text_style_t;

/// A box rounded by one radius per corner, ordered clockwise from the top
/// left. An aggregate so every corner is spelled at the call site, and the
/// uniform case comes from `mano_uniform_corners`.
typedef struct mano_corners {
    float top_left;
    float top_right;
    float bottom_right;
    float bottom_left;
} mano_corners_t;

/// Texture sampling inside a box. `cover` crops the source so it fills the box
/// instead of stretching it.
typedef struct mano_image_style {
    mano_color_t tint;
    mano_corners_t radius;
    bool cover;
} mano_image_style_t;

/// Identifies one interactive widget across frames.
typedef uint64_t mano_widget_id_t;

/// The two halves of a list-scoped widget name: the shared prefix and the text
/// that tells one entry from another. Bundled because both are borrowed text,
/// so a swap would hash a name no widget owns, which quietly detaches that
/// row's hover, focus and scroll state instead of failing.
typedef struct mano_widget_suffix {
    const char *prefix;
    size_t prefix_size;
    const char *suffix;
    size_t suffix_size;
} mano_widget_suffix_t;

#endif // MANO_ENGINE_UI_UI_TYPES_H
