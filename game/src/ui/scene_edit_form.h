#pragma once

#include <string_view>

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/types.h"

namespace mano::game::ui {

using engine::ui::frame_state;
using engine::ui::rect;

/** Gap a section keeps between its title and the controls below it. */
inline constexpr float section_after = 4.0f;

/** Draws the caption above a form field, faded with the window around it by
    `alpha`. */
void field_caption(frame_state &frame, const rect &box, std::string_view text,
                   float alpha = 1.0f);

} // namespace mano::game::ui
