#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/gpu/renderer.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/ui/state.h"

namespace mano::game::core {
struct state;
}

namespace mano::game::ui {

using engine::ui::frame_state;
using engine::ui::rect;

enum class card_fit { Fill, Contain, Cover };

struct card_view {
    std::string_view name;
    engine::gpu::texture_id image = engine::gpu::texture_none;
    float image_aspect = 1.0f;
    card_fit fit = card_fit::Fill;
    engine::ui::color name_tint = engine::ui::theme::body_text;
    bool selected = false;
    bool disabled = false;
    bool deletable = false;
};

struct card_grid_style {
    float width = 162.0f;
    float height = 242.0f;
    float gap = 12.0f;
};

/** Index that stands for no card in a grid result. */
inline constexpr std::size_t no_card = static_cast<std::size_t>(-1);

struct card_grid_result {
    std::size_t pressed = no_card;
    std::size_t deleted = no_card;
    bool plus_pressed = false;
    std::size_t moved_from = no_card;
    std::size_t moved_to = no_card;
};

struct card_grid_layout {
    std::size_t columns = 1;
    std::size_t rows = 0;
    float height = 0.0f;
};

card_grid_layout measure_card_grid(const rect &area, std::size_t count,
                                   bool plus,
                                   const card_grid_style &style = {});

/** Draws a wrapped grid of cards followed by a plus card whose label is
    `plus_label`; an empty label leaves the plus card out. A non-null
    `reorder` turns body presses into drag reordering instead of clicks. */
card_grid_result
draw_card_grid(frame_state &frame, std::string_view family, const rect &area,
               const std::vector<card_view> &cards, std::string_view plus_label,
               const card_grid_style &style = {},

               reorder_list_view *reorder = nullptr, float opacity = 1.0f);

enum class card_dialog_action { None, Confirm, Cancel };

card_dialog_action draw_delete_modal(frame_state &frame, float opacity,
                                     bool interactive, std::string_view text);

/** Draws the dialog of an import that is waiting for its answer; `cancel`
    leaves the footer without the cancel button. */
card_dialog_action draw_package_modal(frame_state &frame, float opacity,
                                      bool interactive, std::string_view title,
                                      std::string_view text,
                                      std::string_view confirm, bool cancel);

card_dialog_action draw_message_modal(frame_state &frame, float opacity,
                                      bool interactive, std::string_view title,
                                      std::string_view text);

engine::ui::color fade_color(const engine::ui::color &value, float opacity);

/** Whether a message modal has fully closed, so its text may be released
    without resizing the dialog while it is still fading out. */
bool message_modal_closed(const fade &modal);

std::string delete_confirm_text(core::state &game);

} // namespace mano::game::ui
