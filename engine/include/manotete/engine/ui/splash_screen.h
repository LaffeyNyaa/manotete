#ifndef MANO_ENGINE_UI_SPLASH_SCREEN_H
#define MANO_ENGINE_UI_SPLASH_SCREEN_H

#include <stdbool.h>

#include "manotete/engine/i18n/locale_types.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/splash_screen_types.h"

/// The collected triangles of one frame; owned by the frame that draws.
typedef struct mano_draw_list mano_draw_list_t;

/// The glyph atlas and layout cache that paints text; owned by the frame.
typedef struct mano_text_engine mano_text_engine_t;

/// Advances the loading screen's fade toward `shown`; fading in is quicker than
/// fading out so the panel never lingers opaque.
/// @param alpha Running opacity, from 0 to 1; updated in place.
/// @param delta_time Seconds since the previous frame.
/// @param shown Whether the screen should be fully visible.
void mano_splash_advance_fade(float *alpha, float delta_time, bool shown);

/// Paints the startup loading screen: one panel whose title follows `phase` and
/// whose bar reports the `progress` shared by both stages.
/// @param draw Draw list the screen is recorded into.
/// @param text Text engine painting the title and the percentage.
/// @param viewport Whole window in dp, filled with the backdrop first.
/// @param alpha Opacity the panel, its stroke and its text fade with.
/// @param phase Startup stage whose title is shown.
/// @param progress Combined fraction of every stage, clamped to [0, 1].
void mano_splash_draw(mano_draw_list_t *draw, mano_text_engine_t *text,
                      mano_rect_t viewport, float alpha,
                      mano_splash_phase_t phase, float progress);

/// The code points the loading screen prints, so the atlas bakes them before
/// the screen first draws them: the three stage titles in the active language,
/// the ASCII digits and the percent sign.
/// @return OK and the code points in ascending order without duplicates, which
/// the caller frees; ERR_ALLOC when they cannot be collected.
mano_codepoints_result_t mano_splash_codepoints(void);

#endif // MANO_ENGINE_UI_SPLASH_SCREEN_H
