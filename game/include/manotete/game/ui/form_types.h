#ifndef MANOTETE_GAME_UI_FORM_TYPES_H
#define MANOTETE_GAME_UI_FORM_TYPES_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
using engine::ui::rect;
using engine::ui::widget_id;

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
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_FORM_TYPES_H
