#include "manotete/game/net/bot_character_parser.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/game/data/model.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/play/presentation.h"

namespace manotete::game::net::detail {
[[nodiscard]] bool bot_character_parser::parse(bot_character_data &parsed,
                                               std::string_view text) {
    const std::optional<character_json> source = parse_character_json(text);

    if (!source) {
        return false;
    }

    play::character &character = parsed.character;

    if (source->name) {
        character.name = *source->name;
    }

    if (source->color) {
        for (std::size_t channel = 0; channel < 3; ++channel) {
            if (source->color->present.at(channel)) {
                character.color.at(channel) = source->color->value.at(channel);
            }
        }
    }

    if (source->persona) {
        parsed.persona = *source->persona;
    }

    if (source->gender) {
        character.gender = *source->gender;
    }

    if (source->humanoid) {
        character.humanoid = *source->humanoid;
    }

    if (source->speech_language) {
        character.speech_language = *source->speech_language;
    }

    if (source->fish_audio_voice) {
        character.fish_audio_voice = *source->fish_audio_voice;
    }

    if (source->voice) {
        character.voice_rel = *source->voice;
    }

    parsed.sprite_rels.reserve(source->expressions.size());

    std::ranges::transform(
        source->expressions, std::back_inserter(parsed.sprite_rels),
        [](const character_expression_json &item) { return item.sprite; });

    const bool legacy_non_humanoid = !character.humanoid;

    std::ranges::transform(
        source->expressions, std::back_inserter(character.expressions),
        [legacy_non_humanoid](const character_expression_json &item) {
            play::expression expression_data;
            expression_data.name = item.name;
            expression_data.rel = item.sprite;

            expression_data.non_humanoid =
                item.non_humanoid.value_or(legacy_non_humanoid);

            return expression_data;
        });

    character.terms = source->terms;

    // A bot may only be offered the presets it can name, and the names the
    // tool lists address this very list, so a preset that arrived without a
    // name or without any text is skipped rather than kept as an entry
    // nobody can pick and the admin window would show blank. The cap is the
    // one the character editor and a client's own load apply, so a bot
    // never offers a line its room could not have sent by hand.
    for (const character_preset_json &item : source->presets) {
        if (!item.name || item.name->empty() || item.text.empty() ||
            character.presets.size() >= data::max_presets) {
            continue;
        }

        play::preset preset_data;
        preset_data.name = *item.name;
        preset_data.text = item.text;

        if (item.voice) {
            preset_data.voice_rel = *item.voice;
        }

        character.presets.push_back(std::move(preset_data));
    }

    return true;
}
} // namespace manotete::game::net::detail
