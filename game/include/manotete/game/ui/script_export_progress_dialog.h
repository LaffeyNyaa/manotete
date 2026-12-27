#ifndef MANOTETE_GAME_UI_SCRIPT_EXPORT_PROGRESS_DIALOG_H
#define MANOTETE_GAME_UI_SCRIPT_EXPORT_PROGRESS_DIALOG_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export_job.h"

namespace manotete::game::ui::script_export {
/// The bar of the progress dialog with its fade; the engine bar owns the track,
/// fill and label, so this binds the dialog's look to it and hands over the
/// localized percentage the export dialog shows.
class script_export_progress_dialog {
  public:
    /// How far the export has filled the bar and how visible the bar is; one
    /// struct so the two floats cannot trade places.
    struct bar_fade {
        float fraction = 0.0F;
        float opacity = 0.0F;
    };

    /// The phase the job reports and whether it is one the dialog lingers on
    /// before it fades out.
    struct progress_state {
        video::export_phase phase;
        bool terminal;
    };

    /// Draws the bar at one fraction and opacity.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param box Bar rectangle the track and the fill occupy.
    /// @param fade Monotonic fraction and clamped opacity.
    static void draw_bar(engine::ui::frame &frame, const engine::ui::rect &box,
                         const bar_fade &fade);

    /// Advances the dialog's fade and the bar's monotonic fraction.
    /// @param session Session owning the connection and its peer state.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @return Phase the job reports and whether the dialog lingers on it.
    static progress_state sync(video_export_session &session,
                               engine::ui::frame &frame);

    /// Keeps one title for the whole fade out of a terminal state.
    /// @param session Session owning the connection and its peer state.
    /// @param phase Phase the job currently reports.
    /// @param terminal True when the dialog is fading a finished job out.
    static void sync_title(video_export_session &session,
                           video::export_phase phase, bool terminal);

    /// Draws the cancel button and gates input until the job ends.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param session Session owning the connection and its peer state.
    /// @param footer Footer rectangle the button row fills.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @param terminal True when the dialog is fading a finished job out.
    static void draw_cancel(engine::ui::frame &frame,
                            video_export_session &session,
                            const engine::ui::rect &footer, float opacity,
                            bool terminal);
};
} // namespace manotete::game::ui::script_export

#endif // MANOTETE_GAME_UI_SCRIPT_EXPORT_PROGRESS_DIALOG_H
