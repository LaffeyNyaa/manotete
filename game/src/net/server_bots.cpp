#include "mano/game/net/server_bots.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "mano/engine/core/log.h"
#include "mano/engine/core/sha256.h"
#include "mano/engine/core/utf8.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/data/model.h"

#include "mano/game/net/server.h"
#include "mano/game/net/server_bots_internal.h"
#include "mano/game/net/server_internal.h"

namespace mano::game::net {
namespace {

using json = nlohmann::ordered_json;

/** Wire-clipped copy of one conversation line, so a long utterance cannot
    overflow the entry message; the cut follows code points, never bytes. */
std::string_view clip_entry_text(std::string_view text) {
    const std::size_t limit = bot_entry_capacity - 1;

    if (text.size() <= limit) {
        return text;
    }

    std::size_t end = 0;

    while (end < text.size()) {
        const std::size_t next = engine::core::utf8_next(text, end);

        if (next > limit) {
            break;
        }

        end = next;
    }

    return text.substr(0, end);
}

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
    const server_resource *resource = state.resource_find(entry.hash.data());

    return resource != nullptr && resource->available;
}

/** Whether the room holds, from one provider, the file a character.json
    references. */
bool catalog_rel_available(const server_state &state, std::uint32_t owner,
                           std::string_view rel) {
    const server_catalog_entry *entry = catalog_find(state, owner, rel);

    return entry != nullptr && catalog_available(state, *entry);
}

/** Catalogues one file of the host's own library so the room can serve it, the
    way the boot phase publishes the room's own map and roles; a bot added from
    the host library needs its files listed even though the host never claims
    that character itself. */
bool bot_publish_local(server_state &state, resource_kind kind,
                       const std::string &rel) {
    const std::string path = state.owner->game->data->path(rel);
    const std::optional<std::size_t> size = engine::platform::file::size(path);

    if (!size || *size == 0 ||
        static_cast<std::uint64_t>(*size) > max_offer_bytes) {
        return false;
    }

    engine::core::sha256_digest digest;

    try {
        digest = engine::core::sha256_file(path);
    } catch (const std::exception &) {
        return false;
    }

    message_upload_offer offer{};
    std::copy(digest.begin(), digest.end(), offer.hash);
    offer.size = static_cast<std::uint32_t>(*size);
    offer.owner = 0;
    offer.kind = static_cast<std::uint8_t>(kind);
    wire_copy(offer.rel, sizeof(offer.rel), rel);

    server_catalog_entry *entry = state.catalog_add(offer);

    if (entry == nullptr) {
        return false;
    }

    entry->provider = 0;

    server_resource *resource =
        state.resource_ensure(entry->hash.data(), entry->size, entry->rel);

    if (resource == nullptr) {
        return false;
    }

    resource->available = true;
    resource->path = path;

    /** The room's catalog changed mid-session, so the peers learn about the
        file the same way they learned about the room's own ones at boot. */
    message_catalog_entry message{};

    std::copy(entry->hash.begin(), entry->hash.end(), message.hash);
    message.size = entry->size;
    message.owner = entry->owner;
    message.kind = entry->kind;
    message.available = resource->available ? 1 : 0;
    wire_copy(message.rel, sizeof(message.rel), entry->rel);
    state.broadcast(msg::CatalogEntry, &message, sizeof(message), false);

    return true;
}

/** Publishes the character.json, its sprites and its voice of one host-library
    character under the room's own ownership. */
void bot_publish_character(server_state &state,
                           const std::string &character_id) {
    const std::string rel =
        std::format("characters/{}/character.json", character_id);

    if (!bot_publish_local(state, resource_kind::CharacterJson, rel)) {
        return;
    }

    for (const data::character &candidate :
         state.owner->game->data->characters()) {
        if (candidate.id != character_id) {
            continue;
        }

        for (const data::expression &expression_data : candidate.expressions) {
            if (!expression_data.sprite.empty()) {
                bot_publish_local(state, resource_kind::CharacterSprite,
                                  expression_data.sprite);
            }
        }

        if (!candidate.voice.empty()) {
            bot_publish_local(state, resource_kind::CharacterVoice,
                              candidate.voice);
        }

        for (const data::preset &preset_data : candidate.presets) {
            if (!preset_data.voice.empty()) {
                bot_publish_local(state, resource_kind::CharacterPresetVoice,
                                  preset_data.voice);
            }
        }

        break;
    }
}

/** Puts `bot.character_name` into the wire identity of its presence, which
    must refresh when the character.json renames the bot after the claim. */
void bot_refresh_identity(server_bot &bot) {
    wire_copy(bot.info.character_id, sizeof(bot.info.character_id),
              bot.character_id);

    wire_copy(bot.info.character_name, sizeof(bot.info.character_name),
              bot.character_name);

    bot.info.color[0] = bot.color[0];
    bot.info.color[1] = bot.color[1];
    bot.info.color[2] = bot.color[2];

    wire_copy(bot.info.nickname, sizeof(bot.info.nickname),
              bot_display_name(bot));
}

/** The unique role a bot is playing, or nullptr; the index only counts while
    the role still names the bot as its holder. */
server_role *bot_held_role(server_state &state, const server_bot &bot) {
    if (bot.role_index >= state.roles.size()) {
        return nullptr;
    }

    server_role &role = state.roles[bot.role_index];

    return role.holder == bot.player_id ? &role : nullptr;
}

/** Binds a room-provided role to a bot the way roles_hold binds it to a peer:
    stands follow the new player, and the retained history feeds the bot so it
    continues the conversation where the role left off. The room keeps the
    presence hidden while the bot plays. */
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
        bot_push_entry(state, bot, bot_entry_kind::Heard, line.name, line.text);
    }
}

/** The wire statistics of one bot, as the admin windows' list shows them; the
    cache share arrives in thousandths, so a wider server value clips into the
    wire field. */
message_bot_state bot_state_of(const server_bot &bot) {
    message_bot_state result{};
    result.player_id = bot.player_id;
    result.context_tokens = bot.context_tokens;

    result.cache_permille = static_cast<std::uint16_t>(std::min<std::uint32_t>(
        bot.cache_permille, std::numeric_limits<std::uint16_t>::max()));

    result.status = static_cast<std::uint8_t>(bot.status);

    wire_copy(result.character_name, sizeof(result.character_name),
              bot.character_name);

    return result;
}

/** Tells the admin that the room refused one computer player, so its window
    shows the localized refusal instead of a silent nothing. */
void bot_refuse(server_state &state, std::uint32_t admin_peer,
                bot_add_reason reason) {
    message_bot_result result{};
    result.ok = 0;
    result.reason = static_cast<std::uint8_t>(reason);
    state.send(admin_peer, msg::BotResult, &result, sizeof(result));
}

/** Sends one bot entry message to every admin window. */
void bot_send_entry(server_state &state, const message_bot_entry &message) {
    for (const server_peer &peer : state.peers) {
        if (holds_slot(peer) && peer.admin) {
            state.send(peer.id, msg::BotEntry, &message, sizeof(message));
        }
    }
}

/** What a bot's room still has to parse before the bot may enter. */
struct bot_character_data {
    play::character character;
    std::string persona;
    std::vector<std::string> sprite_rels;
};

/** Reads one character.json into what a bot needs; the name, the persona and
    the expression list go to the brain, the runtime character carries the
    voice data the speech pipeline needs, and the sprites and the voice are
    verified against the room's catalog before the bot enters. */
bool bot_parse_character(bot_character_data &parsed, std::string_view text) {
    const json root = json::parse(text, nullptr, false);

    if (root.is_discarded() || !root.is_object()) {
        return false;
    }

    play::character &character = parsed.character;

    if (const auto name = root.find("name");
        name != root.end() && name->is_string()) {
        character.name = name->get<std::string>();
    }

    if (const auto color = root.find("color");
        color != root.end() && color->is_array() && color->size() == 3) {
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const json &value = (*color)[channel];

            if (value.is_number()) {
                character.color[channel] = static_cast<std::uint8_t>(
                    SDL_clamp(static_cast<int>(value.get<double>()), 0, 255));
            }
        }
    }

    if (const auto persona = root.find("persona");
        persona != root.end() && persona->is_string()) {
        parsed.persona = persona->get<std::string>();
    }

    if (const auto gender = root.find("gender");
        gender != root.end() && gender->is_number()) {
        character.gender = static_cast<data::gender_kind>(SDL_clamp(
            gender->get<int>(), static_cast<int>(data::gender_kind::Male),
            static_cast<int>(data::gender_kind::Other)));
    }

    if (const auto humanoid = root.find("humanoid");
        humanoid != root.end() && humanoid->is_boolean()) {
        character.humanoid = humanoid->get<bool>();
    }

    if (const auto language = root.find("tts_language");
        language != root.end() && language->is_number()) {
        character.speech_language = static_cast<data::tts_language>(
            SDL_clamp(language->get<int>(), 0,
                      static_cast<int>(data::tts_language::Count) - 1));
    }

    if (const auto fish = root.find("fish_audio_voice");
        fish != root.end() && fish->is_string()) {
        character.fish_audio_voice = fish->get<std::string>();
    }

    if (const auto voice = root.find("voice");
        voice != root.end() && voice->is_string()) {
        character.voice_rel = voice->get<std::string>();
    }

    if (const auto expressions = root.find("expressions");
        expressions != root.end() && expressions->is_array()) {
        parsed.sprite_rels.reserve(expressions->size());

        for (const json &item : *expressions) {
            if (!item.is_object()) {
                continue;
            }

            const auto name = item.find("name");
            const auto sprite = item.find("sprite");

            if (name == item.end() || !name->is_string() ||
                sprite == item.end() || !sprite->is_string()) {
                continue;
            }

            play::expression expression_data;
            expression_data.name = name->get<std::string>();
            expression_data.rel = sprite->get<std::string>();

            parsed.sprite_rels.push_back(expression_data.rel);
            character.expressions.push_back(std::move(expression_data));
        }
    }

    if (const auto terms = root.find("terms");
        terms != root.end() && terms->is_array()) {
        for (const json &item : *terms) {
            if (!item.is_object()) {
                continue;
            }

            const auto source = item.find("source");
            const auto target = item.find("target");

            if (source == item.end() || !source->is_string() ||
                target == item.end() || !target->is_string()) {
                continue;
            }

            data::term term_data;
            term_data.source = source->get<std::string>();
            term_data.target = target->get<std::string>();

            character.terms.push_back(std::move(term_data));
        }
    }

    return true;
}

/** Enters a bot once the room holds its whole character from its provider: the
    character.json, every sprite it references and its voice, all listed in the
    catalog and already read into the room's resource store. Until then the bot
    stays in WaitingSync and its provider can still deliver or be kicked. */
bool bot_enter(server_state &state, server_bot &bot) {
    const std::string rel =
        std::format("characters/{}/character.json", bot.character_id);

    const server_catalog_entry *json_entry =
        catalog_find(state, bot.resource_peer, rel);

    if (json_entry == nullptr || !catalog_available(state, *json_entry)) {
        return false;
    }

    const server_resource *json_resource =
        state.resource_find(json_entry->hash.data());

    std::string text;

    try {
        text = engine::platform::file::read_text(json_resource->path);
    } catch (const std::exception &) {
        return false;
    }

    bot_character_data parsed;

    if (!bot_parse_character(parsed, text)) {
        return false;
    }

    for (const std::string &sprite_rel : parsed.sprite_rels) {
        if (!catalog_rel_available(state, bot.resource_peer, sprite_rel)) {
            return false;
        }
    }

    if (!parsed.character.voice_rel.empty() &&
        !catalog_rel_available(state, bot.resource_peer,
                               parsed.character.voice_rel)) {
        return false;
    }

    if (!parsed.character.name.empty()) {
        bot.character_name = parsed.character.name;
    }

    bot.color = parsed.character.color;
    bot.persona = parsed.persona;

    if (const data::map *map_data = server_map(state); map_data != nullptr) {
        bot.background = map_data->background;
    }

    bot.expressions.clear();

    for (const play::expression &expression_data :
         parsed.character.expressions) {
        bot.expressions.push_back(expression_data.name);
    }

    bot.character = std::move(parsed.character);
    bot.character.id = bot.character_id;

    bot.character.voice =
        resource_path(*state.owner, bot.resource_peer, bot.character.voice_rel);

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
    bot_observe_join(state, bot_display_name(bot), bot.player_id);

    return true;
}

} // namespace

std::string bot_display_name(const server_bot &bot) {
    return std::string(engine::i18n::tr(engine::i18n::key::botsNamePrefix))
        .append(" ")
        .append(bot.character_name);
}

void bot_mirror_role(server_state &state, const server_bot &bot) {
    server_role *role = bot_held_role(state, bot);

    if (role == nullptr) {
        return;
    }

    role->info.scene = bot.info.scene;
    role->info.expression = bot.info.expression;
}

const data::character *library_character_find(const server_state &state,
                                              const std::string &character_id) {
    for (const data::character &candidate :
         state.owner->game->data->characters()) {
        if (candidate.id == character_id) {
            return &candidate;
        }
    }

    return nullptr;
}

void bot_add(server_state &state, const message_claim &claim,
             std::uint32_t admin_peer) {
    const server_peer *admin = peer_find(state, admin_peer);

    if (admin == nullptr || !admin->admin) {
        bot_refuse(state, admin_peer, bot_add_reason::NotAdmin);
        return;
    }

    if (!state.owner->bots_allowed) {
        bot_refuse(state, admin_peer, bot_add_reason::NotEnabled);
        return;
    }

    if (state.bots_provider.empty() || state.bots_model.empty()) {
        bot_refuse(state, admin_peer, bot_add_reason::NoConfig);
        return;
    }

    if (member_count(state) >= state.owner->capacity) {
        bot_refuse(state, admin_peer, bot_add_reason::Capacity);
        return;
    }

    server_bot bot;
    bot.player_id = state.next_bot_id++;

    if (state.host_characters) {
        server_role *role =
            role_find(state, wire_text(claim.character_id, id_capacity));

        if (role == nullptr || (role->unique && role->holder != 0)) {
            bot_refuse(state, admin_peer, bot_add_reason::CharacterUnavailable);
            return;
        }

        bot.character_id = role->character_id;
        bot.character_name = role->name;
        bot.color = role->color;

        for (std::size_t index = 0; index < state.roles.size(); ++index) {
            if (&state.roles[index] == role) {
                bot.role_index = index;
                break;
            }
        }
    } else {
        bot.character_id =
            std::string(wire_text(claim.character_id, id_capacity));

        bot.character_name =
            std::string(wire_text(claim.character_name, name_capacity));

        bot.color = {claim.color[0], claim.color[1], claim.color[2]};

        if (admin_peer == state.owner->self_id &&
            library_character_find(state, bot.character_id) != nullptr) {
            bot.resource_peer = 0;
        } else {
            bot.resource_peer = admin_peer;
        }
    }

    if (bot.character_id.empty()) {
        bot_refuse(state, admin_peer, bot_add_reason::CharacterUnavailable);
        return;
    }

    bot.info.id = bot.player_id;
    bot.info.resource_owner = bot.resource_peer;
    bot.info.scene = -1;
    bot.info.bot = 1;
    bot_refresh_identity(bot);

    state.bots.push_back(std::move(bot));
    server_bot &stored = state.bots.back();

    if (state.host_characters) {
        server_role *role = role_find(state, stored.character_id);

        if (role != nullptr) {
            bot_take_role(state, stored, *role);
        }
    }

    if (!state.host_characters && stored.resource_peer == 0) {
        bot_publish_character(state, stored.character_id);
    }

    message_bot_result result{};
    result.ok = 1;
    state.send(admin_peer, msg::BotResult, &result, sizeof(result));

    bot_announce(state, stored);

    engine::core::log_info(engine::i18n::key::logBotsAdded,
                           bot_display_name(stored).c_str());
}

void bot_remove(server_state &state, std::uint32_t player_id) {
    server_bot *bot = bot_find(state, player_id);

    if (bot == nullptr) {
        return;
    }

    bot_brain_detach(*bot);

    const std::string display = bot_display_name(*bot);
    const bool held_role = bot_held_role(state, *bot) != nullptr;

    /** A bot removed while still waiting for its character never stood in the
        room, so the others never saw it join and must not see it leave. */
    if (bot_in_room(bot->status)) {
        bot_observe_leave(state, display, bot->player_id);
    }

    if (held_role) {
        roles_release(state, state.roles[bot->role_index]);
    }

    /** The admin windows learn the row is gone the same way they learned it
        exists: one statistics message, this time with the removed status. */
    message_bot_state removed = bot_state_of(*bot);

    removed.status = static_cast<std::uint8_t>(bot_status::Removed);

    for (const server_peer &peer : state.peers) {
        if (holds_slot(peer) && peer.admin) {
            state.send(peer.id, msg::BotState, &removed, sizeof(removed));
        }
    }

    state.bots.erase(state.bots.begin() +
                     static_cast<std::ptrdiff_t>(bot - state.bots.data()));

    engine::core::log_info(engine::i18n::key::logBotsRemoved, display.c_str());

    if (held_role) {
        roles_broadcast(state);
    }

    broadcast_room(state);
}

void bot_fill_room(const server_state &state, message_room_state &room) {
    for (const server_bot &bot : state.bots) {
        if (bot.info.joined == 0 || room.count >= max_players) {
            continue;
        }

        room.players[room.count++] = bot.info;
    }
}

std::size_t bot_count(const server_state &state) { return state.bots.size(); }

server_bot *bot_find(server_state &state, std::uint32_t player_id) {
    for (server_bot &bot : state.bots) {
        if (bot.player_id == player_id) {
            return &bot;
        }
    }

    return nullptr;
}

void bot_announce(server_state &state, const server_bot &bot) {
    const message_bot_state message = bot_state_of(bot);

    for (const server_peer &peer : state.peers) {
        if (holds_slot(peer) && peer.admin) {
            state.send(peer.id, msg::BotState, &message, sizeof(message));
        }
    }
}

void bot_push_entry(server_state &state, server_bot &bot, bot_entry_kind kind,
                    std::string_view speaker, std::string_view text) {
    const std::uint32_t ordinal = bot.next_ordinal++;

    bot_context_entry entry;
    entry.kind = kind;
    entry.speaker = std::string(speaker);
    entry.text = std::string(text);
    entry.ordinal = ordinal;
    bot.context.push_back(std::move(entry));

    message_bot_entry message{};
    message.player_id = bot.player_id;
    message.ordinal = ordinal;
    message.kind = static_cast<std::uint8_t>(kind);
    wire_copy(message.speaker, sizeof(message.speaker), speaker);
    wire_copy(message.text, sizeof(message.text), clip_entry_text(text));

    bot_send_entry(state, message);
}

void bot_announce_list(server_state &state, std::uint32_t to_peer) {
    message_bot_list message{};
    const std::size_t count = std::min(state.bots.size(), max_players);
    message.count = static_cast<std::uint32_t>(count);

    for (std::size_t index = 0; index < count; ++index) {
        message.bots[index] = bot_state_of(state.bots[index]);
    }

    state.send(to_peer, msg::BotList, &message, sizeof(message));
}

void bot_send_history(server_state &state, std::uint32_t to_peer,
                      const message_bot_request &request) {
    server_bot *bot = bot_find(state, request.player_id);

    if (bot == nullptr) {
        return;
    }

    std::vector<const bot_context_entry *> matching;

    for (const bot_context_entry &entry : bot->context) {
        if (entry.ordinal < request.before_ordinal) {
            matching.push_back(&entry);
        }
    }

    if (matching.size() > request.count) {
        matching.erase(matching.begin(),
                       matching.end() -
                           static_cast<std::ptrdiff_t>(request.count));
    }

    for (const bot_context_entry *entry : matching) {
        message_bot_entry message{};
        message.player_id = bot->player_id;
        message.ordinal = entry->ordinal;
        message.kind = static_cast<std::uint8_t>(entry->kind);
        wire_copy(message.speaker, sizeof(message.speaker), entry->speaker);

        wire_copy(message.text, sizeof(message.text),
                  clip_entry_text(entry->text));

        state.send(to_peer, msg::BotEntry, &message, sizeof(message));
    }
}

void bot_update(server_state &state) {
    for (server_bot &bot : state.bots) {
        if (bot.status == bot_status::WaitingSync) {
            bot_enter(state, bot);
        }
    }

    for (server_bot &bot : state.bots) {
        if (bot.status == bot_status::Joined ||
            bot.status == bot_status::Thinking) {
            bot_speech_update(state, bot);
            bot_brain_update(state, bot);
        }
    }
}

namespace server_detail {

void handle_bot_add(server_state &state, server_peer &peer,
                    const message_claim &claim) {
    if (!holds_slot(peer)) {
        return;
    }

    bot_add(state, claim, peer.id);
}

void handle_bot_list(server_state &state, server_peer &peer) {
    if (!holds_slot(peer) || !peer.admin) {
        return;
    }

    bot_announce_list(state, peer.id);
}

void handle_bot_history(server_state &state, server_peer &peer,
                        const message_bot_request &request) {
    if (!holds_slot(peer) || !peer.admin) {
        return;
    }

    bot_send_history(state, peer.id, request);
}

} // namespace server_detail

std::uint32_t member_count(const server_state &state) {
    std::uint32_t count = 0;

    for (const server_peer &peer : state.peers) {
        if (holds_slot(peer) && peer.joined) {
            ++count;
        }
    }

    return count + static_cast<std::uint32_t>(state.bots.size());
}

} // namespace mano::game::net
