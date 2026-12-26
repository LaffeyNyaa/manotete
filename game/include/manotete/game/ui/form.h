#ifndef MANOTETE_GAME_UI_FORM_H
#define MANOTETE_GAME_UI_FORM_H

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/form_types.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_id;
using engine::ui::widget_key;

/// The localized reason a rename was rejected, ready for the error dialog or
/// an inline message.
std::string rename_error_text(std::string_view reason, std::string_view name);

inline constexpr float row_gap = 12.0F;

inline constexpr float section_height = 26.0F;

inline constexpr float dialog_padding = 20.0F;
inline constexpr float dialog_title_height = 27.0F;

inline constexpr float dialog_title_padding = 10.0F;

inline constexpr float dialog_content_top =
    dialog_padding + dialog_title_height + dialog_title_padding +
    (engine::ui::theme::stroke * 2.0F);

/// Splits the row starting at `top`; `share` is the width part the label
/// takes up.
row_boxes split_row(const rect &area, float top, row_share share = {});

/// The box an image of `aspect` fills inside `box` without being cropped.
rect contain_box(const rect &box, float aspect);

struct form_helpers {
    /// Draws the row and reports whether a press flipped its value.
    static bool toggle_row(frame &frame, const row_boxes &row,
                           const toggle_row_look &look);

    static void section_title(frame &frame, const rect &area, float top,
                              std::string_view text);

    /// Draws one single line of text vertically centered in `box`, shortened
    /// with an ellipsis when it is wider than the box, so a long value yields
    /// to the controls stacked at the row's right edge instead of sliding under
    /// them.
    static void
    elided_label(frame &frame, const rect &box, std::string_view text, int size,
                 const engine::ui::color &tint,
                 engine::ui::text_align align = engine::ui::text_align::Left);

    static engine::ui::text_input_result
    password_field(frame &frame, widget_id id, const rect &box,
                   std::string &text, std::size_t max_length = 0,
                   float opacity = 1.0F);

    /// Advances the open animation and returns the reveal, 0 closed to 1 open.
    static float dropdown_reveal(frame &frame, widget_id id, bool open);

    /// Queues the option panel of a dropdown from options the caller keeps
    /// alive between frames; sharing them avoids copying the whole list into
    /// the popup on every frame the panel is open.
    static std::optional<std::size_t> dropdown_animated(
        frame &frame, widget_id id, const rect &value_box,
        const std::shared_ptr<const std::vector<std::string>> &options,
        dropdown_state &state, float opacity = 1.0F);

    /// The panel draws after the caller returned, so a borrowed list is copied
    /// into the popup and needs no lifetime of its own; the copy happens only
    /// on a frame the panel is visible, never on an idle frame.
    static std::optional<std::size_t>
    dropdown_animated(frame &frame, widget_id id, const rect &value_box,
                      const std::vector<std::string> &options,
                      dropdown_state &state, float opacity = 1.0F);

    /// Draws a dropdown value button whose option panel is queued as a popup.
    static void dropdown_field(
        frame &frame, widget_id id, const rect &value_box,
        const std::shared_ptr<const std::vector<std::string>> &options,
        dropdown_state &state, const std::function<void(int)> &on_pick,
        bool enabled = true, float opacity = 1.0F);

    static void dropdown_field(frame &frame, widget_id id,
                               const rect &value_box,
                               const std::vector<std::string> &options,
                               dropdown_state &state,
                               const std::function<void(int)> &on_pick,
                               bool enabled = true, float opacity = 1.0F);

    /// The full field: `covered` blocks the controls the open panel covers for
    /// as long as the caller's panel scope lives, and `look` carries the custom
    /// label, the interleaved drawing, the enabled gate and the fade.
    static void dropdown_field(
        frame &frame, widget_id id, const rect &value_box,
        const std::shared_ptr<const std::vector<std::string>> &options,
        dropdown_state &state, const std::function<void(int)> &on_pick,
        panel_block *covered, const dropdown_look &look);

    /// A list the caller rebuilt this frame: borrowed for the call and copied
    /// into the popup only on a frame the panel is visible, never on an idle
    /// frame.
    static void dropdown_field(frame &frame, widget_id id,
                               const rect &value_box,
                               const std::vector<std::string> &options,
                               dropdown_state &state,
                               const std::function<void(int)> &on_pick,
                               panel_block *covered, const dropdown_look &look);

    /// Resolves the option list only on a frame the panel shows, so an idle
    /// frame builds no option strings; the button then needs `look.shown` for
    /// its label.
    static void dropdown_field(
        frame &frame, widget_id id, const rect &value_box,
        std::function<std::shared_ptr<const std::vector<std::string>>()> source,
        dropdown_state &state, const std::function<void(int)> &on_pick,
        panel_block *covered, const dropdown_look &look);

    /// Draws a modal panel with its title bar and returns the area its content
    /// starts in; the first row begins one `row_gap` below the returned top.
    static rect dialog_panel(frame &frame, const rect &box,
                             std::string_view title, float opacity = 1.0F);

    /// Draws the confirm and cancel buttons of a dialog footer, confirm first.
    /// A popup drawn over a screen that uses the same footer takes its own
    /// widget ids: sharing them would reuse the hidden footer's press animation
    /// and let it eat the popup's click first.
    static dialog_action
    dialog_footer(frame &frame, const rect &area, dialog_labels labels,
                  dialog_look look = default_dialog_look,
                  widget_id confirm_id = widget_key("dialog-confirm"),
                  widget_id cancel_id = widget_key("dialog-cancel"));

    /// Whether a footer resolved to confirm, counting Enter as confirm.
    static bool dialog_confirmed(frame &frame, bool confirm_button);

    /// Whether a footer resolved to cancel, counting Escape and Android Back as
    /// cancel.
    static bool dialog_cancelled(frame &frame, bool cancel_button);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_FORM_H
