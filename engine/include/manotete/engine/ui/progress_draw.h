#ifndef MANO_ENGINE_UI_PROGRESS_DRAW_H
#define MANO_ENGINE_UI_PROGRESS_DRAW_H

#include "manotete/engine/ui/progress_draw_types.h"
#include "manotete/engine/ui/rect.h"

/// The collected triangles of one frame; owned by the frame that draws.
typedef struct mano_draw_list mano_draw_list_t;

/// The glyph atlas and layout cache that paints text; owned by the frame.
typedef struct mano_text_engine mano_text_engine_t;

/// The style with every option at the value the sharing screens expect: no
/// rounding radii, cleared colours, no label inset, a one-opacity bar and a
/// rounded percentage the widget derives itself.
/// @return The default style.
mano_progress_bar_style_t mano_progress_bar_style_default(void);

/// Paints the shared progress bar used by the loading splash and widgets: a
/// track filled to `fraction` with a percentage centred inside it. A NULL
/// `style` paints nothing, because a bar without colours has no look to fall
/// back on.
/// @param draw Draw list the bar is recorded into.
/// @param text Text engine painting the label.
/// @param box Box the bar fills.
/// @param fraction How much of the track is filled, clamped to [0, 1].
/// @param style Track, fill and label colours; may be NULL.
void mano_progress_bar_paint(mano_draw_list_t *draw, mano_text_engine_t *text,
                             mano_rect_t box, float fraction,
                             const mano_progress_bar_style_t *style);

#endif // MANO_ENGINE_UI_PROGRESS_DRAW_H
