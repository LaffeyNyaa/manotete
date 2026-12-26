#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_PREVIEW_FLOW_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_PREVIEW_FLOW_H

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
struct script_state;

namespace detail {
/// Ends a script preview the same way both callers need it: the mask closes
/// over the still-playing stage before anything is dropped, and the content
/// only leaves once the frame is fully black.
class script_edit_preview_flow {
  public:
    /// Starts closing the preview behind the black mask instead of dropping it
    /// at once, so the editor never flashes the previewed stage.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Mutable state updated during the call.
    static void begin_preview_closing(core::game &game, script_state &state);

    /// Drops everything the preview put on the stage, so the editor shows its
    /// own content again.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Mutable state updated during the call.
    static void finish_preview_content(core::game &game, script_state &state);
};
} // namespace detail
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_PREVIEW_FLOW_H
