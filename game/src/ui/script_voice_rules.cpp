#include "manotete/game/ui/script_voice_rules.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <ranges>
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
/// Whether `value` is ASCII whitespace; a line made only of it has nothing to
/// synthesize.
/// @param value Value read from the parsed structure without taking ownership.
/// @return True when the operation succeeded; false on refusal or failure.
bool blank(char value) {
    return value == ' ' || value == '\t' || value == '\n' || value == '\r' ||
           value == '\f' || value == '\v';
}

const data::character *find_character(const data::store &data,
                                      std::string_view id) {
    const auto found = std::ranges::find_if(
        data.characters(),
        [&id](const data::character &character) { return character.id == id; });

    return found != std::ranges::end(data.characters()) ? &*found : nullptr;
}

std::string speaker_of(const data::script_line &line) {
    if (!line.speaker.empty() || line.actors.empty()) {
        return line.speaker;
    }

    return line.actors.front().character_id;
}
} // namespace

std::size_t current_script(const core::game &game) {
    if (game.script_view() != nullptr &&
        game.script_view()->synced_script.has_value()) {
        return *game.script_view()->synced_script;
    }

    return game.script_editor().script_index;
}

const data::script_document *active_script(const core::game &game) {
    if (game.data() == nullptr) {
        return nullptr;
    }

    const std::size_t index = current_script(game);

    if (index >= game.data()->scripts().size()) {
        return nullptr;
    }

    return &game.data()->scripts().at(index);
}

const data::character *speaker_character(const core::game &game,
                                         const data::script_line &line) {
    if (game.data() == nullptr) {
        return nullptr;
    }

    const std::string speaker = speaker_of(line);

    // The script's own snapshot speaks first, so a device without the
    // character still synthesizes from the captured sample and terms.
    if (const data::script_document *script = active_script(game);
        script != nullptr) {
        const auto captured =
            std::ranges::find_if(script->snapshot.characters,
                                 [&speaker](const data::character &entry) {
                                     return entry.id == speaker;
                                 });

        if (captured != std::ranges::end(script->snapshot.characters)) {
            return &*captured;
        }
    }

    return find_character(*game.data(), speaker);
}

bool line_can_generate(const core::game &game, const data::script_line &line) {
    const data::character *character = speaker_character(game, line);

    const bool speakable = character != nullptr &&
                           assets::voice_source_available({
                               .provider = game.settings().online_tts_provider,
                               .sample = character->voice,
                               .reference_id = character->fish_audio_voice,
                           });

    return line_generatable(
        {
            .has_voice = !line.voice.empty() || line.voice_ready,
            .speaker_has_sample = speakable,
        },
        line.text);
}

speech_plan plan_speech(const data::character &speaker, std::string_view text) {
    speech_plan plan;
    const std::string sniffed{text::guess_language(text)};
    const data::tts_language language = speaker.speech_language;

    if (language > data::tts_language::Original &&
        language < data::tts_language::Count) {
        const std::string_view code = data::tts_code(language);

        if (!code.empty() && sniffed != code) {
            const std::optional<std::string_view> name =
                data::tts_name(language);

            plan.language = code;
            plan.target_language = name ? *name : code;

            std::ranges::copy(
                speaker.terms |
                    std::views::filter([text](const data::term &term) {
                        return !term.source.empty() &&
                               text.find(term.source) != std::string_view::npos;
                    }) |
                    std::views::transform([](const data::term &entry) {
                        return engine::inference::term{
                            .source = entry.source,
                            .target = entry.target,
                        };
                    }),
                std::back_inserter(plan.terms));

            return plan;
        }
    }

    plan.language = sniffed;
    return plan;
}

bool line_generatable(voice_rule_flags flags, std::string_view spoken_text) {
    if (flags.has_voice || !flags.speaker_has_sample) {
        return false;
    }

    return std::ranges::any_of(spoken_text,
                               [](char value) { return !blank(value); });
}

bool generatable(const core::game &game, const script_line_target &target) {
    const std::size_t scene_index = target.scene_index;
    const std::size_t line_index = target.line_index;

    const data::script_document *script = active_script(game);

    if (script == nullptr || scene_index >= script->scenes.size()) {
        return false;
    }

    const std::vector<data::script_line> &lines =
        script->scenes.at(scene_index).lines;

    if (line_index >= lines.size()) {
        return false;
    }

    return line_can_generate(game, lines.at(line_index));
}

bool any_generatable(const core::game &game) {
    const data::script_document *script = active_script(game);

    if (script == nullptr) {
        return false;
    }

    return std::ranges::any_of(
        script->scenes, [&game](const data::script_scene_entry &scene) {
            return std::ranges::any_of(scene.lines,
                                       [&game](const data::script_line &line) {
                                           return line_can_generate(game, line);
                                       });
        });
}
} // namespace manotete::game::ui::script_voice
