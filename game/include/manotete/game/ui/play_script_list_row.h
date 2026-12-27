#ifndef MANOTETE_GAME_UI_PLAY_SCRIPT_LIST_ROW_H
#define MANOTETE_GAME_UI_PLAY_SCRIPT_LIST_ROW_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_id;

/// One selectable row of the play-script window's library list: its name on the
/// left, its status on the right and the click it reports, painted the way the
/// game's lists paint a row.
class play_script_list_row {
  public:
    /// The texts of one selectable script row, bundled so a name can never be
    /// drawn in the status slot.
    struct script_row_texts {
        std::string_view name;
        std::string_view status;
    };

    /// Paints one row and reports the press.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param id Widget identifier carrying pressed state across frames.
    /// @param box Rectangle the widget occupies in logical pixels.
    /// @param texts The row's name and status.
    /// @param enabled True when the control accepts input.
    /// @param selected True when the row reads as the list's selection.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @return True when the row was pressed this frame.
    /// @throws std::bad_alloc when drawing allocates cached text.
    static bool draw(frame &frame, const widget_id &id, const rect &box,
                     const script_row_texts &texts, bool enabled, bool selected,
                     float opacity);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_SCRIPT_LIST_ROW_H
