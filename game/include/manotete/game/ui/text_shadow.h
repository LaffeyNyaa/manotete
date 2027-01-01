#ifndef MANO_GAME_UI_TEXT_SHADOW_H
#define MANO_GAME_UI_TEXT_SHADOW_H

#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"

/// How far the black copy sits behind a line drawn over uncontrolled footage.
#define MANO_TEXT_SHADOW_OFFSET 1.0F

/// Paints the black offset copy that shadows the line drawn after it; the copy
/// reuses the caller's box and style, so wrapping, measurement and reveal land
/// on the same glyphs.
void mano_draw_text_shadow(const mano_frame_t *frame, const char *text,
                           size_t text_size, mano_rect_t box,
                           const mano_text_style_t *style, float alpha);

#endif // MANO_GAME_UI_TEXT_SHADOW_H
