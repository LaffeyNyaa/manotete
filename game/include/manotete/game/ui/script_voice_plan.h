#ifndef MANOTETE_GAME_UI_SCRIPT_VOICE_PLAN_H
#define MANOTETE_GAME_UI_SCRIPT_VOICE_PLAN_H

#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/inference/bridge.h"

namespace manotete::game::data {
struct character;
} // namespace manotete::game::data

namespace manotete::game::ui::script_voice {
/// How one line reaches the synthesizer: the language to synthesize in and,
/// when the speaker is configured for another language than the text itself
/// suggests, the translation target with the speaker's terms that occur in the
/// line.
struct speech_plan {
    std::string language;
    std::string target_language;
    std::vector<engine::inference::term> terms;
};

/// Decides the speech plan of `text` spoken by `speaker`; pure so a worker job
/// carries its whole plan and never reads the store again.
/// @throws std::bad_alloc when building the speech plan allocates.
speech_plan plan_speech(const data::character &speaker, std::string_view text);
} // namespace manotete::game::ui::script_voice

#endif // MANOTETE_GAME_UI_SCRIPT_VOICE_PLAN_H
