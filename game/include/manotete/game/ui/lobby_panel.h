#pragma once

#include <algorithm>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {

/** Width the centered panel of the join and loading screens takes, shared so
    both present the same measure. */
inline constexpr float lobby_panel_width = 640.0f;

/** The area the centered panel sits in, below the page header. */
rect lobby_center_area(const frame_state &frame);

/** The area inside a lobby panel border and its padding. */
rect lobby_panel_content(const rect &panel, float padding);

/** Centers a lobby panel whose content takes `content_height` and whose padding
    is `padding` in the page. */
rect lobby_panel_box(const frame_state &frame, float content_height,
                     float padding);

void draw_lobby_panel(frame_state &frame, const rect &panel, float opacity);

} // namespace manotete::game::ui
