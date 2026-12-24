#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <random>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_internal.h"
#include "manotete/game/net/server_internal.h"
#include "manotete/game/net/server_standing.h"
#include "manotete/game/play/voice_rules.h"

namespace manotete::game::net {
namespace {
constexpr std::uint64_t bot_trigger_jitter_min_ms = 1000;
constexpr std::uint64_t bot_trigger_jitter_max_ms = 3000;
constexpr std::size_t bot_log_preview_bytes = 120;

struct trigger_jitter_source {
    static trigger_jitter_source &instance() {
        static trigger_jitter_source instance;
        return instance;
    }

    std::uint64_t draw() {
        return std::uniform_int_distribution<std::uint64_t>(
            bot_trigger_jitter_min_ms, bot_trigger_jitter_max_ms)(generator);
    }

    std::mt19937_64 generator{std::random_device{}()};
};

struct server_bots_speech_io1 {
    static void bot_schedule_call(server_bot &bot, std::uint64_t trigger_at) {
        if (bot.next_call_ticks == 0) {
            bot.next_call_ticks = trigger_at;
            return;
        }

        bot.next_call_ticks = std::min(bot.next_call_ticks, trigger_at);
    }

    static bot_voice_wait &voice_wait_slot(server_bot &bot,
                                           std::size_t ordinal) {
        return bot.voice_waits.at((bot.voice_wait_head + ordinal) %
                                  bot_voice_wait_limit);
    }

    static void bot_voice_wait_push(server_bot &bot, const bot_voice_wait &wait,
                                    std::uint64_t cooldown_end) {
        if (wait.utterance == 0) {
            const std::uint64_t now = SDL_GetTicks();

            const std::uint64_t remaining =
                cooldown_end > now ? cooldown_end - now : 0;

            bot_schedule_call(bot,
                              now + remaining +
                                  trigger_jitter_source::instance().draw());

            return;
        }

        if (bot.voice_wait_count >= bot_voice_wait_limit) {
            bot.voice_wait_head =
                (bot.voice_wait_head + 1U) % bot_voice_wait_limit;

            --bot.voice_wait_count;
        }

        voice_wait_slot(bot, bot.voice_wait_count++) = wait;
    }
};
} // namespace

void server_state::bot_resolve_voice_waits(server_bot &bot) {
    if (bot.voice_wait_count == 0) {
        return;
    }

    std::uint64_t latest = bot.voice_wait_after_ticks;
    std::size_t kept = 0;

    for (std::size_t index = 0; index < bot.voice_wait_count; ++index) {
        const bot_voice_wait wait =
            server_bots_speech_io1::voice_wait_slot(bot, index);

        const std::optional<std::uint64_t> finished_at =
            voice_stream_finished_at(wait.utterance);

        if (!finished_at.has_value()) {
            server_bots_speech_io1::voice_wait_slot(bot, kept++) = wait;
            continue;
        }

        if (wait.scene.has_value()) {
            latest = std::max(
                latest,
                cooldown_until().at(static_cast<std::size_t>(*wait.scene)));
        }

        latest = std::max(latest, *finished_at);
    }

    bot.voice_wait_count = kept;

    if (kept != 0) {
        bot.voice_wait_after_ticks = latest;
        return;
    }

    if (latest != 0) {
        server_bots_speech_io1::bot_schedule_call(
            bot, latest + trigger_jitter_source::instance().draw());

        // A heartbeat that was already due may only move back up to the real
        // audio end, never in front of it.
        bot.next_call_ticks = std::max(bot.next_call_ticks, latest);
    }

    bot.voice_wait_after_ticks = 0;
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

    const data::scene &source = map.scenes.at(static_cast<std::size_t>(from));

    const data::scene &listener = map.scenes.at(static_cast<std::size_t>(to));

    const engine::media::voice_listener at_listener = {
        .position = listener.position,
        .yaw = 0.0F,
    };

    const engine::media::voice_gains gains =
        play::compute_voice_gains(source.position, at_listener, 1.0F);

    return gains.left > 0.0F || gains.right > 0.0F;
}

bool bot_utterance_perceived(
    const data::map *map, std::int32_t scene,
    const std::vector<std::optional<std::int32_t>> &listener_scenes,
    bool synthesis) {
    if (map != nullptr &&
        (scene < 0 || static_cast<std::size_t>(scene) >= map->scenes.size())) {
        return false;
    }

    return std::ranges::any_of(
        listener_scenes,
        [map, scene, synthesis](const std::optional<std::int32_t> &listener) {
            return (listener.has_value() && *listener == scene) ||
                   (synthesis && map != nullptr && listener.has_value() &&
                    bot_scenes_audible(*map, scene, *listener));
        });
}

namespace {
/// The gender of a peer's loaded character; a remote player whose card has
/// not landed yet is kept as Other, the same default the drawer uses.
/// @param state Read-only state consulted for this frame.
/// @param peer_id Count or index used by peer id.
data::gender_kind peer_gender(const server_state *state,
                              std::uint32_t peer_id) {
    if (state == nullptr || state->owner() == nullptr) {
        return data::gender_kind::Other;
    }

    const play::player *player = state->owner()->room().player_by_id(peer_id);

    if (player == nullptr || !player->character.loaded) {
        return data::gender_kind::Other;
    }

    return player->character.gender;
}

/// The gender the library copy of a reserved unique role carries.
/// @param state Read-only state consulted for this frame.
/// @param character_id Borrowed UTF-8 text; must outlive the call.
data::gender_kind role_gender(const server_state *state,
                              std::string_view character_id) {
    if (state == nullptr) {
        return data::gender_kind::Other;
    }

    const data::character *character =
        state->library_character_find(character_id);

    return character != nullptr ? character->gender : data::gender_kind::Other;
}
} // namespace

std::vector<bot_presence> bot_presences(const std::vector<server_peer> &peers,
                                        const std::vector<server_bot> &bots,
                                        const std::vector<server_role> &roles,
                                        const server_state *state,
                                        std::uint32_t exclude_id) {
    std::vector<bot_presence> presences;

    for (const server_peer &peer : peers) {
        if (holds_slot(peer) && peer.ingame && !peer.observer) {
            presences.push_back({
                .scene = peer.info.scene,
                .name = server_detail::presence_name(peer.info),
                .gender = peer_gender(state, peer.id),
                .perceives = true,
            });
        }
    }

    for (const server_bot &bot : bots) {
        if (bot_in_room(bot.status) && bot.player_id != exclude_id) {
            presences.push_back({
                .scene = bot.info.scene,
                .name = bot.character_name,
                .gender = bot.character.gender,
                .perceives = true,
            });
        }
    }

    for (const server_role &role : roles) {
        if (!role.unique || role.holder != 0) {
            continue;
        }

        std::string name = server_detail::presence_name(role.info);

        if (name.empty()) {
            continue;
        }

        presences.push_back({
            .scene = role.info.scene,
            .name = std::move(name),
            .gender = role_gender(state, role.character_id),
            .perceives = false,
        });
    }

    return presences;
}

bool server_state::bot_speech_synthesized(const server_bot &bot) const {
    return owner() != nullptr && owner()->room().voice_synthesis &&
           owner()->context().voice != nullptr &&
           assets::voice_source_available({
               .provider = owner()->context().voice_backend.online.tts_provider,
               .sample = bot.character.voice,
               .reference_id = bot.character.fish_audio_voice,
           });
}

void server_state::bot_hear_chat(const chat_source &source,
                                 std::string_view speaker_name,
                                 std::string_view text,
                                 std::uint32_t utterance) {
    const data::map *map_data = server_map();

    if (map_data == nullptr || !source.scene.has_value() ||
        std::cmp_greater_equal(*source.scene, max_scenes)) {
        return;
    }

    const std::uint64_t cooldown_end =
        cooldown_until().at(static_cast<std::size_t>(*source.scene));

    server_bot *speaker = nullptr;
    server_bot *first_in_scene = nullptr;

    for (server_bot &bot : bots()) {
        if (bot.player_id == source.speaker_id) {
            speaker = &bot;
            continue;
        }

        if (!bot_in_room(bot.status)) {
            continue;
        }

        if (!bot_scenes_audible(*map_data, bot.info.scene, *source.scene)) {
            continue;
        }

        bot_push_entry(bot, bot_entry_kind::Heard,
                       {.speaker = speaker_name, .text = text});

        if (bot.call_running) {
            continue;
        }

        if (bot.info.scene == source.scene) {
            if (first_in_scene == nullptr ||
                bot.player_id < first_in_scene->player_id) {
                first_in_scene = &bot;
            }

            continue;
        }

        server_bots_speech_io1::bot_voice_wait_push(
            bot, {.utterance = utterance, .scene = source.scene}, cooldown_end);
    }

    if (first_in_scene != nullptr) {
        server_bots_speech_io1::bot_voice_wait_push(
            *first_in_scene, {.utterance = utterance, .scene = source.scene},
            cooldown_end);
    }

    // The speaker's own delivered utterance pulls in its next round the way
    // a heard one does; the heartbeat reset in bot_brain_update deliberately
    // runs before the finish that reaches here, so this shortening survives.
    if (speaker != nullptr && !speaker->call_running) {
        server_bots_speech_io1::bot_voice_wait_push(
            *speaker, {.utterance = utterance, .scene = source.scene},
            cooldown_end);
    }
}

/// The character preset one reply asked to speak, or null when the index names
/// nothing the character owns. The reply's rendering and the utterance both
/// resolve here, so the line the admin reads and the line the room hears are
/// one text.
/// @param bot Bot player state and its configured behaviour.
/// @param index Zero-based index into the surrounding list.
/// @return Borrowed result, or nullptr when none is available.
const play::preset *bot_preset(const server_bot &bot,
                               std::optional<std::size_t> index) {
    if (!index.has_value() || *index >= bot.character.presets.size()) {
        return nullptr;
    }

    return &bot.character.presets.at(*index);
}

namespace {
/// The line the room may broadcast for `wanted`: refused and logged when it is
/// not well-formed UTF-8, because the fixed-length chat field clips bytes
/// rather than code points and every client would render a split one as
/// garbage, and cut at a code-point boundary when it runs past the field. A
/// body a thinking model leaked as its own answer is what arrives broken here
/// most often.
/// @param wanted Borrowed UTF-8 text; must outlive the call.
/// @param bot Bot player state and its configured behaviour.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating, formatting or logging.
std::string speakable_text(std::string_view wanted, const server_bot &bot) {
    if (!bot_text_valid_utf8(wanted)) {
        engine::core::log_warning(
            engine::i18n::key::logBotsSpeechInvalidUtf8, bot.character_name,
            bot_utf8_prefix(wanted, bot_log_preview_bytes));

        return {};
    }

    return std::string(bot_spoken_text(wanted));
}
} // namespace

bot_reply_speech bot_reply_speech_resolve(const server_bot &bot,
                                          const bot_action &action,
                                          std::string_view body) {
    if (action.preset) {
        const play::preset *preset = bot_preset(bot, action.preset_index);

        if (preset != nullptr) {
            // The character wrote a preset's line itself, so it replaces
            // whatever the model wrote in the same reply: the model may choose
            // which of the character's own lines to say, not what the line
            // says.
            bot_reply_speech speech;

            speech.text = speakable_text(preset->text, bot);

            if (!speech.text.empty()) {
                speech.preset_index = action.preset_index;
            }

            return speech;
        }
    }

    bot_reply_speech speech;
    speech.text = speakable_text(body, bot);

    return speech;
}

bot_speak_outcome
server_state::bot_speak(server_bot &bot, std::string_view text,
                        std::uint32_t *published_utterance,
                        std::optional<std::size_t> preset_index) {
    if (!bot_in_room(bot.status) || text.empty()) {
        return bot_speak_outcome::Blocked;
    }

    if (bot.info.scene < 0 ||
        std::cmp_greater_equal(bot.info.scene, max_scenes)) {
        return bot_speak_outcome::Blocked;
    }

    const play::preset *preset = bot_preset(bot, preset_index);

    const std::string spoken =
        speakable_text(preset != nullptr ? preset->text : text, bot);

    if (spoken.empty()) {
        return bot_speak_outcome::Blocked;
    }

    const data::map *map_data = server_map();

    const std::vector<bot_presence> presences =
        bot_presences(peers(), bots(), roles(), &*this, bot.player_id);

    std::vector<std::optional<std::int32_t>> listener_scenes;
    listener_scenes.reserve(presences.size());

    for (const bot_presence &presence : presences) {
        if (presence.perceives) {
            listener_scenes.push_back(presence.scene);
        }
    }

    if (!bot_utterance_perceived(map_data, bot.info.scene, listener_scenes,
                                 bot_speech_synthesized(bot))) {
        bot_push_entry(
            bot, bot_entry_kind::Notice,
            {.speaker = std::string_view{}, .text = bots_notice_nobody});

        return bot_speak_outcome::NotPerceived;
    }

    std::uint32_t utterance = 0;

    const server_detail::chat_pipeline outcome =
        chat_publish(bot.player_id, bot.info, bot.info.scene, spoken, bot.tone,
                     &bot.character, preset,
                     preset != nullptr && preset_index.has_value()
                         ? static_cast<std::uint8_t>(*preset_index + 1)
                         : std::uint8_t{0},
                     &utterance);

    if (outcome == server_detail::chat_pipeline::Cooldown) {
        return bot_speak_outcome::Cooldown;
    }

    if (outcome == server_detail::chat_pipeline::Blocked) {
        return bot_speak_outcome::Blocked;
    }

    bot_hear_chat({.speaker_id = bot.player_id, .scene = bot.info.scene},
                  bot.character_name, spoken, utterance);

    if (published_utterance != nullptr) {
        *published_utterance = utterance;
    }

    return bot_speak_outcome::Delivered;
}

void server_state::bot_speech_update(server_bot &bot) {
    bot_resolve_voice_waits(bot);

    if (!bot.pending_move) {
        return;
    }

    if (bot.pending_move_utterance != 0) {
        const std::optional<std::uint64_t> finished_at =
            voice_stream_finished_at(bot.pending_move_utterance);

        if (!finished_at.has_value()) {
            return;
        }
    }

    bot.pending_move = false;
    bot.pending_move_utterance = 0;
    bot_move(bot, bot.pending_move_scene);
}

void server_bot_ops::bot_reset_voice_wait(server_bot &bot) {
    bot.voice_wait_count = 0;
    bot.voice_wait_head = 0;
    bot.voice_wait_after_ticks = 0;
    bot.pending_move = false;
    bot.pending_move_utterance = 0;
}

void server_state::bot_move(server_bot &bot, std::int32_t scene) {
    if (!bot_in_room(bot.status)) {
        return;
    }

    const data::map *map_data = server_map();

    if (map_data == nullptr || scene < 0 ||
        static_cast<std::size_t>(scene) >= map_data->scenes.size() ||
        scene == bot.info.scene) {
        return;
    }

    if (!map_data->scene_is_adjacent(static_cast<std::size_t>(bot.info.scene),
                                     static_cast<std::size_t>(scene))) {
        return;
    }

    // A move takes only the bot out of its group, exactly as a player's does:
    // the people who stood with it keep standing together re-anchored onto
    // one of themselves instead of being scattered to singletons.
    standing_leave(bot.info);

    const std::int32_t from_scene = bot.info.scene;

    bot.info.scene = scene;
    bot.info.stand = 0;
    bot_mirror_role(bot);
    broadcast_room();

    bot_observe_move(bot.player_id, bot.character_name, from_scene, scene);
}

void server_state::bot_set_expression(server_bot &bot, std::uint32_t index) {
    if (!bot_in_room(bot.status) || index >= bot.expressions.size()) {
        return;
    }

    bot.info.expression = index;
    bot_mirror_role(bot);
    broadcast_room();
}

void server_state::bot_hear_broadcast(std::string_view text) {
    const std::string heard = std::format("Administration broadcast: {}", text);

    // A broadcast opens the same cooldown in every scene as soon as it is
    // handled, so an answer scheduled inside that window would be dropped as
    // still cooling down; the reply has to wait the whole cooldown out.
    const std::uint64_t trigger_at = SDL_GetTicks() + server_chat_cooldown_ms +
                                     trigger_jitter_source::instance().draw();

    std::array<server_bot *, max_scenes> first_in_scene{};

    for (server_bot &bot : bots()) {
        if (!bot_in_room(bot.status)) {
            continue;
        }

        bot_push_entry(bot, bot_entry_kind::Observed,
                       {.speaker = std::string_view{}, .text = heard});

        if (bot.call_running || bot.info.scene < 0 ||
            std::cmp_greater_equal(bot.info.scene, max_scenes)) {
            continue;
        }

        server_bot *&chosen =
            first_in_scene.at(static_cast<std::size_t>(bot.info.scene));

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

void server_state::bot_hear_script_line(std::string_view name,
                                        std::string_view text) {
    if (text.empty()) {
        return;
    }

    for (server_bot &bot : bots()) {
        if (!bot_in_room(bot.status)) {
            continue;
        }

        bot_push_entry(bot, bot_entry_kind::Heard,
                       {.speaker = name, .text = text});
    }
}

void server_state::bot_observe_move(std::uint32_t mover_id,
                                    std::string_view mover_name,
                                    std::int32_t from_scene,
                                    std::int32_t to_scene) {
    const data::map *map_data = server_map();

    if (map_data == nullptr || to_scene < 0 ||
        static_cast<std::size_t>(to_scene) >= map_data->scenes.size()) {
        return;
    }

    const std::string destination =
        map_data->scenes.at(static_cast<std::size_t>(to_scene)).name;

    const std::string observed =
        std::format("{} moved to {}.", mover_name, destination);

    for (server_bot &bot : bots()) {
        if (!bot_in_room(bot.status) || bot.player_id == mover_id) {
            continue;
        }

        if (bot.info.scene != from_scene && bot.info.scene != to_scene) {
            continue;
        }

        bot_push_entry(bot, bot_entry_kind::Observed,
                       {.speaker = mover_name, .text = observed});
    }
}

void server_state::bot_observe_join(std::string_view name,
                                    std::uint32_t exclude_id) {
    const std::string observed = std::format("{} joined the room.", name);

    for (server_bot &bot : bots()) {
        if (bot_in_room(bot.status) && bot.player_id != exclude_id) {
            bot_push_entry(bot, bot_entry_kind::Observed,
                           {.speaker = std::string_view{}, .text = observed});
        }
    }
}

void server_state::bot_observe_leave(std::string_view name,
                                     std::uint32_t exclude_id) {
    const std::string observed = std::format("{} left the room.", name);

    for (server_bot &bot : bots()) {
        if (bot_in_room(bot.status) && bot.player_id != exclude_id) {
            bot_push_entry(bot, bot_entry_kind::Observed,
                           {.speaker = std::string_view{}, .text = observed});
        }
    }
}
} // namespace manotete::game::net
