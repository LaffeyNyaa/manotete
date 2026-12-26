#ifndef MANOTETE_GAME_UI_SCRIPT_EXPORT_DIALOG_H
#define MANOTETE_GAME_UI_SCRIPT_EXPORT_DIALOG_H

#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/form_types.h"
#include "manotete/game/ui/panel_block.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
struct video_export_session;

namespace detail {
using engine::ui::frame;
using engine::ui::rect;

/// The video export settings dialog: it draws the resolution, frame rate and
/// path rows, asks before replacing an existing file, and starts the job whose
/// progress dialog then blocks the editor.
class script_export_dialog {
  public:
    /// The path a first export offers, under the user's video folder when the
    /// platform reports one.
    /// @param game Game services supplying state, settings and engine handles.
    /// @return The resulting text.
    /// @throws std::bad_alloc when allocating, formatting or logging.
    static std::string default_path(core::game &game);

    /// Fades the settings dialog out without touching a running job.
    /// @param session Session owning the connection and its peer state.
    static void dismiss_settings(video_export_session &session);

    /// Advances both fades every frame, even while the settings dialog is only
    /// fading out, so the overwrite prompt cannot outlive it.
    /// @param session Session owning the connection and its peer state.
    /// @param frame Current UI frame whose surface draws the widgets.
    static void advance_export_dialogs(video_export_session &session,
                                       frame &frame);

    /// Draws the resolution, frame rate and path rows of the settings dialog.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param session Session owning the connection and its peer state.
    /// @param block Panel block accumulating the drawn rows.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_setting_rows(frame &frame, core::game &game,
                                  video_export_session &session,
                                  panel_block &block, const rect &content,
                                  float opacity);

    /// The footer of the settings dialog; confirming asks first when the target
    /// file would be replaced.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param session Session owning the connection and its peer state.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::exception when a called operation fails or allocates.
    static void draw_settings_footer(core::game &game,
                                     video_export_session &session,
                                     frame &frame, const rect &content,
                                     float opacity);

    /// Confirms replacing the file the export would overwrite.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param session Session owning the connection and its peer state.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void draw_overwrite_prompt(core::game &game,
                                      video_export_session &session,
                                      frame &frame);

  private:
    /// The folder a default path is built under.
    /// @param game Game services supplying state, settings and engine handles.
    /// @return The resulting text.
    /// @throws std::bad_alloc when allocating, formatting or logging.
    static std::string export_root(core::game &game);

    /// Starts the job and cross-fades the settings dialog out against the
    /// progress dialog, which then blocks the editor until it fades out again.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param session Session owning the connection and its peer state.
    /// @throws std::bad_alloc when allocating, formatting or logging.
    static void start_export(core::game &game, video_export_session &session);

    /// Draws one labeled dropdown row of the settings dialog; the widget takes
    /// the dialog's opacity, so a fading dialog dims it and ignores its input.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param block Panel block accumulating the drawn rows.
    /// @param row Row rectangle in logical pixels.
    /// @param label_text Borrowed UTF-8 text; must outlive the call.
    /// @param options Read-only options borrowed for the call.
    /// @param id Widget identifier carrying pressed state across frames.
    /// @param choice Borrowed dropdown_state supplied by the caller.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_choice_row(frame &frame, panel_block &block,
                                const row_boxes &row,
                                std::string_view label_text,
                                const std::vector<std::string> &options,
                                engine::ui::widget_id id,
                                dropdown_state &choice, float opacity);

    /// Draws the path field and the button that opens the save dialog.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param control Rectangle the widget occupies in logical pixels.
    /// @param session Session owning the connection and its peer state.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_path_row(frame &frame, core::game &game,
                              const rect &control,
                              video_export_session &session, float opacity);
};
} // namespace detail
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_EXPORT_DIALOG_H
