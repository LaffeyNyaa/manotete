#ifndef MANOTETE_GAME_UI_PLAY_DIALOG_CHAT_ROW_H
#define MANOTETE_GAME_UI_PLAY_DIALOG_CHAT_ROW_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::play {
struct room;
}

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::rect;

/// The input row of the dialog box: which of its optional switches the room can
/// offer the local player, and the small annotation under a line whose voice
/// was synthesized.
class play_dialog_chat_row {
  public:
    /// Whether the served speech model accepts a tone prompt for the local
    /// player. The capability belongs to the room because the host checked the
    /// configured model, while the player still needs a voice source that model
    /// accepts.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param room Room state providing players, roles and history.
    /// @return True when the tone switch may be shown.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool tone_available(core::game &game, const play::room &room);

    /// Whether the local player can send a preset: the switch needs a played,
    /// loaded character that carries presets, and a driver that sends room
    /// messages, so observers and replays never show it.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param room Room state providing players, roles and history.
    /// @return True when the preset switch may be shown.
    static bool preset_available(core::game &game, const play::room &room);

    /// Paints the AI annotation as its own small line and shrinks the text area
    /// so the note never covers the utterance.
    /// @param room Room state providing players, roles and history.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param text_bottom Bottom edge of the text, moved up by the note.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_voice_notice(const play::room &room, frame &frame,
                                  const rect &content, float &text_bottom);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_PLAY_DIALOG_CHAT_ROW_H
