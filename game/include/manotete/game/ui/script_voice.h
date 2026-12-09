#pragma once

#include <cstddef>

#include "manotete/game/core/state.h"

namespace manotete::game::ui::script_voice {

/** Generates and stores the voice of one line; runs asynchronously. */
void generate(core::state &game, std::size_t scene_index,
              std::size_t line_index);

/** Generates every line that can produce a voice: no stored voice yet, a
    speaker with a voice sample, and non-blank text. */
void generate_all(core::state &game);

/** Whether one line can produce a voice, so the editor can enable its generate
    controls consistently with what generate_all queues. */
bool generatable(const core::state &game, std::size_t scene_index,
                 std::size_t line_index);

/** Whether the current script holds at least one generatable line. */
bool any_generatable(const core::state &game);

/** Removes the stored voice file of one line. */
void remove(core::state &game, std::size_t scene_index, std::size_t line_index);

/** Polls background jobs and updates the editor status. */
void update(core::state &game);

/** Cancels pending work, used when leaving the editor. */
void cancel(core::state &game);

} // namespace manotete::game::ui::script_voice
