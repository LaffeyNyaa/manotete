#ifndef MANOTETE_GAME_UI_ONLINE_VOICES_WINDOW_H
#define MANOTETE_GAME_UI_ONLINE_VOICES_WINDOW_H

#include <string_view>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/online_api_dialog_types.h"
#include "manotete/game/ui/online_config_fields_types.h"
#include "manotete/game/ui/online_voices_window_internal_types.h"

namespace manotete::engine::ui {
class frame;
} // namespace manotete::engine::ui

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui::detail {
/// The confirmation modal of deleting every cloned voice, drawn above the
/// voice list once its own fade has begun.
class online_voices_window {
  public:
    /// Draws the voices popup as a deferred overlay above the dialog.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game whose lobby view queues voice operations.
    /// @param state Mutable state updated during the call.
    /// @param screen Borrowed UTF-8 text; must outlive the call.
    /// @param size Total popup height and inner list height.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_popup(engine::ui::frame &frame, core::game &game,
                           online_api_state &state, std::string_view screen,
                           const voice_popup_size &size);

  private:
    static void
    draw_delete_all_button(engine::ui::frame &frame,
                           online_voices_modal &voices,
                           const online_config_fields::voices &voice_fields,
                           const engine::ui::rect &content, float opacity);

    static engine::ui::rect
    draw_list(engine::ui::frame &frame, core::game &game,
              const online_config_fields::voices &voice_fields,
              const engine::ui::rect &content, const voice_list_layout &layout,
              std::string_view screen);

    static void draw_cancel_button(engine::ui::frame &frame,
                                   online_voices_modal &voices,
                                   const engine::ui::rect &footer,
                                   float opacity);

    static void draw_delete_all_confirm(engine::ui::frame &frame,
                                        core::game &game,
                                        online_api_state &state,
                                        std::string_view screen,
                                        online_voices_modal &voices);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_ONLINE_VOICES_WINDOW_H
