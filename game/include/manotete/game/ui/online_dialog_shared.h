#ifndef MANOTETE_GAME_UI_ONLINE_DIALOG_SHARED_H
#define MANOTETE_GAME_UI_ONLINE_DIALOG_SHARED_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/online_config_fields.h"

namespace manotete::game::ui {
const online_config_modal &config_modal(const online_api_state &state,
                                        online_config_dialog dialog);

/// Whether a modal shows fully and accepts input; its fade out counts as no
/// input at once, before its fade reaches zero.
bool settled(const online_config_modal &modal);

bool settled(const online_voices_modal &modal);

struct online_dialog_shared_helpers {
    /// The configuration modal of `dialog`; the two stages differ only in which
    /// draft they edit.
    static online_config_modal &config_modal(online_api_state &state,
                                             online_config_dialog dialog);

    /// The field view of the cloned voice modal `screen` owns.
    static online_config_fields::voices voices_of(online_api_state &state,
                                                  std::string_view screen);

    /// Starts fading out a modal; its state is released once the fade ends.
    static void begin_close(online_config_modal &modal);

    static void begin_close(online_voices_modal &modal);

    /// Closes the configuration modal of `dialog` together with the cloned
    /// voice window it may have opened.
    static void begin_close_config(online_api_state &state,
                                   online_config_dialog dialog);

    /// Draws the configuration modal of `dialog` as a popup; `voices_screen`
    /// tags the voice operations of this screen.
    static void draw_config_window(engine::ui::frame &frame, core::game &game,
                                   online_api_state &state,
                                   online_config_dialog dialog,
                                   std::string_view voices_screen);

    /// Draws the cloned voice modal as a popup.
    static void draw_voices_window(engine::ui::frame &frame, core::game &game,
                                   online_api_state &state,
                                   std::string_view voices_screen);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ONLINE_DIALOG_SHARED_H
