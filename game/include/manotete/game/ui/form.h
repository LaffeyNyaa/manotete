#ifndef MANOTETE_GAME_UI_FORM_H
#define MANOTETE_GAME_UI_FORM_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_id;
using engine::ui::widget_key;

inline constexpr float row_gap = 12.0F;

inline constexpr float section_height = 26.0F;

inline constexpr float dialog_padding = 20.0F;
inline constexpr float dialog_title_height = 27.0F;

/** Gap between the title line and the accent line under it. */
inline constexpr float dialog_title_padding = 10.0F;

/** Distance from a modal panel's top edge to its content area. */
inline constexpr float dialog_content_top =
    dialog_padding + dialog_title_height + dialog_title_padding +
    (engine::ui::theme::stroke * 2.0F);

struct row_boxes {
    rect label;
    rect control;
};

/** The label's width share of a row; its own type so a call can never swap it
    with the row's `top` coordinate unnoticed. */
struct row_share {
    float value = 0.34F;
};

/** Splits the row starting at `top`; `share` is the width part the label
    takes up. */
row_boxes split_row(const rect &area, float top, row_share share = {});

void section_title(frame_state &frame, const rect &area, float top,
                   std::string_view text);

/** The box an image of `aspect` fills inside `box` without being cropped. */
rect contain_box(const rect &box, float aspect);

/** Draws one single line of text vertically centered in `box`, shortened with
    an ellipsis when it is wider than the box, so a long value yields to the
    controls stacked at the row's right edge instead of sliding under them. */
void elided_label(frame_state &frame, const rect &box, std::string_view text,
                  int size, const engine::ui::color &tint,
                  engine::ui::text_align align = engine::ui::text_align::Left);

struct dropdown_state {
    bool open = false;
    int selected = 0;
};

engine::ui::text_input_result password_field(frame_state &frame, widget_id id,
                                             const rect &box, std::string &text,
                                             std::size_t max_length = 0,
                                             float opacity = 1.0F);

/** Advances the open animation and returns the reveal, 0 closed to 1 open. */
float dropdown_reveal(frame_state &frame, widget_id id, bool open);

namespace dropdown_detail {
/** Keeps a stored selection inside the option range, resetting it to the first
    option when it does not fit. */
void clamp_selected(dropdown_state &state, std::size_t count);

/** Shared animation and hit handling of a dropdown's option panel; `queued`
    runs only while the panel is visible, so the caller decides how its labels
    outlive this frame without copying them on every idle frame. */
template <typename Queue>
int animate(frame_state &frame, widget_id id, const rect &value_box,
            std::size_t option_count, dropdown_state &state, Queue &&queued) {
    if (option_count == 0) {
        return -1;
    }

    clamp_selected(state, option_count);

    if (state.open && frame.mouse_pressed && !value_box.contains(frame.mouse) &&
        !engine::ui::dropdown_panel_box(frame, value_box, option_count,
                                        frame.state(id).reveal)
             .contains(frame.mouse)) {
        state.open = false;
        frame.popups.push_back([&frame] { frame.pressed_id = 0; });
    }

    const float reveal = dropdown_reveal(frame, id, state.open);
    int picked = -1;

    if (state.open && reveal >= 1.0F) {
        picked =
            engine::ui::dropdown_panel_pick(frame, id, value_box, option_count);

        if (picked >= 0) {
            state.selected = picked;
            state.open = false;
        }
    }

    if (reveal > 0.0F) {
        std::forward<Queue>(queued)(reveal);
    }

    return picked;
}

void field_value(frame_state &frame, widget_id id, const rect &value_box,
                 std::string_view shown, dropdown_state &state, bool enabled,
                 float opacity);
} // namespace dropdown_detail

/** Queues the option panel of a dropdown from options the caller keeps alive
    between frames; sharing them avoids copying the whole list into the popup
    on every frame the panel is open. */
int dropdown_animated(
    frame_state &frame, widget_id id, const rect &value_box,
    const std::shared_ptr<const std::vector<std::string>> &options,
    dropdown_state &state, float opacity = 1.0F);

/** The panel draws after the caller returned, so a borrowed list is copied into
    the popup and needs no lifetime of its own; the copy happens only on a frame
    the panel is visible, never on an idle frame. */
int dropdown_animated(frame_state &frame, widget_id id, const rect &value_box,
                      const std::vector<std::string> &options,
                      dropdown_state &state, float opacity = 1.0F);

/** Draws a dropdown value button whose option panel is queued as a popup. */
void dropdown_field(
    frame_state &frame, widget_id id, const rect &value_box,
    const std::shared_ptr<const std::vector<std::string>> &options,
    dropdown_state &state, const std::function<void(int)> &on_pick,
    bool enabled = true, float opacity = 1.0F);

void dropdown_field(frame_state &frame, widget_id id, const rect &value_box,
                    const std::vector<std::string> &options,
                    dropdown_state &state,
                    const std::function<void(int)> &on_pick,
                    bool enabled = true, float opacity = 1.0F);

/** Draws a modal panel with its title bar and returns the area its content
    starts in; the first row begins one `row_gap` below the returned top. */
rect dialog_panel(frame_state &frame, const rect &box, std::string_view title,
                  float opacity = 1.0F);

enum class dialog_action : std::uint8_t { None, Confirm, Cancel };

/** The footer's two labels; bundled because swapping confirm and cancel at a
    call site still compiles and silently inverts the dialog's meaning. */
struct dialog_labels {
    std::string_view confirm;
    std::string_view cancel;
};

/** The footer buttons' look: accent, enabled gate and fade. */
struct dialog_look {
    bool confirm_primary = false;
    bool confirm_enabled = true;
    float opacity = 1.0F;
};

/** The footer look of a dialog with no custom accent or fade. */
inline constexpr dialog_look default_dialog_look{};

/** Draws the confirm and cancel buttons of a dialog footer, confirm first. A
    popup drawn over a screen that uses the same footer takes its own widget
   ids: sharing them would reuse the hidden footer's press animation and let it
   eat the popup's click first. */
dialog_action dialog_footer(frame_state &frame, const rect &area,
                            dialog_labels labels,
                            dialog_look look = default_dialog_look,
                            widget_id confirm_id = widget_key("dialog-confirm"),
                            widget_id cancel_id = widget_key("dialog-cancel"));

/** Whether a footer resolved to confirm, counting Enter as confirm. */
bool dialog_confirmed(frame_state &frame, bool confirm_button);

/** Whether a footer resolved to cancel, counting Escape and Android Back as
    cancel. */
bool dialog_cancelled(frame_state &frame, bool cancel_button);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_FORM_H
