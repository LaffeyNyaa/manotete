#ifndef MANOTETE_GAME_UI_SCRIPT_VOICE_H
#define MANOTETE_GAME_UI_SCRIPT_VOICE_H

#include <cstddef>

#include "manotete/game/core/state.h"

namespace manotete::game::ui::script_voice {
/** Addresses one line of the current script: the scene it sits in and the line
    index inside it. A struct so the two indices cannot trade places. */
struct script_line_target {
    std::size_t scene_index = 0;
    std::size_t line_index = 0;
};

/** Generates and stores the voice of one line; runs asynchronously. */
void generate(core::state &game, const script_line_target &target);

/** Generates every line that can produce a voice: no stored voice yet, a
    speaker with a voice sample, and non-blank text. */
void generate_all(core::state &game);

/** Whether one line can produce a voice, so the editor can enable its generate
    controls consistently with what generate_all queues. */
bool generatable(const core::state &game, const script_line_target &target);

/** Whether the current script holds at least one generatable line. */
bool any_generatable(const core::state &game);

/** Removes the stored voice file of one line. */
void remove(core::state &game, const script_line_target &target);

/** Polls background jobs and updates the editor status. */
void update(core::state &game);

/** Cancels pending work, used when leaving the editor. */
void cancel(core::state &game);
} // namespace manotete::game::ui::script_voice

#endif // MANOTETE_GAME_UI_SCRIPT_VOICE_H
