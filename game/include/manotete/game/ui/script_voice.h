#ifndef MANOTETE_GAME_UI_SCRIPT_VOICE_H
#define MANOTETE_GAME_UI_SCRIPT_VOICE_H

#include <cstddef>

#include "manotete/game/core/game.h"

namespace manotete::game::ui::script_voice {
/// Addresses one line of the current script: the scene it sits in and the line
/// index inside it. A struct so the two indices cannot trade places.
struct script_line_target {
    std::size_t scene_index = 0;
    std::size_t line_index = 0;
};

/// Whether one line can produce a voice, so the editor can enable its generate
/// controls consistently with what generate_all queues.
bool generatable(const core::game &game, const script_line_target &target);

/// Whether the current script holds at least one generatable line.
bool any_generatable(const core::game &game);
} // namespace manotete::game::ui::script_voice

#endif // MANOTETE_GAME_UI_SCRIPT_VOICE_H
