#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/moderation.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_internal.h"
#include "manotete/game/net/server_standing.h"

namespace manotete::game::net {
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
} // namespace

namespace server_detail {
chat_pipeline chat_publish(server_state &state, std::uint32_t speaker_id,
                           const message_player &info, std::int32_t scene,
                           std::string_view text, data::tts_tone tone,
                           const session_character *character,
                           const play::preset *preset,
                           std::uint8_t preset_field,
                           std::uint32_t *published_utterance) {
    if (scene < 0 || std::cmp_greater_equal(scene, max_scenes)) {
        return chat_pipeline::Blocked;
    }

    const std::uint64_t now = SDL_GetTicks();
    const auto slot = static_cast<std::size_t>(scene);

    if (state.cooldown_until.at(slot) > now) {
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

        const std::string_view name = wire_text(info.nickname);

        const std::string nickname{name.empty() ? std::string_view{"-"} : name};

        const std::string category_name{
            moderation_category_name(review.category)};

        engine::core::log_warning(engine::i18n::key::logModerationBlocked,
                                  nickname.c_str(), category_name.c_str());

        return chat_pipeline::Blocked;
    }

    state.cooldown_until.at(slot) = now + server_chat_cooldown_ms;

    cancel_preset_voice(state, speaker_id);

    const bool preset_voiced = preset != nullptr && !preset->voice.empty();

    std::uint32_t utterance = 0;

    if (preset_voiced) {
        utterance = state.next_preset_utterance++;

        if (state.next_preset_utterance == 0) {
            state.next_preset_utterance = preset_utterance_base;
        }
    } else {
        const session_character *voice_character = character;

        if (voice_character == nullptr) {
            if (const session_player *speaker =
                    state.owner->player_by_id(speaker_id);
                speaker != nullptr) {
                voice_character = &speaker->character;
            }
        }

        if (state.owner->voice_synthesis && state.owner->voice &&
            voice_character != nullptr &&
            assets::voice_source_available({
                .provider = state.owner->voice_backend.online.tts_provider,
                .sample = voice_character->voice,
                .reference_id = voice_character->fish_audio_voice,
            })) {
            utterance = synthesize(*state.owner, speaker_id, scene, text,
                                   *voice_character, tone, 0);
        }
    }

    message_chat message{};
    message.speaker = speaker_id;
    message.utterance = utterance;
    message.tone = static_cast<std::uint8_t>(tone);
    message.preset = preset_field;
    message.preset_voiced = preset_voiced ? 1 : 0;
    wire_copy(message.text, text);
    state.broadcast(msg::Chat, &message, sizeof(message), true);

    message_cooldown cooldown{};
    cooldown.scene = scene;
    cooldown.remaining_ms = server_chat_cooldown_ms;

    std::vector<std::uint8_t> cooldown_packet;
    encode_cooldown_batch({&cooldown, 1}, cooldown_packet);

    state.broadcast(msg::Cooldown, cooldown_packet.data(),
                    cooldown_packet.size(), true);

    // A bot holds its role under its player id the way a peer does, so the
    // same retention path serves both; a temporary peer view carries the
    // speaker's wire identity into it.
    server_peer holder{};

    holder.id = speaker_id;
    holder.info = info;
    roles_remember(state, holder, text, utterance != 0, preset_voiced);

    if (preset_voiced) {
        start_preset_voice(
            state,
            {.utterance = utterance, .speaker = speaker_id, .scene = scene},
            preset->voice);
    }

    if (utterance != 0) {
        voice_stream_publish(
            state,
            {.utterance = utterance, .speaker = speaker_id, .scene = scene},
            now);
    }

    if (published_utterance != nullptr) {
        *published_utterance = utterance;
    }

    return chat_pipeline::Published;
}

void handle_chat(server_state &state, server_peer &peer,
                 const message_chat &chat) {
    if (!peer.ingame || peer.observer || peer.info.scene < 0 ||
        std::cmp_greater_equal(peer.info.scene, max_scenes)) {
        return;
    }

    const std::string text{wire_text(chat.text)};

    const std::int32_t scene = peer.info.scene;

    auto tone = static_cast<data::tts_tone>(chat.tone);

    if (tone >= data::tts_tone::Count) {
        tone = data::tts_tone::Default;
    }

    // A preset names the character's own recorded line, so its stored text is
    // authoritative over whatever the client typed and the host resolves its
    // voice file from the player it loaded. An unknown preset is dropped like
    // any other malformed claim.
    const play::preset *preset = nullptr;

    std::uint8_t preset_field = 0;
    std::string spoken_text = text;

    if (chat.preset != 0) {
        const session_player *speaker = state.owner->player_by_id(peer.id);
        const std::size_t index = chat.preset - 1;

        if (speaker == nullptr || index >= speaker->character.presets.size()) {
            return;
        }

        preset = &speaker->character.presets.at(index);
        preset_field = chat.preset;
        spoken_text = preset->text;
    }

    if (spoken_text.empty()) {
        return;
    }

    std::uint32_t utterance = 0;

    const chat_pipeline outcome =
        chat_publish(state, peer.id, peer.info, scene, spoken_text, tone,
                     nullptr, preset, preset_field, &utterance);

    switch (outcome) {
    case chat_pipeline::Cooldown:
        send_cooldown(state, peer);
        return;
    case chat_pipeline::Blocked:
        return;
    case chat_pipeline::Published:
        break;
    }

    bot_hear_chat(state, {.speaker_id = peer.id, .scene = scene},
                  presence_name(peer.info), spoken_text, utterance);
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

    if (move.scene != peer.info.scene &&
        !map_data->scene_is_adjacent(static_cast<std::size_t>(peer.info.scene),
                                     static_cast<std::size_t>(move.scene))) {
        return;
    }

    if (!state_change_due(peer.state_change_ticks, SDL_GetTicks())) {
        return;
    }

    // A move takes only the mover out of its group: where a character stands
    // on the map is not why its companions chose to group with it, so the
    // members it anchored keep standing together under one of themselves.
    standing_leave(state, peer.info);

    const std::int32_t from_scene = peer.info.scene;

    peer.info.scene = move.scene;
    peer.info.stand = 0;
    roles_mirror(state, peer);
    send_cooldown(state, peer);
    request_room_refresh(state);

    // An observer is no room presence the bots can perceive, so its
    // listener's relocation is not an event they would see.
    if (from_scene != move.scene && !peer.observer) {
        bot_observe_move(state, peer.id, presence_name(peer.info), from_scene,
                         move.scene);
    }
}

/// Moves an observer's listener to the scene of one room presence, without
/// requiring an adjacent scene: an observer walks nowhere and only watches.
void handle_teleport(server_state &state, server_peer &peer,
                     const message_teleport &teleport) {
    if (!peer.ingame || !peer.observer) {
        return;
    }

    std::int32_t scene = no_scene_wire;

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

    if (!state_change_due(peer.state_change_ticks, SDL_GetTicks())) {
        return;
    }

    // An observer holds no group: nobody may group with it, so this normally
    // changes nothing, but a pointer left over from before it started watching
    // would otherwise strand the members hanging off it.
    standing_leave(state, peer.info);

    peer.info.scene = scene;
    peer.info.stand = 0;
    request_room_refresh(state);
}

void handle_stand(server_state &state, server_peer &peer,
                  const message_stand &stand) {
    if (!peer.ingame || peer.observer) {
        return;
    }

    if (!state_change_due(peer.state_change_ticks, SDL_GetTicks())) {
        return;
    }

    if (stand.target == 0 || stand.target == peer.id) {
        standing_leave(state, peer.info);
        peer.info.stand = 0;

        request_room_refresh(state);
        return;
    }

    message_player target{};

    if (server_peer *peer_target = peer_find(state, stand.target)) {
        // An observer is invisible to everybody and stands nowhere, so no
        // group may form around it: a client naming one is refused as the menu
        // that hides it is already written.
        if (!peer_target->ingame || peer_target->observer) {
            return;
        }

        target = peer_target->info;
    } else if (const server_role *role = role_of_virtual(state, stand.target);
               role != nullptr) {
        if (!role->unique || role->holder != 0) {
            return;
        }

        target = role->info;
    } else if (const server_bot *bot = bot_find(state, stand.target);
               bot != nullptr) {
        // A computer player stands like any other presence: it anchors its
        // group alone, so naming it moves the requester onto the bot's own
        // id, and only a bot that has entered the room holds a place to join.
        if (!bot_in_room(bot->status)) {
            return;
        }

        target = bot->info;
    } else {
        return;
    }

    if (!standing_join(state, peer, target)) {
        return;
    }

    request_room_refresh(state);
}

void handle_expression(server_state &state, server_peer &peer,
                       const message_expression &expression) {
    if (!peer.ingame || peer.observer) {
        return;
    }

    if (!state_change_due(peer.state_change_ticks, SDL_GetTicks())) {
        return;
    }

    peer.info.expression = expression.index;
    roles_mirror(state, peer);
    request_room_refresh(state);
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
    request_room_refresh(state);
}
} // namespace server_detail
} // namespace manotete::game::net
