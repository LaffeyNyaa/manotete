#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_call.h"
#include "manotete/game/net/server_bots_context.h"
#include "manotete/game/net/server_bots_internal.h"

namespace manotete::game::net {
namespace {
/// The scenes adjacent to where the bot stands, in map order; an unloaded map
/// or a bot standing nowhere has none. The move tool's presence and the
/// situational line alike read this one source.
std::vector<std::string> bot_adjacent_scene_names(const server_state &state,
                                                  const server_bot &bot) {
    const data::map *map_data = server_map(state);

    if (map_data == nullptr || bot.info.scene < 0 ||
        static_cast<std::size_t>(bot.info.scene) >= map_data->scenes.size()) {
        return {};
    }

    std::vector<std::string> names;

    std::ranges::transform(
        map_data->scenes.at(static_cast<std::size_t>(bot.info.scene)).adjacent |
            std::views::filter([map_data](int next) {
                return next >= 0 &&
                       static_cast<std::size_t>(next) < map_data->scenes.size();
            }),
        std::back_inserter(names), [map_data](int next) {
            return map_data->scenes.at(static_cast<std::size_t>(next)).name;
        });

    return names;
}

/// Bundles everything the bot sees and is into one situational prompt and
/// folds it into the transcript, so the call starts from the room's present
/// state; a bot standing nowhere with no loaded map stays out of this round.
bool bot_note_situation(server_state &state, server_bot &bot) {
    const data::map *map_data = server_map(state);

    if (map_data == nullptr || bot.info.scene < 0 ||
        static_cast<std::size_t>(bot.info.scene) >= map_data->scenes.size()) {
        return false;
    }

    const std::vector<bot_presence> presences = bot_presences(
        state.peers, state.bots, state.roles, &state, bot.player_id);

    std::vector<std::string> present_names;
    std::vector<std::int32_t> nearby_scenes;

    std::ranges::transform(
        presences | std::views::filter([&bot](const bot_presence &presence) {
            return presence.perceives && presence.scene == bot.info.scene;
        }),
        std::back_inserter(present_names), [](const bot_presence &presence) {
            return bot_present_label(presence.name, presence.gender);
        });

    std::ranges::transform(
        presences | std::views::filter([&bot](const bot_presence &presence) {
            return presence.perceives && presence.scene != bot.info.scene;
        }),
        std::back_inserter(nearby_scenes),
        // -1 is the wire contract value, refused by the audibility guard.
        [](const bot_presence &presence) {
            return presence.scene.value_or(no_scene_wire);
        });

    const bool nearby_listeners =
        present_names.empty() && bot_speech_synthesized(state, bot) &&
        std::ranges::any_of(
            nearby_scenes, [map_data, &bot](std::int32_t scene) {
                return bot_scenes_audible(*map_data, bot.info.scene, scene);
            });

    bot_situation situation{
        .scene_name =
            map_data->scenes.at(static_cast<std::size_t>(bot.info.scene)).name,
        .present_names = std::move(present_names),
        .adjacent_names = bot_adjacent_scene_names(state, bot),
        .nearby_listeners = nearby_listeners,
        .expression = {},
        .tone = {},
        .memo = bot.memo,
    };

    if (std::cmp_less(bot.info.expression, bot.expressions.size())) {
        situation.expression = bot.expressions.at(bot.info.expression);
    }

    if (bot.tone != data::tts_tone::Default) {
        situation.tone = bot_tone_token(bot.tone);
    }

    const std::string situational = bot_situational_prompt(situation);

    bot_push_entry(state, bot, bot_entry_kind::Situational,
                   {.speaker = std::string_view{}, .text = situational});

    bot_fold_entries(bot);

    return true;
}

/// The tools one round may call: the move tool only while the room holds a
/// scene the bot can walk to, plus the tone tool when the room's speech model
/// accepts a delivery tone.
std::vector<engine::online::chat_tool> bot_round_tools(server_state &state,
                                                       server_bot &bot) {
    bool tone_available = false;

    if (state.owner != nullptr) {
        tone_available =
            state.owner->voice_synthesis &&
            assets::tts_supports_tone({
                .provider = state.owner->voice_backend.online.tts_provider,
                .model = state.owner->voice_backend.online.tts_model,
            });
    }

    return bot_tools(!bot_adjacent_scene_names(state, bot).empty(),
                     bot.expressions, tone_available, bot_preset_names(bot));
}
} // namespace

std::vector<std::string> bot_preset_names(const server_bot &bot) {
    std::vector<std::string> names;
    names.reserve(bot.character.presets.size());

    for (const play::preset &preset : bot.character.presets) {
        names.push_back(preset.name);
    }

    return names;
}

/// The base heartbeat between two model calls of one bot; a heard utterance
/// can pull the next call earlier through `next_call_ticks`.
constexpr std::uint64_t bot_call_interval_ms = 10000;

/// Submits one model call to the room's worker pool. The job holds the
/// conversation, the tools and the options by move plus shared pointers to the
/// client and the completion slot, so the worker never touches the bot's own
/// state, a torn-down room cannot strand the write, and no copy of the
/// transcript outlives the call. A compression call carries no tools: a
/// summarizer that answered with a tool call would drop its summary.
void bot_start_call(server_state &state, server_bot &bot, bool compression,
                    std::uint64_t now) {
    if (state.bot_tasks == nullptr || bot.chat == nullptr) {
        return;
    }

    std::vector<engine::online::chat_message> messages;

    if (compression) {
        messages = bot_compression_messages(bot.messages);
    } else {
        if (!bot_note_situation(state, bot)) {
            return;
        }

        messages = bot.messages;
    }

    std::vector<engine::online::chat_tool> tools;

    if (!compression) {
        tools = bot_round_tools(state, bot);
    }

    engine::online::chat_options options;
    options.provider = state.bots_provider;
    options.model = state.bots_model;
    options.api_key = state.bots_key;
    options.thinking = true;
    options.thinking_budget = bot_thinking_budget(state.bots_model);

    bot.pending = std::make_shared<bot_call_result>();
    bot.pending->compression = compression;

    const std::shared_ptr<engine::online::chat_client> chat = bot.chat;
    const std::shared_ptr<bot_call_result> pending = bot.pending;

    engine::core::task_pool::job job =
        [chat, pending, messages = std::move(messages),
         tools = std::move(tools), options = std::move(options)]() mutable {
            try {
                pending->result = chat->complete(options, messages, tools, {});
            } catch (const std::exception &error) {
                pending->failed = true;
                pending->error = error.what();
            }

            messages.clear();
            tools.clear();

            std::string{}.swap(options.provider);
            std::string{}.swap(options.model);
            std::string{}.swap(options.api_key);

            pending->done.store(true);
        };

    if (!state.bot_tasks->submit({.work = std::move(job), .discard = {}})) {
        bot.pending.reset();
        return;
    }

    bot.call_running = true;
    bot.call_started_ticks = now;
    bot.status = bot_status::Thinking;
    bot_announce(state, bot);
}
} // namespace manotete::game::net
