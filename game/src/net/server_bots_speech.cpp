#include "mano/game/net/server_bots.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/utf8.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/media/audio.h"

#include "mano/game/assets/online_voice.h"

#include "mano/game/net/server.h"
#include "mano/game/net/server_bots_internal.h"
#include "mano/game/net/server_internal.h"

namespace mano::game::net {
namespace {

/** The jitter a speech trigger adds on top of the speaking time, so bots
    hearing one utterance answer at different moments. */
constexpr std::uint64_t bot_trigger_jitter_min_ms = 1000;

constexpr std::uint64_t bot_trigger_jitter_max_ms = 3000;

/** Per-glyph speaking time the voice estimate pays; wide CJK glyphs speak
    slower than Latin ones. */
constexpr std::uint64_t bot_voice_cjk_ms = 300;

constexpr std::uint64_t bot_voice_other_ms = 75;

/** The estimate never falls below one short syllable, so a single Latin word
    still delays the trigger realistically. */
constexpr std::uint64_t bot_voice_minimum_ms = 200;

/** Whether one glyph reads as a wide CJK character: kana, Hangul, the CJK
    ideographs or a fullwidth form, all of which speak slower than Latin. */
bool wide_glyph(char32_t code) {
    return (code >= 0x1100u && code <= 0x11FFu) ||
           (code >= 0x2E80u && code <= 0x9FFFu) ||
           (code >= 0xAC00u && code <= 0xD7AFu) ||
           (code >= 0xF900u && code <= 0xFAFFu) ||
           (code >= 0xFF00u && code <= 0xFFEFu) ||
           (code >= 0x20000u && code <= 0x2FA1Fu);
}

/** The scheduling jitter of one speech trigger. */
std::uint64_t trigger_jitter() {
    static std::mt19937_64 generator{std::random_device{}()};

    return std::uniform_int_distribution<std::uint64_t>(
        bot_trigger_jitter_min_ms, bot_trigger_jitter_max_ms)(generator);
}

/** The name a presence is listed under: the character it plays, or its own
    nickname before it picked one. */
std::string presence_name(const message_player &info) {
    const std::string_view character =
        wire_text(info.character_name, name_capacity);

    if (!character.empty()) {
        return std::string{character};
    }

    return std::string{wire_text(info.nickname, name_capacity)};
}

} // namespace

bool bot_in_room(bot_status status) {
    return status == bot_status::Joined || status == bot_status::Thinking;
}

bool bot_scenes_audible(const data::map &map, std::int32_t from,
                        std::int32_t to) {
    if (from < 0 || to < 0 ||
        static_cast<std::size_t>(from) >= map.scenes.size() ||
        static_cast<std::size_t>(to) >= map.scenes.size()) {
        return false;
    }

    if (from == to) {
        return true;
    }

    const data::scene &source = map.scenes[static_cast<std::size_t>(from)];

    const data::scene &listener = map.scenes[static_cast<std::size_t>(to)];

    const engine::media::voice_gains gains = engine::media::compute_voice_gains(
        source.position, listener.position, 0.0f, 1.0f);

    return gains.left > 0.0f || gains.right > 0.0f;
}

std::uint64_t bot_voice_estimate_ms(std::string_view text, bool synthesis_on) {
    if (!synthesis_on || text.empty()) {
        return 0;
    }

    std::uint64_t total = 0;

    for (std::size_t offset = 0; offset < text.size();) {
        const engine::core::utf8_codepoint decoded =
            engine::core::utf8_decode(text, offset);

        total +=
            wide_glyph(decoded.code) ? bot_voice_cjk_ms : bot_voice_other_ms;

        offset += decoded.length;
    }

    return std::max(total, bot_voice_minimum_ms);
}

bool bot_utterance_perceived(const data::map *map, std::int32_t scene,
                             const std::vector<std::int32_t> &listener_scenes,
                             bool synthesis) {
    if (map != nullptr &&
        (scene < 0 || static_cast<std::size_t>(scene) >= map->scenes.size())) {
        return false;
    }

    for (const std::int32_t listener : listener_scenes) {
        if (listener == scene) {
            return true;
        }

        if (synthesis && map != nullptr &&
            bot_scenes_audible(*map, scene, listener)) {
            return true;
        }
    }

    return false;
}

std::vector<bot_presence> bot_presences(const std::vector<server_peer> &peers,
                                        const std::vector<server_bot> &bots,
                                        const std::vector<server_role> &roles,
                                        const server_state *state,
                                        std::uint32_t exclude_id) {
    std::vector<bot_presence> presences;

    for (const server_peer &peer : peers) {
        if (holds_slot(peer) && peer.ingame && !peer.observer) {
            data::gender_kind gender = data::gender_kind::Other;

            if (state != nullptr && state->owner != nullptr) {
                const play::player *player =
                    state->owner->player_by_id(peer.id);

                if (player != nullptr && player->character.loaded) {
                    gender = player->character.gender;
                }
            }

            presences.push_back(
                {peer.info.scene, presence_name(peer.info), gender, true});
        }
    }

    for (const server_bot &bot : bots) {
        if (bot_in_room(bot.status) && bot.player_id != exclude_id) {
            presences.push_back({bot.info.scene, bot_display_name(bot),
                                 bot.character.gender, true});
        }
    }

    for (const server_role &role : roles) {
        if (!role.unique || role.holder != 0) {
            continue;
        }

        std::string name = presence_name(role.info);

        if (name.empty()) {
            continue;
        }

        data::gender_kind gender = data::gender_kind::Other;

        if (state != nullptr) {
            const data::character *character =
                library_character_find(*state, role.character_id);

            if (character != nullptr) {
                gender = character->gender;
            }
        }

        presences.push_back({role.info.scene, std::move(name), gender, false});
    }

    return presences;
}

bool bot_speech_synthesized(const server_state &state, const server_bot &bot) {
    return state.owner != nullptr && state.owner->voice_synthesis &&
           state.owner->voice != nullptr &&
           assets::voice_source_available(
               state.owner->voice_backend.tts_online,
               state.owner->voice_backend.online.tts_provider,
               bot.character.voice, bot.character.fish_audio_voice);
}

void bot_hear_chat(server_state &state, std::uint32_t speaker_id,
                   std::int32_t scene, const std::string &speaker_name,
                   const std::string &text) {
    const data::map *map_data = server_map(state);

    if (map_data == nullptr || scene < 0 ||
        scene >= static_cast<std::int32_t>(max_scenes)) {
        return;
    }

    const std::uint64_t now = SDL_GetTicks();
    const std::uint64_t until = state.cooldown_until[scene];
    const std::uint64_t remaining = until > now ? until - now : 0;

    const bool synthesis = state.owner->voice_synthesis && state.owner->voice;

    const std::uint64_t trigger_at = now + remaining +
                                     bot_voice_estimate_ms(text, synthesis) +
                                     trigger_jitter();

    server_bot *speaker = nullptr;
    server_bot *first_in_scene = nullptr;

    for (server_bot &bot : state.bots) {
        if (bot.player_id == speaker_id) {
            speaker = &bot;
            continue;
        }

        if (!bot_in_room(bot.status)) {
            continue;
        }

        if (!bot_scenes_audible(*map_data, bot.info.scene, scene)) {
            continue;
        }

        bot_push_entry(state, bot, bot_entry_kind::Heard, speaker_name, text);

        if (bot.call_running) {
            continue;
        }

        if (bot.info.scene == scene) {
            if (first_in_scene == nullptr ||
                bot.player_id < first_in_scene->player_id) {
                first_in_scene = &bot;
            }

            continue;
        }

        bot.next_call_ticks = std::min(bot.next_call_ticks, trigger_at);
    }

    if (first_in_scene != nullptr) {
        first_in_scene->next_call_ticks =
            std::min(first_in_scene->next_call_ticks, trigger_at);
    }

    /* The speaker's own delivered utterance pulls in its next round the way
        a heard one does; the heartbeat reset in bot_brain_update deliberately
        runs before the finish that reaches here, so this shortening survives.
     */
    if (speaker != nullptr && !speaker->call_running) {
        speaker->next_call_ticks =
            std::min(speaker->next_call_ticks, trigger_at);
    }
}

bot_speak_outcome bot_speak(server_state &state, server_bot &bot,
                            const std::string &text) {
    if (!bot_in_room(bot.status) || text.empty()) {
        return bot_speak_outcome::Blocked;
    }

    if (bot.info.scene < 0 ||
        bot.info.scene >= static_cast<std::int32_t>(max_scenes)) {
        return bot_speak_outcome::Blocked;
    }

    const data::map *map_data = server_map(state);

    const std::vector<bot_presence> presences = bot_presences(
        state.peers, state.bots, state.roles, &state, bot.player_id);

    std::vector<std::int32_t> listener_scenes;
    listener_scenes.reserve(presences.size());

    for (const bot_presence &presence : presences) {
        if (presence.perceives) {
            listener_scenes.push_back(presence.scene);
        }
    }

    if (!bot_utterance_perceived(map_data, bot.info.scene, listener_scenes,
                                 bot_speech_synthesized(state, bot))) {
        bot_push_entry(state, bot, bot_entry_kind::Notice, std::string_view{},
                       "botsNoticeNobody");

        return bot_speak_outcome::NotPerceived;
    }

    const server_detail::chat_pipeline outcome = server_detail::chat_publish(
        state, bot.player_id, bot.info, bot.info.scene, text, bot.tone,
        &bot.character);

    if (outcome == server_detail::chat_pipeline::Cooldown) {
        return bot_speak_outcome::Cooldown;
    }

    if (outcome == server_detail::chat_pipeline::Blocked) {
        return bot_speak_outcome::Blocked;
    }

    bot_hear_chat(state, bot.player_id, bot.info.scene, bot.character_name,
                  text);

    return bot_speak_outcome::Delivered;
}

void bot_speech_update(server_state &state, server_bot &bot) {
    if (!bot.pending_move || SDL_GetTicks() < bot.pending_move_at_ticks) {
        return;
    }

    bot.pending_move = false;
    bot_move(state, bot, bot.pending_move_scene);
}

void bot_move(server_state &state, server_bot &bot, std::int32_t scene) {
    if (!bot_in_room(bot.status)) {
        return;
    }

    const data::map *map_data = server_map(state);

    if (map_data == nullptr || scene < 0 ||
        static_cast<std::size_t>(scene) >= map_data->scenes.size() ||
        scene == bot.info.scene) {
        return;
    }

    if (!map_data->scene_is_adjacent(static_cast<std::size_t>(bot.info.scene),
                                     static_cast<std::size_t>(scene))) {
        return;
    }

    for (server_peer &other : state.peers) {
        if (other.info.stand == bot.player_id) {
            other.info.stand = 0;
        }
    }

    const std::int32_t from_scene = bot.info.scene;

    bot.info.scene = scene;
    bot.info.stand = 0;
    bot_mirror_role(state, bot);
    broadcast_room(state);

    bot_observe_move(state, bot.player_id, bot_display_name(bot), from_scene,
                     scene);
}

void bot_set_expression(server_state &state, server_bot &bot,
                        std::uint32_t index) {
    if (!bot_in_room(bot.status) || index >= bot.expressions.size()) {
        return;
    }

    bot.info.expression = index;
    bot_mirror_role(state, bot);
    broadcast_room(state);
}

void bot_hear_broadcast(server_state &state, const std::string &text) {
    const std::string heard = engine::i18n::format(
        engine::i18n::key::botsBroadcastHeard, text.c_str());

    /** A broadcast opens the same cooldown in every scene as soon as it is
        handled, so an answer scheduled inside that window would be dropped as
        still cooling down; the reply has to wait the whole cooldown out. */
    const std::uint64_t trigger_at =
        SDL_GetTicks() + server_chat_cooldown_ms + trigger_jitter();

    std::array<server_bot *, max_scenes> first_in_scene{};

    for (server_bot &bot : state.bots) {
        if (!bot_in_room(bot.status)) {
            continue;
        }

        bot_push_entry(state, bot, bot_entry_kind::Observed, std::string_view{},
                       heard);

        if (bot.call_running || bot.info.scene < 0 ||
            bot.info.scene >= static_cast<std::int32_t>(max_scenes)) {
            continue;
        }

        server_bot *&chosen =
            first_in_scene[static_cast<std::size_t>(bot.info.scene)];

        if (chosen == nullptr || bot.player_id < chosen->player_id) {
            chosen = &bot;
        }
    }

    for (server_bot *chosen : first_in_scene) {
        if (chosen != nullptr) {
            chosen->next_call_ticks =
                std::min(chosen->next_call_ticks, trigger_at);
        }
    }
}

void bot_observe_move(server_state &state, std::uint32_t mover_id,
                      const std::string &mover_name, std::int32_t from_scene,
                      std::int32_t to_scene) {
    const data::map *map_data = server_map(state);

    if (map_data == nullptr || to_scene < 0 ||
        static_cast<std::size_t>(to_scene) >= map_data->scenes.size()) {
        return;
    }

    const std::string destination =
        map_data->scenes[static_cast<std::size_t>(to_scene)].name;

    const std::string observed =
        engine::i18n::format(engine::i18n::key::botsObservedMoved,
                             mover_name.c_str(), destination.c_str());

    for (server_bot &bot : state.bots) {
        if (!bot_in_room(bot.status) || bot.player_id == mover_id) {
            continue;
        }

        if (bot.info.scene != from_scene && bot.info.scene != to_scene) {
            continue;
        }

        bot_push_entry(state, bot, bot_entry_kind::Observed, mover_name,
                       observed);
    }
}

void bot_observe_join(server_state &state, const std::string &name,
                      std::uint32_t exclude_id) {
    const std::string observed = engine::i18n::format(
        engine::i18n::key::botsObservedJoined, name.c_str());

    for (server_bot &bot : state.bots) {
        if (bot_in_room(bot.status) && bot.player_id != exclude_id) {
            bot_push_entry(state, bot, bot_entry_kind::Observed,
                           std::string_view{}, observed);
        }
    }
}

void bot_observe_leave(server_state &state, const std::string &name,
                       std::uint32_t exclude_id) {
    const std::string observed =
        engine::i18n::format(engine::i18n::key::botsObservedLeft, name.c_str());

    for (server_bot &bot : state.bots) {
        if (bot_in_room(bot.status) && bot.player_id != exclude_id) {
            bot_push_entry(state, bot, bot_entry_kind::Observed,
                           std::string_view{}, observed);
        }
    }
}

} // namespace mano::game::net
