#include "manotete/game/net/session_load_character.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/resource_manifest.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
using fields = data::json_field_reader;
using json = data::json_field_reader::json;

struct session_load_character::impl {
    session *owner;

    explicit impl(session &session_ref) : owner(&session_ref) {}

    /// Overwrites only the color channels the document actually names.
    /// @param parsed Decoded wire or JSON structure to apply.
    /// @param character_data Mutable character entity updated from the parsed
    /// data.
    static void apply_parsed_color(const character_json &parsed,
                                   session_character &character_data) {
        if (!parsed.color) {
            return;
        }

        for (std::size_t channel = 0; channel < 3; ++channel) {
            if (parsed.color->present.at(channel)) {
                character_data.color.at(channel) =
                    parsed.color->value.at(channel);
            }
        }
    }
};

session_load_character::session_load_character(session &session_ref)
    : impl_(std::make_unique<impl>(session_ref)) {}

session_load_character::~session_load_character() = default;

void session_load_character::preload_character(session_player &player) {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    if (ctx.game->assets() == nullptr) {
        return;
    }

    for (const session_expression &expression_data :
         player.character.expressions) {
        if (!expression_data.path.empty()) {
            ctx.game->assets()->texture(expression_data.path);
        }
    }
}

/// Lays the parsed document over the wire identity: name, color, gender and
/// the sample voice, each only where the document carries it.
/// @param player Player whose identity and permissions are checked.
/// @param parsed Decoded wire or JSON structure to apply.
void session_load_character::apply_character_json(
    session_player &player, const character_json &parsed) {
    auto &session_ = *impl_->owner;

    session_character &character_data = player.character;
    character_data.id = wire_text(player.info.character_id);
    character_data.name = wire_text(player.info.character_name);
    character_data.color = player.info.color;
    character_data.gender = data::gender_kind::Other;
    character_data.loaded = true;

    if (parsed.name) {
        character_data.name = *parsed.name;
    }

    session_load_character::impl::apply_parsed_color(parsed, character_data);

    if (parsed.gender) {
        character_data.gender = *parsed.gender;
    }

    if (parsed.humanoid) {
        character_data.humanoid = *parsed.humanoid;
    }

    if (parsed.speech_language) {
        character_data.speech_language = *parsed.speech_language;
    }

    if (parsed.fish_audio_voice) {
        character_data.fish_audio_voice = *parsed.fish_audio_voice;
    }

    if (parsed.voice && !parsed.voice->empty()) {
        character_data.voice_rel = *parsed.voice;

        character_data.voice = session_.resource_path(
            player.info.resource_owner, character_data.voice_rel);
    }
}

/// Copies the presets over, stopping at the runtime cap the editor enforces.
/// @param player Player whose identity and permissions are checked.
/// @param parsed Decoded wire or JSON structure to apply.
/// @param character_data Mutable character entity updated from the parsed data.
/// @throws std::bad_alloc when allocating state or buffers.
void session_load_character::apply_parsed_presets(
    const session_player &player, const character_json &parsed,
    session_character &character_data) {
    auto &session_ = *impl_->owner;

    for (const character_preset_json &source : parsed.presets) {
        if (character_data.presets.size() >= data::max_presets) {
            return;
        }

        play::preset target;
        target.text = source.text;

        if (source.name) {
            target.name = *source.name;
        }

        if (source.voice) {
            target.voice_rel = *source.voice;

            target.voice = session_.resource_path(player.info.resource_owner,
                                                  target.voice_rel);
        }

        character_data.presets.push_back(std::move(target));
    }
}

/// Copies the expressions over and resolves each sprite against its provider's
/// catalog. An expression whose document names no framing predates the
/// per-expression flag and inherits the character-level one.
/// @param player Player whose identity and permissions are checked.
/// @param parsed Decoded wire or JSON structure to apply.
/// @param character_data Mutable character entity updated from the parsed data.
/// @throws std::bad_alloc when allocating state or buffers.
void session_load_character::apply_parsed_expressions(
    const session_player &player, const character_json &parsed,
    session_character &character_data) const {
    auto &session_ = *impl_->owner;

    character_data.expressions.reserve(parsed.expressions.size());

    std::ranges::transform(
        parsed.expressions, std::back_inserter(character_data.expressions),
        [&session_, &player,
         &character_data](const character_expression_json &source) {
            session_expression target;

            target.name = source.name;
            target.rel = source.sprite;

            target.non_humanoid =
                source.non_humanoid.value_or(!character_data.humanoid);

            target.path =
                session_.resource_path(player.info.resource_owner, target.rel);

            return target;
        });
}

bool session_load_character::character_load(session_player &player) {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    const std::string id{wire_text(player.info.character_id)};

    if (id.empty()) {
        return false;
    }

    if (player.character.loaded && player.character.id == id) {
        return true;
    }

    const std::string rel = character_json_rel(id);

    const resource_entry *entry =
        ctx.resources->find_rel(player.info.resource_owner, rel);

    if (entry == nullptr || !entry->available) {
        return false;
    }

    std::string text;

    try {
        text = engine::platform::file::file_io::read_text(entry->path);
    } catch (const std::exception &) {
        return false;
    }

    const std::optional<character_json> parsed = parse_character_json(text);

    if (!parsed) {
        return false;
    }

    session_.release_character(player);
    apply_character_json(player, *parsed);
    apply_parsed_presets(player, *parsed, player.character);
    apply_parsed_expressions(player, *parsed, player.character);

    player.character.terms = parsed->terms;

    return true;
}

void session_load_character::resolve_character(session_player &player) {
    auto &session_ = *impl_->owner;

    bool ready = false;

    for (session_expression &expression_data : player.character.expressions) {
        if (expression_data.path.empty() && !expression_data.rel.empty()) {
            expression_data.path = session_.resource_path(
                player.info.resource_owner, expression_data.rel);

            if (!expression_data.path.empty()) {
                ready = true;
            }
        }
    }

    if (player.character.voice.empty() && !player.character.voice_rel.empty()) {
        player.character.voice = session_.resource_path(
            player.info.resource_owner, player.character.voice_rel);
    }

    for (play::preset &preset : player.character.presets) {
        if (preset.voice.empty() && !preset.voice_rel.empty()) {
            preset.voice = session_.resource_path(player.info.resource_owner,
                                                  preset.voice_rel);
        }
    }

    if (ready) {
        preload_character(player);
    }
}

namespace {
std::vector<character_expression_json>
parse_character_expressions(const json &root) {
    std::vector<character_expression_json> result;
    const auto expressions = root.find("expressions");

    if (expressions == root.end() || !expressions->is_array()) {
        return result;
    }

    for (const json &item : *expressions) {
        if (!item.is_object() || !fields::has_string(item, "name") ||
            !fields::has_string(item, "sprite")) {
            continue;
        }

        character_expression_json expression_data;
        expression_data.name = fields::text_or(item, "name");
        expression_data.sprite = fields::text_or(item, "sprite");

        if (item.contains("non_humanoid")) {
            bool flag = false;

            if (fields::read_boolean(item, "non_humanoid", flag)) {
                expression_data.non_humanoid = flag;
            }
        }

        result.push_back(std::move(expression_data));
    }

    return result;
}

std::vector<character_preset_json> parse_character_presets(const json &root) {
    std::vector<character_preset_json> result;
    const auto presets = root.find("presets");

    if (presets == root.end() || !presets->is_array()) {
        return result;
    }

    for (const json &item : *presets) {
        if (!item.is_object() || !fields::has_string(item, "text")) {
            continue;
        }

        character_preset_json preset;
        preset.text = fields::text_or(item, "text");

        if (fields::has_string(item, "name")) {
            preset.name = fields::text_or(item, "name");
        }

        const std::string voice = fields::text_or(item, "voice");

        if (!voice.empty()) {
            preset.voice = voice;
        }

        result.push_back(std::move(preset));
    }

    return result;
}

std::vector<data::term> parse_character_terms(const json &root) {
    std::vector<data::term> result;
    const auto terms = root.find("terms");

    if (terms == root.end() || !terms->is_array()) {
        return result;
    }

    for (const json &item : *terms) {
        if (!item.is_object() || !fields::has_string(item, "source") ||
            !fields::has_string(item, "target")) {
            continue;
        }

        data::term term_data;
        term_data.source = fields::text_or(item, "source");
        term_data.target = fields::text_or(item, "target");
        result.push_back(std::move(term_data));
    }

    return result;
}

struct session_load_character_io {
    static character_color_json parse_color_array(const json &color) {
        character_color_json parsed_color;

        for (std::size_t channel = 0; channel < 3; ++channel) {
            const json &value = color.at(channel);

            if (!value.is_number()) {
                continue;
            }

            parsed_color.value.at(channel) = static_cast<std::uint8_t>(
                SDL_clamp(static_cast<int>(value.get<double>()), 0, 255));

            parsed_color.present.at(channel) = true;
        }

        return parsed_color;
    }
};
} // namespace

std::optional<character_json> parse_character_json(std::string_view text) {
    const json root = json::parse(text.begin(), text.end(), nullptr, false);

    if (root.is_discarded() || !root.is_object()) {
        return std::nullopt;
    }

    character_json parsed;

    if (fields::has_string(root, "name")) {
        parsed.name = fields::text_or(root, "name");
    }

    const auto color = root.find("color");

    if (color != root.end() && color->is_array() && color->size() == 3) {
        parsed.color = session_load_character_io::parse_color_array(*color);
    }

    if (fields::has_integer(root, "gender")) {
        parsed.gender = static_cast<data::gender_kind>(
            SDL_clamp(fields::int32_or(root, "gender", 0), 0, 2));
    }

    if (root.contains("humanoid")) {
        bool humanoid = false;

        if (fields::read_boolean(root, "humanoid", humanoid)) {
            parsed.humanoid = humanoid;
        }
    }

    if (fields::has_integer(root, "tts_language")) {
        parsed.speech_language = static_cast<data::tts_language>(
            SDL_clamp(fields::int32_or(root, "tts_language", 0), 0,
                      static_cast<int>(data::tts_language::Count) - 1));
    }

    if (fields::has_string(root, "fish_audio_voice")) {
        parsed.fish_audio_voice = fields::text_or(root, "fish_audio_voice");
    }

    if (fields::has_string(root, "voice")) {
        parsed.voice = fields::text_or(root, "voice");
    }

    if (fields::has_string(root, "persona")) {
        parsed.persona = fields::text_or(root, "persona");
    }

    parsed.expressions = parse_character_expressions(root);
    parsed.presets = parse_character_presets(root);
    parsed.terms = parse_character_terms(root);

    return parsed;
}
} // namespace manotete::game::net
