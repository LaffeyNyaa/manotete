#ifndef MANO_GAME_UI_LOBBY_PANEL_H
#define MANO_GAME_UI_LOBBY_PANEL_H

#include "manotete/engine/ui/rect.h"

typedef struct mano_frame mano_frame_t;

/// Width of the centered panel of the join and loading screens.
#define MANO_LOBBY_PANEL_WIDTH 640.0F

/// Content height and padding of a lobby panel, bundled because both are
/// floats and swapping one for the other resizes the panel wrongly.
typedef struct mano_lobby_panel_measure {
    float content_height;
    float padding;
} mano_lobby_panel_measure_t;

/// The area the centered panel sits in, below the page header.
mano_rect_t mano_lobby_center_area(const mano_frame_t *frame);

/// The area inside a lobby panel border and its padding.
mano_rect_t mano_lobby_panel_content(mano_rect_t panel, float padding);

/// Centers a lobby panel whose content takes `measure.content_height`.
mano_rect_t mano_lobby_panel_box(const mano_frame_t *frame,
                                 mano_lobby_panel_measure_t measure);

/// Draws the panel face and border faded by `opacity`.
void mano_lobby_panel_draw(const mano_frame_t *frame, mano_rect_t panel,
                           float opacity);

#endif // MANO_GAME_UI_LOBBY_PANEL_H
