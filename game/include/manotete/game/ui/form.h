#ifndef MANOTETE_GAME_UI_FORM_H
#define MANOTETE_GAME_UI_FORM_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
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

/// What committing a renamed field needs: the edit buffer, the stored name
/// and id it is compared against, the title the error dialog carries, and the
/// callbacks that perform the rename and follow up after it succeeded.
struct rename_commit {
    std::span<char> buffer;
    std::span<char> inline_message;
    std::string_view stored;
    std::string_view stored_name;
    std::string_view stored_id;
    std::string_view title_key;
    std::function<std::string_view(std::string_view value)> rename;
    std::function<void(std::string_view old_id)> succeeded;
};

inline constexpr float row_gap = 12.0F;

inline constexpr float section_height = 26.0F;

inline constexpr float dialog_padding = 20.0F;
inline constexpr float dialog_title_height = 27.0F;

inline constexpr float dialog_title_padding = 10.0F;

inline constexpr float dialog_content_top =
    dialog_padding + dialog_title_height + dialog_title_padding +
    (engine::ui::theme::stroke * 2.0F);

struct row_boxes {
    rect label;
    rect control;
};

/// One full-width checkbox row: the label in the label column, a lit band that
/// toggles the value from a press anywhere on the row, and the checkbox in the
/// control column. The caller writes the returned toggle back and persists it,
/// because only the screen knows what saving the value means.
struct toggle_row_look {
    widget_id row_id = 0;
    widget_id box_id = 0;
    std::string_view label;
    bool value = false;
    bool enabled = true;
    float opacity = 1.0F;
    float caption_shift = 0.0F;
};

/// The label's width share of a row; its own type so a call can never swap it
/// with the row's `top` coordinate unnoticed.
struct row_share {
    float value = 0.34F;
};

/// Splits the row starting at `top`; `share` is the width part the label
/// takes up.
row_boxes split_row(const rect &area, float top, row_share share = {});

/// The box an image of `aspect` fills inside `box` without being cropped.
rect contain_box(const rect &box, float aspect);

struct dropdown_state {
    bool open = false;
    std::optional<std::size_t> selected;
};

/// Extra presentation of a dropdown field: a button label the caller owns and
/// its own drawing wedged between the button and the option panel. Bundled
/// because a call could otherwise hand the footer lambda to the label's slot
/// and still compile.
struct dropdown_look {
    /// The button's text for the selected option, used when a label differs
    /// from the option's own text or when the option list only exists on the
    /// frames the panel shows. Unset means the selected option's text.
    std::function<std::string_view(int)> shown;

    /// Runs after the button and the panel's input cover, before the panel.
    /// Returning false skips the panel phase this frame: a modal footer drawn
    /// here would otherwise hand its closing click to the panel, and a modal
    /// that is not ready must not animate the panel in at all.
    std::function<bool()> before_panel;

    bool enabled = true;
    float opacity = 1.0F;
};

enum class dialog_action : std::uint8_t { None, Confirm, Cancel };

/// The footer's two labels; bundled because swapping confirm and cancel at a
/// call site still compiles and silently inverts the dialog's meaning.
struct dialog_labels {
    std::string_view confirm;
    std::string_view cancel;
};

/// The footer buttons' look: primary emphasis, enabled gate and fade.
struct dialog_look {
    bool confirm_primary = false;

    /// Paints the confirm button as a destructive action, which outranks
    /// primary; the delete confirmations set it.
    bool confirm_danger = false;

    bool confirm_enabled = true;
    float opacity = 1.0F;
};

/// The footer look of a dialog with no custom emphasis or fade.
inline constexpr dialog_look default_dialog_look{};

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

struct dropdown_detail {
    /// Keeps a stored selection inside the option range, resetting it to the
    /// first option when it does not fit.
    static void clamp_selected(dropdown_state &state, std::size_t count);

    /// Shared animation and hit handling of a dropdown's option panel; `queued`
    /// runs only while the panel is visible, so the caller decides how its
    /// labels outlive this frame without copying them on every idle frame. It
    /// receives the reveal and whether the panel reappeared this frame, which
    /// the shared panel needs to drop a tint the previous visit left behind.
    template <typename queue_type>
    std::optional<std::size_t> static animate(frame &frame, widget_id id,
                                              const rect &value_box,
                                              std::size_t option_count,
                                              dropdown_state &state,
                                              queue_type &&queued) {
        if (option_count == 0) {
            return std::nullopt;
        }

        clamp_selected(state, option_count);

        if (state.open && frame.pointer().buttons().pressed &&
            !value_box.contains(frame.pointer().mouse()) &&
            !frame.dropdowns()
                 .dropdown_panel_box(value_box, option_count,
                                     frame.state(id).reveal)
                 .contains(frame.pointer().mouse())) {
            state.open = false;

            frame.deferred().queue_popup(
                [&frame] { frame.focus().set_pressed_id(0); });
        }

        const bool appear = frame.state(id).reveal <= 0.0F;

        const float reveal =
            form_helpers::dropdown_reveal(frame, id, state.open);

        std::optional<std::size_t> picked;

        if (state.open && reveal >= 1.0F) {
            const int hit = frame.dropdowns().dropdown_panel_pick(id, value_box,
                                                                  option_count);

            if (hit >= 0) {
                picked = static_cast<std::size_t>(hit);
                state.selected = picked;
                state.open = false;
            }
        }

        if (reveal > 0.0F) {
            std::forward<queue_type>(queued)(reveal, appear);
        }

        return picked;
    }

    static void field_value(frame &frame, widget_id id, const rect &value_box,
                            std::string_view shown, dropdown_state &state,
                            bool enabled, float opacity);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_FORM_H
