#ifndef MANO_GAME_UI_DIALOGUE_TYPES_H
#define MANO_GAME_UI_DIALOGUE_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"

/// Typewriter progress of one dialogue line. Characters appear at a fixed rate
/// and the newest one fades in; the fractional part of `shown` fades the edge
/// glyph.
typedef struct mano_typewriter {
    float shown;
    size_t length;
} mano_typewriter_t;

/// Geometry and colors of one dialogue panel.
typedef struct mano_dialogue_style {
    float radius;
    float padding_x;
    float padding_top;
    float padding_bottom;
    float name_gap;
    float name_height;
    int name_size;
    int text_size;
    float text_line_height;
    float name_line_height;
    float scroll_gutter;
    mano_color_t fill;
    mano_color_t border;
    mano_color_t speaker_tint;
    float opacity;
    bool panel;
    bool text_shadow;
} mano_dialogue_style_t;

/// The speaker caption and body of one dialogue line, bundled so the two
/// borrowed texts cannot trade places at a call site.
typedef struct mano_dialogue_lines {
    const char *speaker;
    size_t speaker_size;
    const char *text;
    size_t text_size;
} mano_dialogue_lines_t;

/// The opacity and speaker heading height the dialogue body paints under.
typedef struct mano_text_body_layout {
    float opacity;
    float name_height;
} mano_text_body_layout_t;

#endif // MANO_GAME_UI_DIALOGUE_TYPES_H
