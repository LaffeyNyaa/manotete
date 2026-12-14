#ifndef MANOTETE_GAME_UI_SCRIPT_VOICE_RULES_H
#define MANOTETE_GAME_UI_SCRIPT_VOICE_RULES_H

#include <string_view>

namespace manotete::game::ui::script_voice {
/** Whether a dialogue line can produce a voice. Pure so the editor's generate
    buttons and the batch queue share one rule, and a batch's progress never
    counts a line that cannot be synthesized. `spoken_text` is the text that
    would be synthesized; surrounding whitespace does not make it valid. */
bool line_generatable(bool has_voice, bool speaker_has_sample,
                      std::string_view spoken_text);
} // namespace manotete::game::ui::script_voice

#endif // MANOTETE_GAME_UI_SCRIPT_VOICE_RULES_H
