#ifndef MANOTETE_GAME_UI_SCRIPT_ADD_DIALOG_H
#define MANOTETE_GAME_UI_SCRIPT_ADD_DIALOG_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui::detail {
/// The script window's add dialog: the library dropdown it picks one of the
/// operator's own scripts from, and the state the room's answer leaves behind.
/// The library is rebuilt on the frame the dialog opens, because the room's
/// library cannot change while the room exists.
class script_add_dialog {
  public:
    /// Rebuilds the library options when the dialog has none yet and preselects
    /// the first one, so the dropdown never opens on a blank choice.
    /// @param state Play screen state whose library options are filled.
    /// @param driver Room driver whose library the options come from.
    /// @throws std::bad_alloc when the option list or its strings grow.
    static void refresh_library_options(play_view &state,
                                        play::room_driver &driver);

    /// Draws the library dropdown row, or the localized empty hint while the
    /// library holds no script at all.
    /// @param frame Current UI frame whose surface draws the widget.
    /// @param state Play screen state whose pick is read and written.
    /// @param dropdown_row Box the dropdown occupies.
    /// @param ready True when the row may react to a press.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when measuring or drawing the label allocates.
    static void draw_library_row(frame &frame, play_view &state,
                                 const rect &dropdown_row, bool ready,
                                 float opacity);

    /// Applies the footer's answer: Confirm asks the room for the chosen script
    /// and clears the dialog's transient state, Cancel only clears it.
    /// @param frame Current UI frame whose footer reports the answer.
    /// @param state Play screen state the call clears and updates.
    /// @param driver Room driver that receives the add request.
    /// @param action The footer action the player took.
    /// @param ready True when the dialog accepts the answer this frame.
    /// @param addable True when a library script is chosen.
    /// @throws std::bad_alloc when clearing or assigning the strings allocates.
    static void apply_add_result(frame &frame, play_view &state,
                                 play::room_driver &driver,
                                 dialog_action action, bool ready,
                                 bool addable);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SCRIPT_ADD_DIALOG_H
