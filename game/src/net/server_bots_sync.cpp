#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <format>
#include <iterator>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/local_offer.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_internal.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
namespace {
/** The catalog entry of one file a given machine provides, or nullptr. */
const server_catalog_entry *catalog_find(const server_state &state,
                                         std::uint32_t owner,
                                         std::string_view rel) {
    for (const server_catalog_entry &entry : state.catalog) {
        if (entry.owner == owner && entry.rel == rel) {
            return &entry;
        }
    }

    return nullptr;
}

/** Whether the room already holds the bytes of one catalog entry. */
bool catalog_available(const server_state &state,
                       const server_catalog_entry &entry) {
    const server_resource *resource =
        state.resource_find(std::as_bytes(std::span(entry.hash)));

    return resource != nullptr && resource->available;
}

/** Whether the room holds, from one provider, the file a character.json
    references. */
bool catalog_rel_available(const server_state &state, std::uint32_t owner,
                           std::string_view rel) {
    const server_catalog_entry *entry = catalog_find(state, owner, rel);
    return entry != nullptr && catalog_available(state, *entry);
}

/** The room's own cached file of one provided resource, empty while the bytes
    are still missing. The server catalog answers on the very frame the room
    holds the file, so a bot's media never waits on the host client's mirror of
    the catalog, which only catches up a frame or a download later. */
std::string_view catalog_resource_path(const server_state &state,
                                       std::uint32_t owner,
                                       std::string_view rel) {
    if (rel.empty()) {
        return {};
    }

    const server_catalog_entry *entry = catalog_find(state, owner, rel);

    if (entry == nullptr) {
        return {};
    }

    const server_resource *resource =
        state.resource_find(std::as_bytes(std::span(entry->hash)));

    return resource != nullptr && resource->available
               ? std::string_view{resource->path}
               : std::string_view{};
}

/** Reads one character.json into what a bot needs; the name, the persona and
    the expression list go to the brain, the runtime character carries the
    voice data the speech pipeline needs, and the sprites and the voice are
    verified against the room's catalog before the bot enters. An expression
    with no framing of its own predates the per-expression flag and inherits the
    character-level one. */
bool bot_parse_character(bot_character_data &parsed, std::string_view text) {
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

    /** A bot may only be offered the presets it can name, and the names the
       tool lists address this very list, so a preset that arrived without a
       name or without any text is skipped rather than kept as an entry nobody
       can pick and the admin window would show blank. The cap is the one the
       character editor and a client's own load apply, so a bot never offers a
       line its room could not have sent by hand. */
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
} // namespace

void bot_refresh_identity(server_bot &bot) {
    wire_copy(bot.info.character_id, bot.character_id);

    wire_copy(bot.info.character_name, bot.character_name);

    bot.info.color.at(0) = bot.color.at(0);
    bot.info.color.at(1) = bot.color.at(1);
    bot.info.color.at(2) = bot.color.at(2);

    wire_copy(bot.info.nickname, bot_display_name(bot));
}

server_role *bot_held_role(server_state &state, const server_bot &bot) {
    if (bot.role_index >= state.roles.size()) {
        return nullptr;
    }

    server_role &role = state.roles.at(bot.role_index);

    return role.holder == bot.player_id ? &role : nullptr;
}

void bot_resolve_media_paths(server_state &state, server_bot &bot) {
    if (bot_media_needs_resolve(bot.character.voice, bot.character.voice_rel)) {
        bot.character.voice = catalog_resource_path(state, bot.resource_peer,
                                                    bot.character.voice_rel);
    }

    for (play::preset &preset : bot.character.presets) {
        if (bot_media_needs_resolve(preset.voice, preset.voice_rel)) {
            preset.voice = catalog_resource_path(state, bot.resource_peer,
                                                 preset.voice_rel);
        }
    }
}

void bot_take_role(server_state &state, server_bot &bot, server_role &role) {
    if (!role.unique) {
        return;
    }

    role.holder = bot.player_id;

    for (server_peer &other : state.peers) {
        if (other.info.stand == role.virtual_id) {
            other.info.stand = bot.player_id;
        }
    }

    for (const server_history_line &line : role.history) {
        bot_push_entry(state, bot, bot_entry_kind::Heard,
                       {.speaker = line.name, .text = line.text});
    }
}

namespace {
/** The character's own files plus every sprite, voice and preset file it
    references; an unknown id still yields the JSON path so the worker simply
    fails that root entry. */
std::vector<bot_publish_file>
collect_publish_files(server_state &state, std::string_view character_id) {
    std::vector<bot_publish_file> files;

    auto append = [&state, &files](resource_kind kind, std::string_view rel) {
        bot_publish_file file;
        file.kind = kind;
        file.rel.assign(rel);
        file.path = state.owner->game->data->path(file.rel);
        files.push_back(std::move(file));
    };

    append(resource_kind::CharacterJson,
           std::format("characters/{}/character.json", character_id));

    for (const data::character &candidate :
         state.owner->game->data->characters()) {
        if (candidate.id != character_id) {
            continue;
        }

        for (const data::expression &expression_data : candidate.expressions) {
            if (!expression_data.sprite.empty()) {
                append(resource_kind::CharacterSprite, expression_data.sprite);
            }
        }

        if (!candidate.voice.empty()) {
            append(resource_kind::CharacterVoice, candidate.voice);
        }

        for (const data::preset &preset_data : candidate.presets) {
            if (!preset_data.voice.empty()) {
                append(resource_kind::CharacterPresetVoice, preset_data.voice);
            }
        }

        break;
    }

    return files;
}

/** Digests every file the worker may still offer; a root JSON that fails
    takes the whole batch down with it, so the rest is left untouched. */
void hash_publish_files(std::vector<bot_publish_file> &files) {
    bool root_ok = true;

    for (bot_publish_file &file : files) {
        if (!root_ok) {
            break;
        }

        try {
            const std::optional<std::size_t> size =
                engine::platform::file::size(file.path);

            if (size && *size != 0 &&
                static_cast<std::uint64_t>(*size) <= max_offer_bytes) {
                const engine::core::sha256_digest digest =
                    engine::core::sha256_file(file.path);

                std::ranges::copy(digest, file.digest.begin());

                file.size = static_cast<std::uint32_t>(*size);
                file.ok = true;
            }
        } catch (const std::exception &) {
            file.ok = false;
        }

        if (file.kind == resource_kind::CharacterJson && !file.ok) {
            root_ok = false;
        }
    }
}
} // namespace

void bot_publish_character(server_state &state, std::string_view character_id) {
    server_state *room = &state;

    if (!state.owner->hashes->submit(
            [room,
             files = collect_publish_files(state, character_id)]() mutable {
                bot_publish_batch batch;
                batch.files = std::move(files);

                hash_publish_files(batch.files);

                const std::scoped_lock lock(room->bot_publish_mutex);
                room->bot_publish_done.push_back(std::move(batch));
            })) {
        return;
    }
}

void collect_bot_publishes(server_state &state) {
    std::deque<bot_publish_batch> done;

    {
        const std::scoped_lock lock(state.bot_publish_mutex);
        done.swap(state.bot_publish_done);
    }

    for (bot_publish_batch &batch : done) {
        bool root_ok = true;

        for (const bot_publish_file &file : batch.files) {
            if (!root_ok) {
                break;
            }

            const bool registered =
                file.ok &&
                register_local_offer(
                    *state.owner, state, file.kind, file.rel, file.path,
                    file.size, std::as_bytes(std::span(file.digest)), false);

            if (file.kind == resource_kind::CharacterJson && !registered) {
                root_ok = false;
            }
        }
    }
}

bool bot_enter(server_state &state, server_bot &bot) {
    const std::string rel =
        std::format("characters/{}/character.json", bot.character_id);

    const server_catalog_entry *json_entry =
        catalog_find(state, bot.resource_peer, rel);

    if (json_entry == nullptr || !catalog_available(state, *json_entry)) {
        return false;
    }

    bot_character_data *parsed = nullptr;

    if (bot.parsed_valid && bot.parsed_hash == json_entry->hash) {
        parsed = &bot.parsed;
    } else {
        const server_resource *json_resource =
            state.resource_find(std::as_bytes(std::span(json_entry->hash)));

        if (json_resource == nullptr) {
            return false;
        }

        std::string text;

        try {
            text = engine::platform::file::read_text(json_resource->path);
        } catch (const std::exception &) {
            return false;
        }

        bot_character_data fresh;

        if (!bot_parse_character(fresh, text)) {
            return false;
        }

        bot.parsed = std::move(fresh);
        bot.parsed_hash = json_entry->hash;
        bot.parsed_valid = true;
        parsed = &bot.parsed;
    }

    const bool sprites_available = std::ranges::all_of(
        parsed->sprite_rels, [&state, &bot](std::string_view sprite_rel) {
            return catalog_rel_available(state, bot.resource_peer, sprite_rel);
        });

    if (!sprites_available) {
        return false;
    }

    if (!parsed->character.voice_rel.empty() &&
        !catalog_rel_available(state, bot.resource_peer,
                               parsed->character.voice_rel)) {
        return false;
    }

    if (!parsed->character.name.empty()) {
        bot.character_name = parsed->character.name;
    }

    bot.color = parsed->character.color;
    bot.persona = parsed->persona;

    if (const data::map *map_data = server_map(state); map_data != nullptr) {
        bot.background = map_data->background;
    }

    bot.expressions.clear();

    std::ranges::transform(parsed->character.expressions,
                           std::back_inserter(bot.expressions),
                           [](const play::expression &expression_data) {
                               return expression_data.name;
                           });

    bot.character = parsed->character;
    bot.parsed = bot_character_data{};
    bot.parsed_valid = false;

    bot.character.id = bot.character_id;

    bot.character.voice = catalog_resource_path(state, bot.resource_peer,
                                                bot.character.voice_rel);

    /** A preset keeps its recorded voice only where the room can really read
       the file: an unresolvable one leaves the preset unvoiced, and the line
       then goes through the same synthesis path a preset that never had a
       recording uses. A missing preset file is no reason to keep the bot out of
       the room forever, and marking a voice the room cannot stream would only
       hand the listener silence. */
    for (play::preset &preset : bot.character.presets) {
        preset.voice =
            catalog_resource_path(state, bot.resource_peer, preset.voice_rel);
    }

    bot_refresh_identity(bot);

    server_role *role = bot_held_role(state, bot);

    bot.status = bot_status::Joined;
    bot.info.joined = 1;
    bot.info.in_game = 1;
    bot.info.synced = 1;
    bot.info.stand = 0;
    bot.info.expression = role != nullptr ? role->info.expression : 0;

    bot.info.scene =
        role != nullptr && role->unique ? role->info.scene : spawn_scene(state);

    if (role != nullptr) {
        bot_mirror_role(state, bot);
    }

    broadcast_room(state);
    bot_announce(state, bot);
    bot_brain_prepare(bot);
    bot_observe_join(state, bot.character_name, bot.player_id);

    return true;
}
} // namespace manotete::game::net
