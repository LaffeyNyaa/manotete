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
/** The heartbeat a round that only steps aside waits for, so it does not
    immediately spend another call; a delivered utterance can still pull it
    earlier through `next_call_ticks`. */
constexpr std::uint64_t bot_noop_interval_ms = 30000;

/** Provider error texts can carry a whole response body; the log line keeps a
    bounded excerpt. */
constexpr std::size_t bot_error_log_limit = 200;

/** Records one finished call's token accounting; the occupancy is the prompt
    size the provider will charge for again on the next call, falling back to
    the total when the provider reports no prompt field, and the cache share
    stays zero when the provider never reports cached tokens. */
void bot_record_usage(server_bot &bot,
                      const engine::online::chat_usage &usage) {
    bot.context_tokens =
        usage.prompt_tokens != 0 ? usage.prompt_tokens : usage.total_tokens;

    bot.cache_permille =
        usage.has_cached_tokens
            ? static_cast<std::uint32_t>(
                  static_cast<std::uint64_t>(usage.cached_tokens) * 1000U /
                  std::max<std::uint32_t>(usage.prompt_tokens, 1U))
            : 0U;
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

/** The preset names the character owns, in the order the server holds them: the
    same list both the offered tool and the accepted call read, so a name the
   model was shown is always a name the room can resolve back to its recorded
   line. */
std::vector<std::string> bot_preset_names(const server_bot &bot) {
    std::vector<std::string> names;
    names.reserve(bot.character.presets.size());

    for (const play::preset &preset : bot.character.presets) {
        names.push_back(preset.name);
    }

    return names;
}

/** The scenes adjacent to where the bot stands, in map order; an unloaded map
    or a bot standing nowhere has none. The move tool's presence and the
    situational line alike read this one source. */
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

/** Bundles everything the bot sees and is into one situational prompt and
    folds it into the transcript, so the call starts from the room's present
    state; a bot standing nowhere with no loaded map stays out of this round. */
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
        [](const bot_presence &presence) { return presence.scene; });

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

/** The tools one round may call: the move tool only while the room holds a
    scene the bot can walk to, plus the tone tool when the room's speech model
    accepts a delivery tone. */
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

/** The base heartbeat between two model calls of one bot; a heard utterance
    can pull the next call earlier through `next_call_ticks`. */
constexpr std::uint64_t bot_call_interval_ms = 10000;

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

    if (!state.bot_tasks->submit(std::move(job))) {
        bot.pending.reset();
        return;
    }

    bot.call_running = true;
    bot.call_started_ticks = now;
    bot.status = bot_status::Thinking;
    bot_announce(state, bot);
}

namespace {
/** The localized display text of one tool call in the admin window; the
    model-facing tool messages keep their English results, so the window's
    language never leaks into the model's transcript. */
std::string bot_call_display_text(const engine::online::chat_tool_call &call) {
    namespace key = engine::i18n::key;
    using engine::i18n::tr;

    if (call.name == "move_to_adjacent_scene") {
        return engine::i18n::format(
            key::botsToolCallMove,
            bot_tool_argument(call.arguments, "scene").c_str());
    }

    if (call.name == "query_path_to_scene") {
        return engine::i18n::format(
            key::botsToolCallPath,
            bot_tool_argument(call.arguments, "scene").c_str());
    }

    if (call.name == "switch_expression") {
        return engine::i18n::format(
            key::botsToolCallExpression,
            bot_tool_argument(call.arguments, "expression").c_str());
    }

    if (call.name == "set_delivery_tone") {
        return engine::i18n::format(
            key::botsToolCallTone,
            data::tts_tone_label(bot_tone_from_token(
                bot_tool_argument(call.arguments, "tone"))));
    }

    if (call.name == "speak_preset") {
        return engine::i18n::format(
            key::botsToolCallPreset,
            bot_tool_argument(call.arguments, "preset").c_str());
    }

    if (call.name == "set_memo") {
        return engine::i18n::format(
            key::botsToolCallMemo,
            bot_tool_argument(call.arguments, "memo").c_str());
    }

    if (call.name == "do_nothing") {
        return std::string(tr(key::botsToolCallNothing));
    }

    return engine::i18n::format(key::botsToolCallUnknown, call.name.c_str());
}

/** The localized display text of one tool result in the admin window;
    `index` runs parallel to the call's `results`, and a mismatch yields an
    empty line instead of a read past the parallel vectors. */
std::string bot_result_display_text(const bot_action &action,
                                    std::size_t index) {
    namespace key = engine::i18n::key;
    using engine::i18n::tr;

    /** The parallel vectors are only aligned for a call whose results all
        arrived; a caller passing another index must get an empty line instead
        of a read past either vector. */
    if (index >= action.results.size() || index >= action.result_kinds.size()) {
        return std::string{};
    }

    const std::string param = index < action.result_params.size()
                                  ? action.result_params.at(index)
                                  : std::string{};

    switch (action.result_kinds.at(index)) {
    case bot_tool_result_kind::Moved:
        return engine::i18n::format(key::botsToolResultMoved, param.c_str());

    case bot_tool_result_kind::PathFound:
        return engine::i18n::format(key::botsToolResultPath, param.c_str());

    case bot_tool_result_kind::PathNone:
        return engine::i18n::format(key::botsToolResultPathNone, param.c_str());

    case bot_tool_result_kind::AlreadyThere:
        return engine::i18n::format(key::botsToolResultAlreadyThere,
                                    param.c_str());

    case bot_tool_result_kind::UnknownScene:
        return std::string(tr(key::botsToolResultUnknownScene));

    case bot_tool_result_kind::NotAdjacent:
        return std::string(tr(key::botsToolResultNotAdjacent));

    case bot_tool_result_kind::ExpressionSet:
        return engine::i18n::format(key::botsToolResultExpression,
                                    param.c_str());

    case bot_tool_result_kind::UnknownExpression:
        return std::string(tr(key::botsToolResultUnknownExpression));

    case bot_tool_result_kind::Nothing:
        return std::string(tr(key::botsToolResultNothing));

    case bot_tool_result_kind::UnknownTool:
        return engine::i18n::format(key::botsToolResultUnknownTool,
                                    param.c_str());

    case bot_tool_result_kind::ToneSet:
        return engine::i18n::format(
            key::botsToolResultTone,
            data::tts_tone_label(bot_tone_from_token(param)));

    case bot_tool_result_kind::ToneCleared:
        return std::string(tr(key::botsToolResultToneOff));

    case bot_tool_result_kind::UnknownTone:
        return std::string(tr(key::botsToolResultToneUnknown));

    case bot_tool_result_kind::PresetSpoken:
        return engine::i18n::format(key::botsToolResultPreset, param.c_str());

    case bot_tool_result_kind::PresetReplaced:
        return std::string(tr(key::botsToolResultPresetReplaced));

    case bot_tool_result_kind::UnknownPreset:
        return std::string(tr(key::botsToolResultUnknownPreset));

    case bot_tool_result_kind::MemoSet:
        return std::string(tr(key::botsToolResultMemoSet));

    case bot_tool_result_kind::MemoTruncated:
        return std::string(tr(key::botsToolResultMemoTruncated));

    case bot_tool_result_kind::MemoCleared:
        return std::string(tr(key::botsToolResultMemoCleared));
    }

    return action.results.at(index);
}

/** Folds the context the previous call may have left unfolded and appends the
    answer as the assistant message it already was, so the provider transcript
    keeps the same order the provider produced. `reply_text` is the line the
   room actually spoke rather than whatever the model first wrote, because a
   transcript that remembered an utterance nobody heard would have the bot
   answer itself. */
std::size_t bot_open_reply(server_bot &bot, const bot_call_result &result,
                           std::string_view reply_text) {
    bot_fold_entries(bot);

    const std::size_t assistant_index = bot.messages.size();

    engine::online::chat_message assistant;
    assistant.role = "assistant";
    assistant.content = reply_text;
    assistant.tool_calls = result.result.tool_calls;

    bot.messages.push_back(std::move(assistant));

    return assistant_index;
}

/** Appends the provider messages and the admin-window entries one reply
    produced: the tool traffic in call order, then one line per outcome, then
    the line the room spoke when there was one. The entries folded away below
   are already in `messages`, so the next fold must not add them twice. */
void bot_append_tool_traffic(server_state &state, server_bot &bot,
                             const bot_call_result &result,
                             const bot_action &action,
                             std::string_view reply_text) {
    for (std::size_t index = 0; index < result.result.tool_calls.size() &&
                                index < action.results.size();
         ++index) {
        const engine::online::chat_tool_call &call =
            result.result.tool_calls.at(index);

        engine::online::chat_message tool_message;
        tool_message.role = "tool";
        tool_message.tool_call_id = call.id;
        tool_message.content = action.results.at(index);

        bot.messages.push_back(std::move(tool_message));

        bot_push_entry(state, bot, bot_entry_kind::ToolCall,
                       {
                           .speaker = std::string_view{},
                           .text = bot_call_display_text(call),
                       });
    }

    for (std::size_t index = 0; index < action.results.size(); ++index) {
        const std::string text = index < action.result_kinds.size()
                                     ? bot_result_display_text(action, index)
                                     : action.results.at(index);

        bot_push_entry(state, bot, bot_entry_kind::ToolResult,
                       {.speaker = std::string_view{}, .text = text});
    }

    if (!reply_text.empty()) {
        bot_push_entry(state, bot, bot_entry_kind::Reply,
                       {.speaker = bot.character_name, .text = reply_text});
    }
}

/** Drops the utterance a reply carried when the room refused to speak it: the
    provider transcript must not keep a line nobody heard, but the tool calls of
   the same round did apply, so a reply with calls keeps them and loses only the
    rejected content while a bare utterance disappears whole. */
void bot_drop_refused_reply(server_bot &bot, std::size_t assistant_index) {
    if (bot.messages.at(assistant_index).tool_calls.empty()) {
        bot.messages.erase(bot.messages.begin() +
                           static_cast<long>(assistant_index));
    } else {
        bot.messages.at(assistant_index).content.clear();
    }

    if (!bot.context.empty() &&
        bot.context.back().kind == bot_entry_kind::Reply) {
        bot.context.pop_back();
    }
}

/** Appends the provider messages one normal call produced, reports the same
    traffic to the admin windows, and applies the room actions: the tone and
    the expression switch land at once, the utterance publishes before
    anything else moves, and a move the reply asked for defers until the
    utterance's audio has really finished playing, so a walk never cuts the
    speech off. A reply the scene's cooldown refuses leaves neither its content
    nor its Reply entry behind, while the round's tools still apply. A reply the
    room's moderation refuses undoes the same way and additionally leaves a
    notice the fold turns into a user line, because nothing reached the room
    and the transcript must not make the model believe it spoke.

    The reply's text is settled before a single message or entry is written,
    because what the transcript keeps must be what the room broadcast: a model
   that published its own reasoning loses that dump first, a preset the reply
   chose replaces the text beside it, and a body the fixed-length chat field
   cannot carry whole is refused instead of reaching the clients split. */
void bot_finish_normal(server_state &state, server_bot &bot,
                       bot_call_result &result, std::uint64_t now) {
    const data::map *map_ptr = server_map(state);
    const data::map no_map;
    const data::map &map_data = map_ptr != nullptr ? *map_ptr : no_map;

    const bot_content_cleaning cleaning =
        bot_sanitize_content(result.result.content);

    if (cleaning.stripped) {
        /** A body that arrived as reasoning is a provider misbehaving, not a
            choice the bot made, so it belongs in the log and not in the room.
         */
        engine::core::log_warning(engine::i18n::key::logBotsThinkingStripped,
                                  bot.character_name);
    }

    /** The tools run before the utterance is settled: the chosen preset decides
       the very text this round records, and a note the bot kept must already
       read back from the situational prompt of the next call. */
    const bot_repertoire repertoire{
        .expressions = bot.expressions,
        .presets = bot_preset_names(bot),
    };

    bot_action action = bot_apply_tool_calls(result.result.tool_calls, map_data,
                                             bot.info.scene, repertoire);

    if (action.memo_set) {
        bot.memo = action.memo;
    }

    const bot_reply_speech speech =
        bot_reply_speech_resolve(bot, action, cleaning.text);

    action.speak = !speech.text.empty();
    action.speech = speech.text;

    if (action.noop || (!action.speak && result.result.tool_calls.empty())) {
        /** A round that ended up with nothing to say and nothing done rests as
           long as one that stepped aside on purpose, so a model stuck producing
           bodies the room cannot speak does not spend one call every heartbeat.
         */
        bot.next_call_ticks = now + bot_noop_interval_ms;
    }

    const std::size_t assistant_index =
        bot_open_reply(bot, result, action.speech);

    bot_append_tool_traffic(state, bot, result, action, action.speech);

    bot.folded_ordinal = bot.next_ordinal - 1;

    if (action.tone_set) {
        bot.tone = action.tone;
    }

    if (action.expression) {
        bot_set_expression(state, bot, action.expression_index);
    }

    bot_speak_outcome outcome = bot_speak_outcome::Delivered;
    std::uint32_t published_utterance = 0;

    if (action.speak) {
        outcome = bot_speak(state, bot, action.speech, &published_utterance,
                            speech.preset_index);
    }

    if (outcome == bot_speak_outcome::Cooldown ||
        outcome == bot_speak_outcome::Blocked) {
        bot_drop_refused_reply(bot, assistant_index);
    }

    /** Only the moderation refusal is reported: the cooldown says nothing to
        the bot or anybody by design, while a refused line must be explained
        so the model can say something else instead of repeating it. */
    if (outcome == bot_speak_outcome::Blocked) {
        bot_push_entry(
            state, bot, bot_entry_kind::Notice,
            {.speaker = std::string_view{}, .text = "botsNoticeRefused"});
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

/** Counts one compression that produced nothing usable. Two in a row mean the
    conversation can no longer be summarized, so it is dropped instead of
    paying for another full-size prompt every heartbeat: the transcript returns
    to the bare system prompt and the stale occupancy is cleared too, while the
    entries the bot experienced meanwhile stay unfolded for the next fold. */
void bot_note_compression_failure(server_bot &bot) {
    ++bot.compression_failures;

    if (bot.compression_failures < 2) {
        return;
    }

    engine::online::chat_message system;
    system.role = "system";

    system.content = bot_system_prompt(bot.character_name, bot.persona,
                                       bot.character.gender, bot.background);

    bot.messages.clear();
    bot.messages.push_back(std::move(system));

    /** The watermark stays where the last fold left it: the lines the bot
        experienced while the compression call ran are still unfolded, and the
        next fold must hand them to the rebuilt transcript instead of skipping
        them. */
    bot.context_tokens = 0;

    bot.compression_failures = 0;

    engine::core::log_warning(engine::i18n::key::logBotsContextDiscarded,
                              bot.character_name);
}

/** Replaces the transcript with the fresh system prompt, the summary and the
    last whole turn, so the provider prefix starts small again; the summary
    request went out before the replacement, so it saw the whole conversation.

    The summary is scrubbed of thinking markers and must stay non-empty and
    valid UTF-8, because the provider's encoder throws on a broken body and a
    summary of nothing would silently erase the conversation; a compression
    yielding nothing usable keeps the transcript and counts as a failure.

    The cut keeps the transcript from its last `user` message on, because an
    assistant message carrying tool calls and its tool results must travel
    together and a fixed trailing count can start inside that group; without
    any user message only the system prompt and the summary survive. */
void bot_finish_compression(server_state &state, server_bot &bot,
                            bot_call_result &result) {
    const bot_content_cleaning cleaning =
        bot_sanitize_content(result.result.content);

    if (cleaning.text.empty() || !bot_text_valid_utf8(cleaning.text)) {
        engine::core::log_warning(engine::i18n::key::logBotsCompressionEmpty,
                                  bot.character_name);

        bot_note_compression_failure(bot);
        bot_release_call_result(result);
        return;
    }

    engine::online::chat_message system;
    system.role = "system";

    system.content = bot_system_prompt(bot.character_name, bot.persona,
                                       bot.character.gender, bot.background);

    engine::online::chat_message summary;
    summary.role = "user";
    summary.content = "Conversation summary: " + cleaning.text;

    std::vector<engine::online::chat_message> old = std::move(bot.messages);

    /** The last user message opens the one round that must survive whole; the
        system prompt at index zero is no turn and is rebuilt below. */
    std::size_t first = old.size();

    for (std::size_t index = old.size(); index > 1; --index) {
        if (old.at(index - 1).role == "user") {
            first = index - 1;
            break;
        }
    }

    bot.messages.clear();
    bot.messages.push_back(std::move(system));
    bot.messages.push_back(std::move(summary));

    std::ranges::move(old.begin() + static_cast<std::ptrdiff_t>(first),
                      old.end(), std::back_inserter(bot.messages));

    bot_push_entry(
        state, bot, bot_entry_kind::Notice,
        {.speaker = std::string_view{}, .text = "botsNoticeCompressed"});

    /* The compression notice stays admin-window-only: the fold skips notices
        other than the undelivered ones, so it never reaches the provider
        messages. Entries heard while the compression call ran stay unfolded,
        because advancing the watermark here would silently drop lines the
        transcript never held; they bundle into the first user message of the
        next normal call. */

    bot.compression_failures = 0;

    /** The compression prompt was the oversized transcript itself, so its
        reported occupancy describes the conversation just replaced and would
        make the next update compress again; the next normal call reports the
        rebuilt size. */
    bot.context_tokens = 0;

    bot.cache_permille = 0;

    bot_release_call_result(result);
}

/** Reports one failed call once; the next attempt waits for the heartbeat,
    so a provider outage cannot storm it with retries. */
void bot_log_call_failure(const server_bot &bot, std::string_view error) {
    const std::string detail(bot_utf8_prefix(error, bot_error_log_limit));

    engine::core::log_write(
        engine::core::log_level::Warning,
        engine::i18n::format(engine::i18n::key::logBotsCallFailed,
                             bot.character_name.c_str(), detail.c_str()));
}
} // namespace

void bot_collect_call(server_state &state, server_bot &bot, std::uint64_t now) {
    if (bot.pending == nullptr || !bot.pending->done.load()) {
        return;
    }

    const std::shared_ptr<bot_call_result> finished = bot.pending;

    bot.pending.reset();
    bot.call_running = false;

    /** Every wait and deferred move belonged to the reply this finished call
        answers; the finish itself schedules the next round again. */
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

        if (compression) {
            /** A transport failure counts like an empty summary: one retry is
                worth a heartbeat, but twice in a row means it never will. */
            bot_note_compression_failure(bot);
        }

        bot_release_call_result(*finished);
    } else if (compression) {
        bot_finish_compression(state, bot, *finished);
    } else {
        bot_finish_normal(state, bot, *finished, now);
    }

    bot.status = bot_status::Joined;
    bot_announce(state, bot);

    if (!failed && !compression &&
        bot_context_needs_compression(usage.prompt_tokens)) {
        bot_start_call(state, bot, true, now);
    }
}

void bot_discard_pending_call(server_state &state, server_bot &bot) {
    if (bot.pending == nullptr || !bot.pending->done.load()) {
        return;
    }

    bot_release_call_result(*bot.pending);

    bot.pending.reset();
    bot.call_running = false;
    bot_reset_voice_wait(bot);
    bot.status = bot_status::Joined;
    bot_announce(state, bot);
}
} // namespace manotete::game::net
