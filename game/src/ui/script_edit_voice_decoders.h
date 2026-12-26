#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_VOICE_DECODERS_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_VOICE_DECODERS_H

namespace manotete::engine::core {
class background_task_set;
}

namespace manotete::game::ui {
struct script_state;

namespace detail {
/// The decode threads behind a script editor's voice preview, created on first
/// use and owned by its state, so closing the editor joins whatever still
/// decodes instead of leaving the thread detached.
class script_edit_voice_decoders {
  public:
    /// The decoders of `state`, created on first use.
    /// @param state Mutable state updated during the call.
    /// @return Borrowed result, or nullptr when none is available.
    /// @throws std::bad_alloc when allocating state or buffers.
    static engine::core::background_task_set &of(script_state &state);
};
} // namespace detail
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_VOICE_DECODERS_H
