#ifndef MANOTETE_GAME_UI_ONLINE_MODAL_FADE_H
#define MANOTETE_GAME_UI_ONLINE_MODAL_FADE_H

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/online_api_dialog_types.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;

/// Keeps the fades of the online configuration and cloned voice dialogs, and
/// releases what a dialog held once its fade out ended.
struct online_modal_fade {
    /// Advances the fade of one configuration modal towards what its open and
    /// closing flags ask for.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param modal Modal state whose fade is advanced.
    static void advance(frame &frame, online_config_modal &modal);

    /// Advances the fade of the cloned voice modal and of its delete
    /// confirmation.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param modal Modal state whose fades are advanced.
    static void advance(frame &frame, online_voices_modal &modal);

    /// Releases the state a configuration modal held once its fade out ended;
    /// since only this function clears `open`, a finished fade out is detected
    /// by `closing` alone.
    /// @param modal Modal state whose fade and result are advanced.
    static void release(online_config_modal &modal);

    /// Marks every queued operation unwanted, so a result that outlives its
    /// list never applies to a later opening.
    /// @param modal Modal state whose fade and result are advanced.
    static void cancel_jobs(online_voices_modal &modal);

    /// Releases the state a cloned voice modal held once its fade out ended;
    /// since only this function clears `open`, a finished fade out is detected
    /// by `closing` alone.
    /// @param modal Modal state whose fade and result are advanced.
    static void release(online_voices_modal &modal);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_ONLINE_MODAL_FADE_H
