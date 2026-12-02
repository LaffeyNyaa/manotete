#include "mano/game/net/server.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"

#include "mano/game/assets/voice.h"
#include "mano/game/data/model.h"
#include "mano/game/net/moderation.h"
#include "mano/game/net/roles.h"
#include "mano/game/net/voice_prep.h"

namespace mano::game::net {
namespace {

/** An older hello ends after the protocol number, so a short packet is read
    only as far as the version and never as the newer layout. */
struct legacy_hello_version {
    std::uint32_t version;
};

static_assert(sizeof(legacy_hello_version) == 4);

std::string_view moderation_category_name(moderation_category category) {
    switch (category) {
    case moderation_category::ProhibitedWord:
        return engine::i18n::tr(engine::i18n::key::moderationCategoryWord);
    case moderation_category::Link:
        return engine::i18n::tr(engine::i18n::key::moderationCategoryLink);
    case moderation_category::Advertisement:
        return engine::i18n::tr(engine::i18n::key::moderationCategoryAd);
    default:
        return {};
    }
}

/** How many peers entered the room, which is the only count the capacity
    applies to: a peer still on the join screen holds no place. */
std::uint32_t joined_count(const server_state &state) {
    std::uint32_t count = 0;

    for (const server_peer &peer : state.peers) {
        if (holds_slot(peer) && peer.joined) {
            ++count;
        }
    }

    return count;
}

/** The wire flag of a stage the room serves online, zero unless the stage is
    enabled and online. */
std::uint8_t online_flag(bool enabled, bool online) {
    return enabled && online ? 1 : 0;
}

void reject_peer(server_state &state, server_peer &peer,
                 std::string_view reason) {
    const std::string text{engine::i18n::tr(reason)};

    engine::core::log_info(engine::i18n::key::logPlayerRejected, text.c_str());

    message_reject reject{};
    wire_copy(reject.reason, sizeof(reject.reason), reason);
    state.send(peer.id, msg::Reject, &reject, sizeof(reject));
    peer.disconnect_at = SDL_GetTicks() + server_kick_delay_ms;
}

void handle_hello(server_state &state, server_peer &peer,
                  const message_hello &hello) {
    /** A peer that has already been told to leave cannot claim a place while
        its disconnect waits for the rejection to reach it. */
    if (peer.hello || peer.disconnect_at != 0) {
        return;
    }

    if (hello.version != protocol_version) {
        reject_peer(state, peer, engine::i18n::key::netVersionMismatch);
        return;
    }

    if (!game_version_matches(hello, MANO_PROJECT_VERSION)) {
        reject_peer(state, peer, engine::i18n::key::netGameVersionMismatch);
        return;
    }

    if (joined_count(state) >= state.owner->capacity) {
        reject_peer(state, peer, engine::i18n::key::netRoomFull);
        return;
    }

    peer.hello = true;
    peer.info.id = peer.id;
    peer.info.resource_owner = 0;
    peer.info.scene = -1;
    peer.info.ping = 0;
    peer.info.in_game = 0;
    peer.info.joined = 0;
    peer.info.synced = 0;
    peer.info.expression = 0;
    peer.info.stand = 0;
    const std::string_view nickname = wire_text(hello.nickname, name_capacity);

    wire_copy(peer.info.nickname, sizeof(peer.info.nickname),
              nickname.empty()
                  ? engine::i18n::tr(engine::i18n::key::defaultNickname)
                  : nickname);

    peer.info.character_id[0] = '\0';
    peer.info.character_name[0] = '\0';

    message_welcome welcome{};
    welcome.player_id = peer.id;
    welcome.capacity = state.owner->capacity;
    welcome.voice_synthesis = state.owner->voice_synthesis ? 1 : 0;
    welcome.voice_translation = state.owner->voice_translation ? 1 : 0;
    welcome.has_thumbnail = state.has_thumbnail ? 1 : 0;
    welcome.host_characters = state.host_characters ? 1 : 0;

    welcome.voice_online = online_flag(state.owner->voice_synthesis,
                                       state.owner->voice_backend.tts_online);

    welcome.mt_online = online_flag(state.owner->voice_translation,
                                    state.owner->voice_backend.mt_online);

    if (state.has_thumbnail) {
        std::memcpy(welcome.thumbnail, state.thumbnail_hash.data(), hash_size);
    }

    wire_copy(welcome.room_name, sizeof(welcome.room_name),
              state.owner->room_name);

    wire_copy(welcome.map_id, sizeof(welcome.map_id), state.owner->map_id);

    wire_copy(welcome.map_name, sizeof(welcome.map_name),
              state.owner->map_name);

    state.send(peer.id, msg::Welcome, &welcome, sizeof(welcome));

    state.send_catalog(peer.id);
    roles_send(state, peer.id);
    broadcast_room(state);
}

/** Records that a peer entered the room, so every later snapshot lists it and
    the capacity counts it. Returns false when it was already a member. */
bool mark_joined(server_peer &peer) {
    if (peer.joined) {
        return false;
    }

    peer.joined = true;
    peer.info.joined = 1;

    engine::core::log_info(engine::i18n::key::logPlayerJoined,
                           static_cast<unsigned long long>(peer.id));

    return true;
}

/** A client tells the room it clicked into it, which is the moment it becomes
    a member: merely previewing the room on the join screen does not count. */
void handle_join(server_state &state, server_peer &peer) {
    if (!peer.hello || !mark_joined(peer)) {
        return;
    }

    broadcast_room(state);
}

/** Tells a player that the role it asked for is not available. */
void deny_claim(server_state &state, server_peer &peer,
                std::string_view character_id) {
    message_role_denied denied{};
    wire_copy(denied.character_id, sizeof(denied.character_id), character_id);
    state.send(peer.id, msg::RoleDenied, &denied, sizeof(denied));

    engine::core::log_warning(engine::i18n::key::logRoleDenied,
                              static_cast<unsigned long long>(peer.id),
                              std::string(character_id).c_str());
}

/** Binds a room-provided role, or refuses the claim when it is taken. */
bool claim_room_role(server_state &state, server_peer &peer,
                     std::string_view character_id) {
    server_role *role = role_find(state, character_id);

    if (role == nullptr || (role->unique && role->holder != 0)) {
        deny_claim(state, peer, character_id);
        return false;
    }

    wire_copy(peer.info.character_id, sizeof(peer.info.character_id),
              role->character_id);

    wire_copy(peer.info.character_name, sizeof(peer.info.character_name),
              role->name);

    peer.info.color[0] = role->color[0];
    peer.info.color[1] = role->color[1];
    peer.info.color[2] = role->color[2];

    peer.info.resource_owner = 0;
    peer.entered = true;
    roles_hold(state, *role, peer);
    return true;
}

/** Binds the claimed character to the peer and lets it enter the room. An
    empty claim joins as an observer, which plays no character. */
void handle_enter(server_state &state, server_peer &peer,
                  const message_claim &claim) {
    if (!peer.hello || peer.entered) {
        return;
    }

    /** Entering implies membership, or a client that skipped the join message
        would play in the room while missing from every player list. */
    mark_joined(peer);

    if (claim_empty(claim)) {
        peer.observer = true;
        peer.info.observer = 1;
        peer.info.resource_owner = 0;
        peer.entered = true;

        engine::core::log_info(engine::i18n::key::logObserverJoined,
                               static_cast<unsigned long long>(peer.id));

        broadcast_room(state);
        try_accept(state);
        return;
    }

    const std::string character_id{wire_text(claim.character_id, id_capacity)};

    if (state.host_characters) {
        if (!claim_room_role(state, peer, character_id)) {
            return;
        }
    } else {
        wire_copy(peer.info.character_id, sizeof(peer.info.character_id),
                  character_id);

        wire_copy(peer.info.character_name, sizeof(peer.info.character_name),
                  wire_text(claim.character_name, name_capacity));

        peer.info.color[0] = claim.color[0];
        peer.info.color[1] = claim.color[1];
        peer.info.color[2] = claim.color[2];

        peer.info.resource_owner = peer.id;
        peer.entered = true;
    }

    engine::core::log_info(engine::i18n::key::logRoleClaimed,
                           static_cast<unsigned long long>(peer.id),
                           character_id.c_str());

    broadcast_room(state);
    roles_broadcast(state);
    try_accept(state);
}

void handle_offer(server_state &state, server_peer &peer,
                  const message_upload_offer &offer) {
    if (!peer.hello || offer.rel[0] == '\0') {
        return;
    }

    message_upload_offer normalized = offer;

    const std::uint32_t self_owner =
        peer.info.resource_owner != 0 ? peer.info.resource_owner : peer.id;

    const bool is_character =
        normalized.kind ==
            static_cast<std::uint8_t>(resource_kind::CharacterJson) ||
        normalized.kind ==
            static_cast<std::uint8_t>(resource_kind::CharacterSprite) ||
        normalized.kind ==
            static_cast<std::uint8_t>(resource_kind::CharacterVoice);

    if (is_character) {
        if (state.host_characters) {
            if (peer.id != state.owner->self_id) {
                return;
            }

            normalized.owner = 0;
        } else {
            normalized.owner = self_owner;
        }
    } else if (normalized.owner != 0) {
        return;
    }

    server_catalog_entry *entry = state.catalog_add(normalized);

    if (entry == nullptr) {
        return;
    }

    entry->provider = peer.id;

    state.resource_ensure(entry->hash.data(), entry->size, entry->rel);

    if (peer.uploads_complete) {
        peer.uploads_complete = false;
    }

    message_catalog_entry message{};
    std::memcpy(message.hash, entry->hash.data(), hash_size);
    message.size = entry->size;
    message.owner = entry->owner;
    message.kind = entry->kind;
    wire_copy(message.rel, sizeof(message.rel), entry->rel);
    state.broadcast(msg::CatalogEntry, &message, sizeof(message), false);
}

/** Guesses the language of `text` from its codepoints. */
const char *sniff_language(const char *text) {
    const char *cursor = text;
    std::size_t remaining = std::strlen(text);

    while (remaining > 0) {
        const Uint32 codepoint = SDL_StepUTF8(&cursor, &remaining);

        if (codepoint == 0) {
            break;
        }

        if ((codepoint >= 0x3400 && codepoint <= 0x4DBF) ||
            (codepoint >= 0x4E00 && codepoint <= 0x9FFF) ||
            (codepoint >= 0xF900 && codepoint <= 0xFAFF) ||
            (codepoint >= 0x20000 && codepoint <= 0x3FA1F)) {
            return "zh";
        }

        if (codepoint >= 0x3040 && codepoint <= 0x30FF) {
            return "ja";
        }

        if ((codepoint >= 0x1100 && codepoint <= 0x11FF) ||
            (codepoint >= 0x3130 && codepoint <= 0x318F) ||
            (codepoint >= 0xA960 && codepoint <= 0xA97F) ||
            (codepoint >= 0xAC00 && codepoint <= 0xD7AF)) {
            return "ko";
        }

        if (codepoint >= 0x400 && codepoint <= 0x4FF) {
            return "ru";
        }
    }

    return "en";
}

/** Collects the glossary terms that appear in `text`. */
std::vector<data::term> match_terms(const char *text,
                                    const std::vector<data::term> &terms) {
    std::vector<data::term> matched;

    for (const data::term &term_data : terms) {
        if (!term_data.source.empty() &&
            std::strstr(text, term_data.source.c_str()) != nullptr) {
            matched.push_back(term_data);
        }
    }

    return matched;
}

void synthesize(session &session_data, std::uint32_t speaker,
                std::int32_t scene_data, const char *text,
                const session_character &character_data) {
    const char *language = sniff_language(text);
    const char *target_language = "";
    std::vector<data::term> terms;

    if (session_data.voice_translation &&
        character_data.speech_language > data::tts_language::Original &&
        character_data.speech_language < data::tts_language::Count) {
        const char *code = data::tts_code(character_data.speech_language);

        if (std::strcmp(language, code) != 0) {
            language = code;
            target_language = data::tts_name(character_data.speech_language);
            terms = match_terms(text, character_data.terms);
        }
    }

    session_data.voice->enqueue(speaker, scene_data, text, character_data.voice,
                                language, target_language, terms.data(),
                                terms.size());
}

void handle_chat(server_state &state, server_peer &peer,
                 const message_chat &chat) {
    if (!peer.ingame || peer.observer || peer.info.scene < 0 ||
        peer.info.scene >= static_cast<std::int32_t>(max_scenes)) {
        return;
    }

    const std::string text{wire_text(chat.text, chat_capacity)};

    if (text.empty()) {
        return;
    }

    const std::uint64_t now = SDL_GetTicks();
    const std::int32_t scene_data = peer.info.scene;
    const std::size_t slot = static_cast<std::size_t>(scene_data);

    if (state.cooldown_until[slot] > now) {
        send_cooldown(state, peer.id, scene_data);
        return;
    }

    const moderation_result review = review_chat(text);

    if (review.blocked) {
        message_chat_rejected rejected{};
        rejected.reason = static_cast<std::uint32_t>(review.category);
        state.send(peer.id, msg::ChatRejected, &rejected, sizeof(rejected));

        const std::string_view name =
            wire_text(peer.info.nickname, name_capacity);

        const std::string_view category_name =
            moderation_category_name(review.category);

        engine::core::log_warning(engine::i18n::key::logModerationBlocked,
                                  name.empty() ? "-" : name.data(),
                                  category_name.data());

        return;
    }

    state.cooldown_until[slot] = now + server_chat_cooldown_ms;

    message_chat message{};
    message.speaker = peer.id;
    wire_copy(message.text, sizeof(message.text), text);
    state.broadcast(msg::Chat, &message, sizeof(message), true);

    message_cooldown cooldown{};
    cooldown.scene = scene_data;
    cooldown.remaining_ms = server_chat_cooldown_ms;
    state.broadcast(msg::Cooldown, &cooldown, sizeof(cooldown), true);

    roles_remember(state, peer, text);

    if (state.owner->voice_synthesis && state.owner->voice) {
        const session_player *speaker = state.owner->player_by_id(peer.id);

        if (speaker != nullptr && !speaker->character.voice.empty()) {
            synthesize(*state.owner, peer.id, scene_data, text.c_str(),
                       speaker->character);
        }
    }
}

void handle_move(server_state &state, server_peer &peer,
                 const message_move &move) {
    if (!peer.ingame) {
        return;
    }

    const data::map *map_data = server_map(state);

    if (map_data == nullptr || move.scene < 0 ||
        static_cast<std::size_t>(move.scene) >= map_data->scenes.size()) {
        return;
    }

    if (move.scene != peer.info.scene) {
        if (!map_data->scene_is_adjacent(
                static_cast<std::size_t>(peer.info.scene),
                static_cast<std::size_t>(move.scene))) {
            return;
        }
    }

    for (server_peer &other : state.peers) {
        if (other.info.stand == peer.id) {
            other.info.stand = 0;
        }
    }

    peer.info.scene = move.scene;
    peer.info.stand = 0;
    roles_mirror(state, peer);
    send_cooldown(state, peer.id, peer.info.scene);
    broadcast_room(state);
}

/** Moves an observer's listener to the scene of one room presence, without
    requiring an adjacent scene: an observer walks nowhere and only watches. */
void handle_teleport(server_state &state, server_peer &peer,
                     const message_teleport &teleport) {
    if (!peer.ingame || !peer.observer) {
        return;
    }

    std::int32_t scene = -1;

    if (server_peer *target = peer_find(state, teleport.target)) {
        if (target->ingame && !target->observer) {
            scene = target->info.scene;
        }
    } else if (const server_role *role =
                   role_of_virtual(state, teleport.target);
               role != nullptr && role->unique && role->holder == 0) {
        scene = role->info.scene;
    }

    const data::map *map_data = server_map(state);

    if (scene < 0 || map_data == nullptr ||
        static_cast<std::size_t>(scene) >= map_data->scenes.size() ||
        scene == peer.info.scene) {
        return;
    }

    peer.info.scene = scene;
    peer.info.stand = 0;
    broadcast_room(state);
}

void handle_stand(server_state &state, server_peer &peer,
                  const message_stand &stand) {
    if (!peer.ingame || peer.observer) {
        return;
    }

    if (stand.target == 0 || stand.target == peer.id) {
        peer.info.stand = 0;

        for (server_peer &other : state.peers) {
            if (other.info.stand == peer.id) {
                other.info.stand = 0;
            }
        }

        broadcast_room(state);
        return;
    }

    message_player target{};

    if (server_peer *peer_target = peer_find(state, stand.target)) {
        if (!peer_target->ingame) {
            return;
        }

        target = peer_target->info;
    } else {
        const server_role *role = role_of_virtual(state, stand.target);

        if (role == nullptr || !role->unique || role->holder != 0) {
            return;
        }

        target = role->info;
    }

    if (target.scene != peer.info.scene) {
        return;
    }

    if (group_members(state, group_key(target), peer.info.scene) >=
        server_max_group) {
        return;
    }

    peer.info.stand = stand.target;
    broadcast_room(state);
}

void handle_expression(server_state &state, server_peer &peer,
                       const message_expression &expression_data) {
    if (!peer.ingame || peer.observer) {
        return;
    }

    peer.info.expression = expression_data.index;
    roles_mirror(state, peer);
    broadcast_room(state);
}

void handle_admin_login(server_state &state, server_peer &peer,
                        const message_admin_login &login) {
    message_admin_result result{};

    result.ok =
        std::strcmp(login.password, state.owner->admin_password.c_str()) == 0
            ? 1
            : 0;

    peer.admin = result.ok != 0;
    state.send(peer.id, msg::AdminResult, &result, sizeof(result));
}

void handle_kick(server_state &state, server_peer &peer,
                 const message_kick &kick) {
    if (!peer.admin || kick.target == 0 || kick.target == peer.id) {
        return;
    }

    server_peer *target = peer_find(state, kick.target);

    if (target == nullptr) {
        return;
    }

    message_kicked kicked{};
    state.send(target->id, msg::Kicked, &kicked, sizeof(kicked));
    target->disconnect_at = SDL_GetTicks() + server_kick_delay_ms;

    engine::core::log_info(engine::i18n::key::logPlayerKicked,
                           static_cast<unsigned long long>(target->id));
}

void handle_pong(server_state &state, server_peer &peer,
                 const message_ping &pong) {
    if (peer.ping_sent == 0 || pong.token != peer.ping_token) {
        return;
    }

    const std::uint64_t now = SDL_GetTicks();

    peer.info.ping = static_cast<std::uint16_t>(
        std::min<std::uint64_t>(now - peer.ping_sent, UINT16_MAX));

    peer.ping_sent = 0;
    broadcast_room(state);
}

} // namespace

server_peer *peer_find(server_state &state, std::uint32_t id) {
    for (server_peer &peer : state.peers) {
        if (peer.id == id) {
            return &peer;
        }
    }

    return nullptr;
}

/** A peer pending its disconnect grace still counts as a room member. */
bool holds_slot(const server_peer &peer) {
    return peer.hello && peer.disconnect_at == 0;
}

/** Returns the selected map from the local data directory. */
const data::map *server_map(const server_state &state) {
    const session &session_data = *state.owner;

    if (session_data.map_index >= session_data.game->data->maps().size()) {
        return nullptr;
    }

    return &session_data.game->data->maps()[session_data.map_index];
}

void broadcast_room(server_state &state) {
    message_room_state room{};
    wire_copy(room.room_name, sizeof(room.room_name), state.owner->room_name);
    wire_copy(room.map_id, sizeof(room.map_id), state.owner->map_id);
    wire_copy(room.map_name, sizeof(room.map_name), state.owner->map_name);
    room.capacity = state.owner->capacity;
    room.global_music_index = state.owner->global_music_index;
    room.voice_synthesis = state.owner->voice_synthesis ? 1 : 0;
    room.voice_translation = state.owner->voice_translation ? 1 : 0;

    room.voice_online = online_flag(state.owner->voice_synthesis,
                                    state.owner->voice_backend.tts_online);

    room.mt_online = online_flag(state.owner->voice_translation,
                                 state.owner->voice_backend.mt_online);

    for (const server_peer &peer : state.peers) {
        if (!holds_slot(peer) || !peer.joined || room.count >= max_players) {
            continue;
        }

        room.players[room.count++] = peer.info;
    }

    roles_fill_room(state, room);

    state.broadcast(msg::RoomState, &room, sizeof(room), false);
}

void broadcast_global_music(session &session_data, std::uint32_t index) {
    apply_global_music(session_data, index);

    if (session_data.server_state == nullptr) {
        return;
    }

    message_global_music message{};
    message.index = index;

    session_data.server_state->broadcast(msg::GlobalMusic, &message,
                                         sizeof(message), false);
}

/** Removes the peer at `index` and cleans up everything it owned. */
void remove_peer(server_state &state, std::size_t index) {
    server_peer &peer = state.peers[index];
    const std::uint32_t id = peer.id;

    const std::uint32_t owner =
        peer.info.resource_owner != 0 ? peer.info.resource_owner : id;

    const bool was_member = peer.hello || peer.joined;

    if (state.uploading && state.uploading_peer == id) {
        server_resource *resource =
            state.resource_find(state.uploading_hash.data());

        if (resource != nullptr && !resource->available) {
            resource->incoming.clear();
            resource->incoming_chunks = 0;
            resource->incoming_chunk_count = 0;
        }

        state.uploading = false;
        state.uploading_peer = 0;
        state.uploading_hash.fill(0);
    }

    std::erase_if(state.catalog, [owner](const server_catalog_entry &entry) {
        return entry.owner == owner;
    });

    server_role *role = role_of_peer(state, id);

    if (role != nullptr) {
        roles_release(state, *role);
    }

    state.peers.erase(state.peers.begin() + static_cast<std::ptrdiff_t>(index));

    for (server_peer &other : state.peers) {
        if (other.info.stand == id) {
            other.info.stand = 0;
        }
    }

    if (was_member) {
        message_catalog_remove remove{};
        remove.owner = id;
        state.broadcast(msg::CatalogRemove, &remove, sizeof(remove), false);
        broadcast_room(state);

        if (role != nullptr) {
            roles_broadcast(state);
        }
    }

    state.service_uploads();
    try_accept(state);
}

void receive(server_state &state, std::uint32_t peer_id, std::uint32_t type,
             const void *data, std::size_t size) {
    server_peer *peer = peer_find(state, peer_id);

    if (peer == nullptr) {
        return;
    }

    const auto kind = static_cast<msg>(type);

    if (kind == msg::Hello && size < sizeof(message_hello)) {
        if (peer->disconnect_at == 0 && size >= sizeof(legacy_hello_version)) {
            const auto *legacy =
                static_cast<const legacy_hello_version *>(data);

            if (legacy->version != protocol_version) {
                reject_peer(state, *peer,
                            engine::i18n::key::netVersionMismatch);

                return;
            }
        }

        return;
    }

    if (size < message_min_size(kind)) {
        return;
    }

    switch (kind) {
    case msg::Hello:
        handle_hello(state, *peer, *static_cast<const message_hello *>(data));
        break;
    case msg::UploadOffer:
        handle_offer(state, *peer,
                     *static_cast<const message_upload_offer *>(data));

        break;
    case msg::UploadEnd:
        peer->manifest_done = true;
        state.service_uploads();
        try_accept(state);
        break;
    case msg::UploadDone:
        state.handle_upload_done(*peer);
        break;
    case msg::ResourcePart:
        state.handle_upload_part(
            *peer, *static_cast<const message_resource_part *>(data), size);

        break;
    case msg::ResourceNeed:
        state.handle_resource_need(
            *peer, *static_cast<const message_resource_need *>(data));

        break;
    case msg::CatalogState:
        peer->missing =
            static_cast<const message_catalog_state *>(data)->missing;

        try_accept(state);
        break;
    case msg::Enter:
        handle_enter(state, *peer, *static_cast<const message_claim *>(data));
        break;
    case msg::Join:
        handle_join(state, *peer);
        break;
    case msg::Ready:
        peer->ready = true;
        try_accept(state);
        break;
    case msg::Chat:
        handle_chat(state, *peer, *static_cast<const message_chat *>(data));
        break;
    case msg::Move:
        handle_move(state, *peer, *static_cast<const message_move *>(data));
        break;
    case msg::Teleport:
        handle_teleport(state, *peer,
                        *static_cast<const message_teleport *>(data));

        break;
    case msg::Stand:
        handle_stand(state, *peer, *static_cast<const message_stand *>(data));
        break;
    case msg::Expression:
        handle_expression(state, *peer,
                          *static_cast<const message_expression *>(data));

        break;
    case msg::AdminLogin:
        handle_admin_login(state, *peer,
                           *static_cast<const message_admin_login *>(data));

        break;
    case msg::Kick:
        handle_kick(state, *peer, *static_cast<const message_kick *>(data));
        break;
    case msg::Pong:
        handle_pong(state, *peer, *static_cast<const message_ping *>(data));
        break;
    default:
        break;
    }
}

} // namespace mano::game::net
