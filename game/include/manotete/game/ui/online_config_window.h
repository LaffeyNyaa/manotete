#ifndef MANOTETE_GAME_UI_ONLINE_CONFIG_WINDOW_H
#define MANOTETE_GAME_UI_ONLINE_CONFIG_WINDOW_H

#include <string>
#include <string_view>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/form_types.h"
#include "manotete/game/ui/online_api_dialog_types.h"
#include "manotete/game/ui/online_config_fields.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui::detail {
/// The online configuration dialog: the provider/model/key form, the cloned
/// voice button, and the result it writes back into the settings.
class online_config_window {
  public:
    /// Opens the cloned-voice window for `key` and reloads its list.
    /// @param game Game whose lobby view queues the reload.
    /// @param state Mutable state updated during the call.
    /// @param key Resolved API key whose voices are listed.
    /// @param screen Borrowed UTF-8 text; must outlive the call.
    /// @throws std::bad_alloc when the reload request allocates.
    static void open_voices(core::game &game, online_api_state &state,
                            const std::string &key, std::string_view screen);

    /// Draws the modal as a deferred popup over the dialog beneath it.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Mutable state updated during the call.
    /// @param dialog Borrowed online_config_dialog supplied by the caller.
    /// @param screen Borrowed UTF-8 text; must outlive the call.
    /// @param height Total popup height in logical pixels.
    /// @param tts Whether the dialog configures the speech stage.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_popup(engine::ui::frame &frame, core::game &game,
                           online_api_state &state, online_config_dialog dialog,
                           std::string_view screen, float height, bool tts);

  private:
    static void draw_voices_button(core::game &game, engine::ui::frame &frame,
                                   online_api_state &state,
                                   const online_config_modal &modal,
                                   const engine::ui::rect &box, float opacity,
                                   std::string_view screen);

    static bool finish_config(core::game &game, engine::ui::frame &frame,
                              online_api_state &state,
                              online_config_modal &modal,
                              online_config_dialog dialog,
                              dialog_action action);

    static online_config_fields::labels labels_of(online_api_state &state);

    static online_config_fields::form form_of(online_api_state &state,
                                              online_config_dialog dialog);

    static engine::ui::rect voices_button_box(engine::ui::frame &frame,
                                              const engine::ui::rect &content,
                                              float top, float &model_trailing);

    static void take_key_focus(engine::ui::frame &frame,
                               online_config_modal &modal,
                               online_config_fields::stage which);

    static dialog_action draw_form_and_footer(
        engine::ui::frame &frame, core::game &game, online_api_state &state,
        online_config_modal &modal, online_config_dialog dialog,
        const online_config_fields::labels &options,
        const online_config_fields::form &value,
        const engine::ui::rect &content, float top, float &model_trailing,
        float opacity, std::string_view screen);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_ONLINE_CONFIG_WINDOW_H
