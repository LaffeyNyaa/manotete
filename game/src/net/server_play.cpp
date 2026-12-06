#include "mano/game/net/server.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"

#include "mano/game/assets/online_voice.h"
#include "mano/game/data/model.h"

#include "mano/game/net/moderation.h"
#include "mano/game/net/server_internal.h"

namespace mano::game::net {
namespace {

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

/** The name a bot's context uses for a speaker: the character it plays, or
    the player's own nickname before it picked one. */
std::string speaker_name(const message_player &info) {
    const std::string_view character =
        wire_text(info.character_name, name_capacity);

    if (!character.empty()) {
        return std::string{character};
    }

    return std::string{wire_text(info.nickname, name_capacity)};
}

} // namespace

namespace server_detail {

chat_pipeline chat_publish(server_state &state, std::uint32_t speaker_id,
                           const message_player &info, std::int32_t scene,
                           std::string_view text, data::tts_tone tone,
                           const session_character *character) {
    if (scene < 0 || static_cast<std::size_t>(scene) >= max_scenes) {
        return chat_pipeline::Blocked;
    }

    const std::uint64_t now = SDL_GetTicks();
    const std::size_t slot = static_cast<std::size_t>(scene);

    if (state.cooldown_until[slot] > now) {
        return chat_pipeline::Cooldown;
    }

    const moderation_result review = review_chat(text);

    if (review.blocked) {
        if (server_peer *speaker = peer_find(state, speaker_id);
            speaker != nullptr) {
            message_chat_rejected rejected{};
            rejected.reason = static_cast<std::uint32_t>(review.category);

            state.send(speaker->id, msg::ChatRejected, &rejected,
                       sizeof(rejected));
        }

        const std::string_view name = wire_text(info.nickname, name_capacity);

        const std::string nickname{name.empty() ? std::string_view{"-"} : name};

        const std::string category_name{
            moderation_category_name(review.category)};

        engine::core::log_warning(engine::i18n::key::logModerationBlocked,
                                  nickname.c_str(), category_name.c_str());

        return chat_pipeline::Blocked;
    }

    state.cooldown_until[slot] = now + server_chat_cooldown_ms;

    const session_character *voice_character = character;

    if (voice_character == nullptr) {
        if (const session_player *speaker =
                state.owner->player_by_id(speaker_id);
            speaker != nullptr) {
            voice_character = &speaker->character;
        }
    }

    std::uint32_t utterance = 0;

    if (state.owner->voice_synthesis && state.owner->voice &&
        voice_character != nullptr &&
        assets::voice_source_available(
            state.owner->voice_backend.tts_online,
            state.owner->voice_backend.online.tts_provider,
            voice_character->voice, voice_character->fish_audio_voice)) {
        utterance = synthesize(*state.owner, speaker_id, scene,
                               std::string{text}, *voice_character, tone);
    }

    message_chat message{};
    message.speaker = speaker_id;
    message.utterance = utterance;
    message.tone = static_cast<std::uint8_t>(tone);
    wire_copy(message.text, sizeof(message.text), text);
    state.broadcast(msg::Chat, &message, sizeof(message), true);

    message_cooldown cooldown{};
    cooldown.scene = scene;
    cooldown.remaining_ms = server_chat_cooldown_ms;
    state.broadcast(msg::Cooldown, &cooldown, sizeof(cooldown), true);

    /** A bot holds its role under its player id the way a peer does, so the
        same retention path serves both; a temporary peer view carries the
        speaker's wire identity into it. */
    server_peer holder{};

    holder.id = speaker_id;
    holder.info = info;
    roles_remember(state, holder, text, utterance != 0);

    return chat_pipeline::Published;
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

    const std::int32_t scene = peer.info.scene;

    data::tts_tone tone = static_cast<data::tts_tone>(chat.tone);

    if (tone >= data::tts_tone::Count) {
        tone = data::tts_tone::Default;
    }

    const chat_pipeline outcome =
        chat_publish(state, peer.id, peer.info, scene, text, tone, nullptr);

    switch (outcome) {
    case chat_pipeline::Cooldown:
        send_cooldown(state, peer.id, scene);
        return;
    case chat_pipeline::Blocked:
        return;
    case chat_pipeline::Published:
        break;
    }

    bot_hear_chat(state, peer.id, scene, speaker_name(peer.info), text);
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

    const std::int32_t from_scene = peer.info.scene;

    peer.info.scene = move.scene;
    peer.info.stand = 0;
    roles_mirror(state, peer);
    send_cooldown(state, peer.id, peer.info.scene);
    broadcast_room(state);

    /** An observer is no room presence the bots can perceive, so its
        listener's relocation is not an event they would see. */
    if (from_scene != move.scene && !peer.observer) {
        bot_observe_move(state, peer.id, speaker_name(peer.info), from_scene,
                         move.scene);
    }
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
                       const message_expression &expression) {
    if (!peer.ingame || peer.observer) {
        return;
    }

    peer.info.expression = expression.index;
    roles_mirror(state, peer);
    broadcast_room(state);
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

} // namespace server_detail
} // namespace mano::game::net
