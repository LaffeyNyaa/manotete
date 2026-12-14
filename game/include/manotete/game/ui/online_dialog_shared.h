#ifndef MANOTETE_GAME_UI_ONLINE_DIALOG_SHARED_H
#define MANOTETE_GAME_UI_ONLINE_DIALOG_SHARED_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/online_config_fields.h"

namespace manotete::game::ui {
/** The configuration modal of `dialog`; the two stages differ only in which
    draft they edit. */
online_config_modal &config_modal(online_api_state &state,
                                  online_config_dialog dialog);

const online_config_modal &config_modal(const online_api_state &state,
                                        online_config_dialog dialog);

/** The field view of the cloned voice modal `screen` owns. */
online_config_fields::voices voices_of(online_api_state &state,
                                       std::string_view screen);

/** Whether a modal shows fully and accepts input; its fade out counts as no
    input at once, before its fade reaches zero. */
bool settled(const online_config_modal &modal);

bool settled(const online_voices_modal &modal);

/** Starts fading out a modal; its state is released once the fade ends. */
void begin_close(online_config_modal &modal);

void begin_close(online_voices_modal &modal);

/** Closes the configuration modal of `dialog` together with the cloned voice
    window it may have opened. */
void begin_close_config(online_api_state &state, online_config_dialog dialog);

/** Draws the configuration modal of `dialog` as a popup; `voices_screen` tags
    the voice operations of this screen. */
void draw_config_window(engine::ui::frame_state &frame, core::state &game,
                        online_api_state &state, online_config_dialog dialog,
                        std::string_view voices_screen);

/** Draws the cloned voice modal as a popup. */
void draw_voices_window(engine::ui::frame_state &frame, core::state &game,
                        online_api_state &state,
                        std::string_view voices_screen);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ONLINE_DIALOG_SHARED_H
