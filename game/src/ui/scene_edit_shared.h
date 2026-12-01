#pragma once

#include <string_view>

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

using engine::ui::color;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;

/** Gap a section keeps between its title and the controls below it. */
inline constexpr float section_after = 4.0f;

/** The toolkit centres a 16dp caption 2dp above the reference layout, so the
    caption box is nudged down to keep the text on its baseline. */
inline constexpr float field_caption_shift = 2.0f;

/** One-line text style of the labels the scene edit screen draws. */
inline text_style styled(int size, const color &tint,
                         text_align align = text_align::Left) {
    text_style style;
    style.size = size;
    style.tint = tint;
    style.align = align;
    return style;
}

/** The muted body style of the form message and the empty adjacent list. */
inline text_style message_style() {
    return styled(18, engine::ui::theme::secondary);
}

/** Draws the caption above a form field, faded with the window around it by
    `alpha`. */
inline void field_caption(frame_state &frame, const rect &box,
                          std::string_view text, float alpha = 1.0f) {
    label(frame, {box.x, box.y + field_caption_shift, box.w, box.h}, text,

          static_cast<int>(engine::ui::theme::small_size),
          engine::ui::theme::secondary.scaled_alpha(alpha));
}

/** Height the adjacent panel needs below `top`, so the screen can size its
    scroll area before the panel draws. */
float adjacent_panel_height(frame_state &frame, const data::scene &item);

/** Draws the adjacent scene list with its drag reorder and delete rows and the
    add button; `top` is the top of its section title. */
void draw_adjacent_panel(core::state &game, frame_state &frame,
                         scene_state &view, data::map &map_data,
                         data::scene &item, const rect &area, float top);

/** Draws the add-adjacent dialog while its fade is visible. */
void draw_adjacent_modal(core::state &game, frame_state &frame,
                         scene_state &view);

/** Clears the add-adjacent dialog and closes its dropdown. */
void close_adjacent_dialog(core::state &game, scene_state &view);

} // namespace mano::game::ui
