#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_internal.h"

namespace manotete::game::net {
namespace {

/** The base heartbeat between two model calls of one bot; a heard utterance
    can pull the next call earlier through `next_call_ticks`. */
constexpr std::uint64_t bot_call_interval_ms = 10000;

/** The heartbeat a round that only steps aside waits for, so it does not
    immediately spend another call; a delivered utterance can still pull it
    earlier through `next_call_ticks`. */
constexpr std::uint64_t bot_noop_interval_ms = 30000;

/** Provider error texts can carry a whole response body; the log line keeps a
    bounded excerpt. */
constexpr std::size_t bot_error_log_limit = 200;

/** The transcript tail a compression keeps beside its summary. */
constexpr std::size_t bot_compression_keep = 4;

/** The host bytes one retained context entry costs, close enough to what the
    vector holds to size the budget. */
std::size_t bot_entry_bytes(const bot_context_entry &entry) {
    return sizeof(bot_context_entry) + entry.speaker.size() + entry.text.size();
}

/** Drops the oldest folded context entries until the host-side copy fits its
    budget; the provider transcript already holds everything folded, while the
    entries the next fold still has to read are never touched, so an unfolded
    bundle that alone exceeds the budget survives whole. */
void bot_trim_context(server_bot &bot) {
    std::size_t bytes = 0;

    for (const bot_context_entry &entry : bot.context) {
        bytes += bot_entry_bytes(entry);
    }

    std::size_t first = 0;

    while (bytes > bot_context_bytes && first < bot.context.size() &&
           bot.context[first].ordinal <= bot.folded_ordinal) {
        bytes -= bot_entry_bytes(bot.context[first]);
        ++first;
    }

    if (first == 0) {
        return;
    }

    bot.context.erase(bot.context.begin(),
                      bot.context.begin() + static_cast<std::ptrdiff_t>(first));
}

/** Copies every context entry the transcript does not hold yet into it, in
    ordinal order: all lines the bot experienced since the last fold — heard
    utterances, observed events, the situational prompt and the not-spoken
    notice — bundle into one user message, so a round starts from a single
    message carrying everything it saw, while a reply folds as the assistant
    message it already was. Tool traffic is skipped because the brain appends
    its real provider messages itself when the call completes. Only the
    not-spoken notice folds as a user line: the model must learn its line
    reached nobody, while every other notice stays admin-window-only. A
    cooldown-rejected reply never reaches the context at all, so it needs no
    line here. Once the watermark covers the entries, the host-side copy drops
    the oldest folded ones if it outgrew its budget, so only the admin window's
    retained history shrinks. */
void bot_fold_entries(server_bot &bot) {
    std::string lines;

    const auto flush_lines = [&bot, &lines]() {
        if (lines.empty()) {
            return;
        }

        engine::online::chat_message message;
        message.role = "user";
        message.content = lines;
        bot.messages.push_back(std::move(message));

        lines.clear();
    };

    for (const bot_context_entry &entry : bot.context) {
        if (entry.ordinal <= bot.folded_ordinal) {
            continue;
        }

        std::string line;

        switch (entry.kind) {
        case bot_entry_kind::Heard:
            line = bot_heard_text(entry.speaker, entry.text);
            break;

        case bot_entry_kind::Situational:
        case bot_entry_kind::Observed:
            line = entry.text;
            break;

        case bot_entry_kind::Notice:
            if (entry.text != "botsNoticeNobody") {
                continue;
            }

            line = "Your utterance was not spoken: nobody can hear it.";
            break;

        case bot_entry_kind::Reply: {
            flush_lines();

            engine::online::chat_message message;
            message.role = "assistant";
            message.content = entry.text;
            bot.messages.push_back(std::move(message));

            continue;
        }

        default:
            continue;
        }

        if (line.empty()) {
            continue;
        }

        if (!lines.empty()) {
            lines += '\n';
        }

        lines += line;
    }

    flush_lines();

    bot.folded_ordinal = bot.next_ordinal - 1;

    bot_trim_context(bot);
}

/** Records one finished call's token accounting; the occupancy falls back to
    the prompt size when the provider never reports a total, and the cache
    share stays zero when the provider never reports cached tokens. */
void bot_record_usage(server_bot &bot,
                      const engine::online::chat_usage &usage) {
    bot.context_tokens =
        usage.total_tokens != 0 ? usage.total_tokens : usage.prompt_tokens;

    bot.cache_permille =
        usage.has_cached_tokens
            ? static_cast<std::uint32_t>(
                  static_cast<std::uint64_t>(usage.cached_tokens) * 1000u /
                  std::max<std::uint32_t>(usage.prompt_tokens, 1u))
            : 0u;
}

/** Releases the parts of a consumed call the game never reads again: the
    provider's thinking alone can fill the whole thinking budget, and the
    answer, the tool calls and the failure text would otherwise stay alive in
    the shared slot until the worker pool's drain collects the finished job. */
void bot_release_call_result(bot_call_result &result) {
    std::string{}.swap(result.result.content);
    std::string{}.swap(result.result.reasoning);
    std::string{}.swap(result.result.finish_reason);

    std::vector<engine::online::chat_tool_call>{}.swap(
        result.result.tool_calls);

    std::string{}.swap(result.error);
}

/** Submits one model call to the room's worker pool. The job holds the
    conversation, the tools and the options by move plus shared pointers to the
    client and the completion slot, so the worker never touches the bot's own
    state, a torn-down room cannot strand the write, and no copy of the
    transcript outlives the call. A compression call carries no tools: a
    summarizer that answered with a tool call would drop its summary. */
void bot_start_call(server_state &state, server_bot &bot, bool compression,
                    std::uint64_t now) {
    if (state.bot_tasks == nullptr || bot.chat == nullptr) {
        return;
    }

    std::vector<engine::online::chat_message> messages;

    if (compression) {
        messages = bot_compression_messages(bot.messages);
    } else {
        const data::map *map_data = server_map(state);

        if (map_data == nullptr || bot.info.scene < 0 ||
            static_cast<std::size_t>(bot.info.scene) >=
                map_data->scenes.size()) {
            return;
        }

        const std::vector<bot_presence> presences = bot_presences(
            state.peers, state.bots, state.roles, &state, bot.player_id);

        std::vector<std::string> present_names;
        std::vector<std::int32_t> nearby_scenes;

        for (const bot_presence &presence : presences) {
            if (!presence.perceives) {
                continue;
            }

            if (presence.scene == bot.info.scene) {
                present_names.push_back(
                    bot_present_label(presence.name, presence.gender));
            } else {
                nearby_scenes.push_back(presence.scene);
            }
        }

        bool nearby_listeners = false;

        if (present_names.empty() && bot_speech_synthesized(state, bot)) {
            for (const std::int32_t scene : nearby_scenes) {
                if (bot_scenes_audible(*map_data, bot.info.scene, scene)) {
                    nearby_listeners = true;
                    break;
                }
            }
        }

        const std::string situational = bot_situational_prompt(
            map_data->scenes[static_cast<std::size_t>(bot.info.scene)].name,
            present_names, nearby_listeners);

        bot_push_entry(state, bot, bot_entry_kind::Situational,
                       std::string_view{}, situational);

        bot_fold_entries(bot);
        messages = bot.messages;
    }

    std::vector<engine::online::chat_tool> tools;

    if (!compression) {
        bool tone_available = false;

        if (state.owner != nullptr) {
            tone_available = assets::tts_supports_tone(
                state.owner->voice_synthesis &&
                    state.owner->voice_backend.tts_online,
                state.owner->voice_backend.online.tts_provider,
                state.owner->voice_backend.online.tts_model);
        }

        std::vector<std::string> adjacent_scenes;

        const data::map *map_data = server_map(state);

        if (map_data != nullptr && bot.info.scene >= 0 &&
            static_cast<std::size_t>(bot.info.scene) <
                map_data->scenes.size()) {
            const data::scene &current =
                map_data->scenes[static_cast<std::size_t>(bot.info.scene)];

            for (const int next : current.adjacent) {
                if (next >= 0 &&
                    static_cast<std::size_t>(next) < map_data->scenes.size()) {
                    adjacent_scenes.push_back(
                        map_data->scenes[static_cast<std::size_t>(next)].name);
                }
            }
        }

        tools = bot_tools(adjacent_scenes, bot.expressions, tone_available);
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
                pending->result =
                    chat->complete(options, messages, tools, {}, {}, {});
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

    if (!state.bot_tasks->submit(std::move(job))) {
        bot.pending.reset();
        return;
    }

    bot.call_running = true;
    bot.call_started_ticks = now;
    bot.status = bot_status::Thinking;
    bot_announce(state, bot);
}

/** The localized display text of one tool call in the admin window; the
    model-facing tool messages keep their English results, so the window's
    language never leaks into the model's transcript. */
std::string bot_call_display_text(const engine::online::chat_tool_call &call) {
    using engine::i18n::format;
    namespace key = engine::i18n::key;
    using engine::i18n::tr;

    if (call.name == "move_to_adjacent_scene") {
        return format(key::botsToolCallMove,
                      bot_tool_argument(call.arguments, "scene").c_str());
    }

    if (call.name == "query_path_to_scene") {
        return format(key::botsToolCallPath,
                      bot_tool_argument(call.arguments, "scene").c_str());
    }

    if (call.name == "switch_expression") {
        return format(key::botsToolCallExpression,
                      bot_tool_argument(call.arguments, "expression").c_str());
    }

    if (call.name == "set_delivery_tone") {
        return format(key::botsToolCallTone,
                      data::tts_tone_label(bot_tone_from_token(
                          bot_tool_argument(call.arguments, "tone"))));
    }

    if (call.name == "do_nothing") {
        return std::string(tr(key::botsToolCallNothing));
    }

    return format(key::botsToolCallUnknown, call.name.c_str());
}

/** The localized display text of one tool result in the admin window;
    `index` runs parallel to the call's `results`, and a mismatch falls back
    to the raw English text instead of reading past the parallel vectors. */
std::string bot_result_display_text(const bot_action &action,
                                    std::size_t index) {
    using engine::i18n::format;
    namespace key = engine::i18n::key;
    using engine::i18n::tr;

    const std::string param = index < action.result_params.size()
                                  ? action.result_params[index]
                                  : std::string{};

    switch (action.result_kinds[index]) {
    case bot_tool_result_kind::Moved:
        return format(key::botsToolResultMoved, param.c_str());

    case bot_tool_result_kind::PathFound:
        return format(key::botsToolResultPath, param.c_str());

    case bot_tool_result_kind::PathNone:
        return format(key::botsToolResultPathNone, param.c_str());

    case bot_tool_result_kind::AlreadyThere:
        return format(key::botsToolResultAlreadyThere, param.c_str());

    case bot_tool_result_kind::UnknownScene:
        return std::string(tr(key::botsToolResultUnknownScene));

    case bot_tool_result_kind::NotAdjacent:
        return std::string(tr(key::botsToolResultNotAdjacent));

    case bot_tool_result_kind::ExpressionSet:
        return format(key::botsToolResultExpression, param.c_str());

    case bot_tool_result_kind::UnknownExpression:
        return std::string(tr(key::botsToolResultUnknownExpression));

    case bot_tool_result_kind::Nothing:
        return std::string(tr(key::botsToolResultNothing));

    case bot_tool_result_kind::UnknownTool:
        return format(key::botsToolResultUnknownTool, param.c_str());

    case bot_tool_result_kind::ToneSet:
        return format(key::botsToolResultTone,
                      data::tts_tone_label(bot_tone_from_token(param)));

    case bot_tool_result_kind::ToneCleared:
        return std::string(tr(key::botsToolResultToneOff));

    case bot_tool_result_kind::UnknownTone:
        return std::string(tr(key::botsToolResultToneUnknown));
    }

    return action.results[index];
}

/** Appends the provider messages one normal call produced, reports the same
    traffic to the admin windows, and applies the room actions: the tone and
    the expression switch land at once, the utterance publishes before
    anything else moves, and a move the reply asked for defers until the
    utterance's audio has really finished playing, so a walk never cuts the
    speech off. A reply the scene's cooldown refuses leaves neither its content
    nor its Reply entry behind, while the round's tools still apply. The
   ordinals of the entries pushed here fold away: their content is already in
    `messages`, so the next fold must not add it a second time. */
void bot_finish_normal(server_state &state, server_bot &bot,
                       bot_call_result &result, std::uint64_t now) {
    const data::map *map_ptr = server_map(state);
    const data::map no_map;
    const data::map &map_data = map_ptr != nullptr ? *map_ptr : no_map;

    bot_fold_entries(bot);

    const std::size_t assistant_index = bot.messages.size();

    engine::online::chat_message assistant;
    assistant.role = "assistant";
    assistant.content = result.result.content;
    assistant.tool_calls = result.result.tool_calls;

    bot.messages.push_back(std::move(assistant));

    bot_action action = bot_apply_tool_calls(result.result.tool_calls, map_data,
                                             bot.info.scene, bot.expressions);

    action.speak = !result.result.content.empty();
    action.speech = result.result.content;

    if (action.noop) {
        bot.next_call_ticks = now + bot_noop_interval_ms;
    }

    for (std::size_t index = 0; index < result.result.tool_calls.size() &&
                                index < action.results.size();
         ++index) {
        const engine::online::chat_tool_call &call =
            result.result.tool_calls[index];

        engine::online::chat_message tool_message;
        tool_message.role = "tool";
        tool_message.tool_call_id = call.id;
        tool_message.content = action.results[index];

        bot.messages.push_back(std::move(tool_message));

        bot_push_entry(state, bot, bot_entry_kind::ToolCall, std::string_view{},
                       bot_call_display_text(call));
    }

    for (std::size_t index = 0; index < action.results.size(); ++index) {
        const std::string text = index < action.result_kinds.size()
                                     ? bot_result_display_text(action, index)
                                     : action.results[index];

        bot_push_entry(state, bot, bot_entry_kind::ToolResult,
                       std::string_view{}, text);
    }

    if (!result.result.content.empty()) {
        bot_push_entry(state, bot, bot_entry_kind::Reply, bot.character_name,
                       result.result.content);
    }

    bot.folded_ordinal = bot.next_ordinal - 1;

    if (action.tone_set) {
        bot.tone = action.tone;
    }

    if (action.expression) {
        bot_set_expression(state, bot, action.expression_index);
    }

    bot_speak_outcome outcome = bot_speak_outcome::Delivered;
    std::uint32_t published_utterance = 0;

    if (action.speak && !action.speech.empty()) {
        outcome = bot_speak(state, bot, action.speech, &published_utterance);
    }

    if (outcome == bot_speak_outcome::Cooldown) {
        /* The provider transcript must not keep an utterance nobody heard,
            but the tool calls of the same round did apply, so a reply with
            calls keeps them and loses only the rejected content while a bare
            utterance disappears whole. */
        if (bot.messages[assistant_index].tool_calls.empty()) {
            bot.messages.erase(bot.messages.begin() +
                               static_cast<long>(assistant_index));
        } else {
            bot.messages[assistant_index].content.clear();
        }

        if (!bot.context.empty() &&
            bot.context.back().kind == bot_entry_kind::Reply) {
            bot.context.pop_back();
        }
    }

    if (action.move) {
        bot.pending_move = true;
        bot.pending_move_scene = action.scene;

        /** Only an utterance that really published audio defers the move; a
            reply nobody spoke for, or one the pipeline left without a voice,
            walks on the next tick the way it always did. */
        bot.pending_move_utterance =
            outcome == bot_speak_outcome::Delivered ? published_utterance : 0;
    }

    bot_record_usage(bot, result.result.usage);

    bot_release_call_result(result);
}

/** Replaces the transcript with the fresh system prompt, the summary and the
    last few messages, so the provider prefix starts small again; the summary
    request went out before the replacement, so it saw the whole conversation.
 */
void bot_finish_compression(server_state &state, server_bot &bot,
                            bot_call_result &result) {
    engine::online::chat_message system;
    system.role = "system";

    system.content = bot_system_prompt(bot.character_name, bot.persona,
                                       bot.character.gender, bot.background);

    engine::online::chat_message summary;
    summary.role = "user";
    summary.content = "Conversation summary: " + result.result.content;

    std::vector<engine::online::chat_message> old = std::move(bot.messages);

    bot.messages.clear();
    bot.messages.push_back(std::move(system));
    bot.messages.push_back(std::move(summary));

    const std::size_t first = old.size() > bot_compression_keep
                                  ? old.size() - bot_compression_keep
                                  : 0;

    for (std::size_t index = first; index < old.size(); ++index) {
        bot.messages.push_back(std::move(old[index]));
    }

    bot_push_entry(state, bot, bot_entry_kind::Notice, std::string_view{},
                   "botsNoticeCompressed");

    /* The compression notice stays admin-window-only: the fold skips notices
        other than the undelivered ones, so it never reaches the provider
        messages. Entries heard while the compression call ran stay unfolded,
        because advancing the watermark here would silently drop lines the
        transcript never held; they bundle into the first user message of the
        next normal call. */

    bot_record_usage(bot, result.result.usage);

    bot_release_call_result(result);
}

/** Reports one failed call once; the next attempt waits for the heartbeat,
    so a provider outage cannot storm it with retries. */
void bot_log_call_failure(const server_bot &bot, const std::string &error) {
    const std::string detail = error.substr(0, bot_error_log_limit);

    engine::core::log_write(
        engine::core::log_level::Warning,
        engine::i18n::format(engine::i18n::key::logBotsCallFailed,
                             bot.character_name.c_str(), detail.c_str())
            .c_str());
}

} // namespace

void bot_cap_unfolded(server_bot &bot) {
    std::size_t unfolded = bot.context.size();

    while (unfolded > 0 &&
           bot.context[unfolded - 1].ordinal > bot.folded_ordinal) {
        --unfolded;
    }

    std::size_t bytes = 0;

    for (std::size_t index = unfolded; index < bot.context.size(); ++index) {
        bytes += bot_entry_bytes(bot.context[index]);
    }

    std::size_t drop = unfolded;

    while (bytes > bot_unfolded_bytes && drop < bot.context.size()) {
        bytes -= bot_entry_bytes(bot.context[drop]);
        ++drop;
    }

    if (drop == unfolded) {
        return;
    }

    bot.context.erase(bot.context.begin() +
                          static_cast<std::ptrdiff_t>(unfolded),
                      bot.context.begin() + static_cast<std::ptrdiff_t>(drop));
}

void bot_brain_prepare(server_bot &bot) {
    if (bot.chat == nullptr) {
        bot.chat = std::make_shared<engine::online::chat_client>();
    }

    engine::online::chat_message system;
    system.role = "system";

    system.content = bot_system_prompt(bot.character_name, bot.persona,
                                       bot.character.gender, bot.background);

    bot.messages.clear();
    bot.messages.push_back(std::move(system));

    /** Entries fed before the persona arrived, such as a held role's history,
        stay unfolded so the first update replays them after the fresh system
        prompt. */
    bot.folded_ordinal = 0;

    bot.pending.reset();
    bot.call_running = false;
    bot.next_call_ticks = SDL_GetTicks() + bot_call_interval_ms;

    /** A fresh brain, whether it entered for the first time or took over a
        role, owns no audio from before it existed. */
    bot_reset_voice_wait(bot);
}

void bot_brain_update(server_state &state, server_bot &bot) {
    const std::uint64_t now = SDL_GetTicks();

    /** A playback hides the room's own dialogue, so a bot neither starts a call
        nor speaks: a call already running still finishes, and its result is
        dropped instead of published, because it answered a world the script
        has replaced. The lines the playback appends stay in its context. */
    if (state.script_playback.active) {
        if (bot.pending != nullptr && bot.pending->done.load()) {
            bot_release_call_result(*bot.pending);
            bot.pending.reset();
            bot.call_running = false;
            bot_reset_voice_wait(bot);
            bot.status = bot_status::Joined;
            bot_announce(state, bot);
        }

        return;
    }

    if (bot.pending != nullptr && bot.pending->done.load()) {
        const std::shared_ptr<bot_call_result> finished = bot.pending;
        bot.pending.reset();
        bot.call_running = false;

        /** Every wait and deferred move belonged to the reply this finished
            call answers; the finish itself schedules the next round again. */
        bot_reset_voice_wait(bot);

        const bool failed = finished->failed;
        const bool compression = finished->compression;
        const engine::online::chat_usage usage = finished->result.usage;

        /* The heartbeat resets before the finish, not after: a delivered
            utterance schedules the bot's own next round inside the finish,
            and that scheduling may only shorten the fresh heartbeat, never
            be clobbered by it. The finish itself runs while the status still
            reports Thinking, which the room-action predicate accepts. */
        bot.next_call_ticks = now + bot_call_interval_ms;

        if (failed) {
            bot_log_call_failure(bot, finished->error);
            bot_release_call_result(*finished);
        } else if (compression) {
            bot_finish_compression(state, bot, *finished);
        } else {
            bot_finish_normal(state, bot, *finished, now);
        }

        bot.status = bot_status::Joined;
        bot_announce(state, bot);

        if (!failed && !compression && bot_context_needs_compression(usage)) {
            bot_start_call(state, bot, true, now);
        }
    }

    if (!bot.call_running && bot.status == bot_status::Joined &&
        state.bot_tasks != nullptr && now >= bot.next_call_ticks &&
        bot.voice_wait_count == 0) {
        bot_start_call(state, bot, false, now);
    }
}

void bot_resume_script(server_state &state) {
    const std::uint64_t now = SDL_GetTicks();

    for (server_bot &bot : state.bots) {
        bot.next_call_ticks = now + bot_call_interval_ms;
    }
}

void bot_brain_detach(server_bot &bot) {
    bot.pending.reset();
    bot.chat.reset();
    bot.messages.clear();
    bot.call_running = false;
}

} // namespace manotete::game::net
