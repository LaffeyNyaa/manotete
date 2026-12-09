#include "manotete/game/ui/script_voice_rules.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/inference/bridge.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/text/language.h"
#include "manotete/game/ui/script_voice.h"
#include "manotete/game/ui/script_voice_eligibility.h"
#include "manotete/game/ui/script_voice_plan.h"

namespace manotete::game::ui::script_voice {

namespace {

/** Whether `value` is ASCII whitespace; a line made only of it has nothing to
    synthesize. */
bool blank(char value) {
    return value == ' ' || value == '\t' || value == '\n' || value == '\r' ||
           value == '\f' || value == '\v';
}

const data::character *find_character(const data::store &data,
                                      const std::string &id) {
    for (const data::character &character : data.characters()) {
        if (character.id == id) {
            return &character;
        }
    }

    return nullptr;
}

std::string speaker_of(const data::script_line &line) {
    if (!line.speaker.empty() || line.actors.empty()) {
        return line.speaker;
    }

    return line.actors.front().character_id;
}

} // namespace

std::size_t current_script(const core::state &game) {
    std::size_t index = game.script_editor.script_index;

    if (game.script_view != nullptr &&
        game.script_view->synced_script != SIZE_MAX) {
        index = game.script_view->synced_script;
    }

    return index;
}

const data::script_document *active_script(const core::state &game) {
    if (game.data == nullptr) {
        return nullptr;
    }

    const std::size_t index = current_script(game);

    if (index >= game.data->scripts().size()) {
        return nullptr;
    }

    return &game.data->scripts()[index];
}

const data::character *speaker_character(const core::state &game,
                                         const data::script_line &line) {
    if (game.data == nullptr) {
        return nullptr;
    }

    return find_character(*game.data, speaker_of(line));
}

bool line_can_generate(const core::state &game, const data::script_line &line) {
    const data::character *character = speaker_character(game, line);

    return line_generatable(
        !line.voice.empty() || line.voice_ready,
        character != nullptr &&
            assets::voice_source_available(
                game.settings.online_tts || !game.inference_available,
                game.settings.online_tts_provider, character->voice,
                character->fish_audio_voice),
        line.text);
}

speech_plan plan_speech(const data::character &speaker, std::string_view text) {
    speech_plan plan;
    const std::string sniffed{text::guess_language(text)};
    const data::tts_language language = speaker.speech_language;

    if (language > data::tts_language::Original &&
        language < data::tts_language::Count) {
        const char *code = data::tts_code(language);

        if (code != nullptr && sniffed != code) {
            const char *name = data::tts_name(language);

            plan.language = code;
            plan.target_language = name != nullptr ? name : code;

            for (const data::term &term : speaker.terms) {
                if (!term.source.empty() &&
                    text.find(term.source) != std::string_view::npos) {
                    plan.terms.push_back(
                        engine::inference::term{term.source, term.target});
                }
            }

            return plan;
        }
    }

    plan.language = sniffed;
    return plan;
}

bool line_generatable(bool has_voice, bool speaker_has_sample,
                      std::string_view spoken_text) {
    if (has_voice || !speaker_has_sample) {
        return false;
    }

    for (char value : spoken_text) {
        if (!blank(value)) {
            return true;
        }
    }

    return false;
}

bool generatable(const core::state &game, std::size_t scene_index,
                 std::size_t line_index) {
    const data::script_document *script = active_script(game);

    if (script == nullptr || scene_index >= script->scenes.size()) {
        return false;
    }

    const std::vector<data::script_line> &lines =
        script->scenes[scene_index].lines;

    if (line_index >= lines.size()) {
        return false;
    }

    return line_can_generate(game, lines[line_index]);
}

bool any_generatable(const core::state &game) {
    const data::script_document *script = active_script(game);

    if (script == nullptr) {
        return false;
    }

    for (const data::script_scene_entry &scene : script->scenes) {
        for (const data::script_line &line : scene.lines) {
            if (line_can_generate(game, line)) {
                return true;
            }
        }
    }

    return false;
}

} // namespace manotete::game::ui::script_voice
