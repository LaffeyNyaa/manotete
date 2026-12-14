#ifndef MANOTETE_GAME_UI_SCRIPT_VOICE_ELIGIBILITY_H
#define MANOTETE_GAME_UI_SCRIPT_VOICE_ELIGIBILITY_H

#include <cstddef>

namespace manotete::game::core {
struct state;
}

namespace manotete::game::data {
struct character;
struct script_document;
struct script_line;
} // namespace manotete::game::data

namespace manotete::game::ui::script_voice {
/** The script index the editor currently works on, falling back to the editor's
    own index while no view is open. */
std::size_t current_script(const core::state &game);

/** The script the editor works on; null when there is no such document. */
const data::script_document *active_script(const core::state &game);

/** The character that speaks `line`: its explicit speaker, else the first actor
    it is staged with; null when that character is missing. */
const data::character *speaker_character(const core::state &game,
                                         const data::script_line &line);

/** Resolves the speaker and its sample so the pure rule can decide, keeping the
    editor buttons and the batch queue on one definition of eligibility. */
bool line_can_generate(const core::state &game, const data::script_line &line);
} // namespace manotete::game::ui::script_voice

#endif // MANOTETE_GAME_UI_SCRIPT_VOICE_ELIGIBILITY_H
