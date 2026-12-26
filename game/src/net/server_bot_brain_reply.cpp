#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/bot_item_outcome.h"
#include "manotete/game/net/bot_reply_transcript.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_call.h"
#include "manotete/game/net/server_bots_context.h"
#include "manotete/game/net/server_bots_internal.h"

namespace manotete::game::net {
namespace {
constexpr std::uint64_t bot_noop_interval_ms = 30000;
constexpr std::size_t bot_error_log_limit = 200;

std::string tool_item_id_text(const engine::online::chat_tool_call &call) {
    const std::optional<std::uint32_t> id =
        bot_tool_uint_argument(call.arguments, "item");

    return id.has_value() ? std::to_string(*id) : std::string{};
}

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

    if (call.name == "search_item") {
        return std::string(tr(key::botsToolCallSearchItem));
    }

    if (call.name == "show_item") {
        return engine::i18n::format(key::botsToolCallShowItem,
                                    tool_item_id_text(call).c_str());
    }

    if (call.name == "give_item") {
        return engine::i18n::format(
            key::botsToolCallGiveItem, tool_item_id_text(call).c_str(),
            bot_tool_argument(call.arguments, "target").c_str());
    }

    if (call.name == "drop_item") {
        return engine::i18n::format(key::botsToolCallDropItem,
                                    tool_item_id_text(call).c_str());
    }

    if (call.name == "do_nothing") {
        return std::string(tr(key::botsToolCallNothing));
    }

    return engine::i18n::format(key::botsToolCallUnknown, call.name.c_str());
}

std::string bot_result_display_text(const bot_action &action,
                                    std::size_t index) {
    namespace key = engine::i18n::key;
    using engine::i18n::tr;

    // The parallel vectors are only aligned for a call whose results all
    // arrived; a caller passing another index must get an empty line instead
    // of a read past either vector.
    if (index >= action.results.size() || index >= action.result_kinds.size()) {
        return std::string{};
    }

    const std::string param = index < action.result_params.size()
                                  ? action.result_params.at(index)
                                  : std::string{};

    const std::string target = index < action.result_targets.size()
                                   ? action.result_targets.at(index)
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

    case bot_tool_result_kind::ItemSearch:
    case bot_tool_result_kind::ItemShow:
    case bot_tool_result_kind::ItemGive:
    case bot_tool_result_kind::ItemDrop:
        return action.results.at(index);

    case bot_tool_result_kind::ItemInvalidId:
        return std::string(tr(key::botsToolResultItemInvalidId));

    case bot_tool_result_kind::ItemTargetMissing:
        return std::string(tr(key::botsToolResultItemTargetMissing));

    case bot_tool_result_kind::ItemFound:
        return engine::i18n::format(key::botsToolResultItemFound,
                                    param.c_str());

    case bot_tool_result_kind::ItemNothingFound:
        return std::string(tr(key::botsToolResultItemNothingFound));

    case bot_tool_result_kind::ItemShown:
        return engine::i18n::format(key::botsToolResultItemShown,
                                    param.c_str());

    case bot_tool_result_kind::ItemGiven:
        return engine::i18n::format(key::botsToolResultItemGiven, param.c_str(),
                                    target.c_str());

    case bot_tool_result_kind::ItemDropped:
        return engine::i18n::format(key::botsToolResultItemDropped,
                                    param.c_str());

    case bot_tool_result_kind::ItemNotFound:
        return std::string(tr(key::botsToolResultItemNotFound));

    case bot_tool_result_kind::ItemNotHeld:
        return std::string(tr(key::botsToolResultItemNotHeld));

    case bot_tool_result_kind::ItemTargetNotFound:
        return std::string(tr(key::botsToolResultItemTargetNotFound));

    case bot_tool_result_kind::ItemTargetSelf:
        return std::string(tr(key::botsToolResultItemTargetSelf));

    case bot_tool_result_kind::ItemFailed:
        return std::string(tr(key::botsToolResultItemFailed));

    case bot_tool_result_kind::ItemCooldown:
        return std::string(tr(key::botsToolResultItemCooldown));
    }

    return action.results.at(index);
}

void bot_log_call_failure(const server_bot &bot, std::string_view error) {
    // The text can carry a provider's own error body, so it is cut on a UTF-8
    // boundary and sanitized before it reaches the log: control bytes would
    // otherwise drive the terminal the log may be shown in.
    const std::string detail(engine::core::sanitize_display_text(
        bot_utf8_prefix(error, bot_error_log_limit)));

    engine::core::log::write(
        engine::core::log_level::Warning,
        engine::i18n::format(engine::i18n::key::logBotsCallFailed,
                             bot.character_name.c_str(), detail.c_str()));
}
} // namespace

void server_state::bot_append_tool_traffic(server_bot &bot,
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

        bot_push_entry(bot, bot_entry_kind::ToolCall,
                       {
                           .speaker = std::string_view{},
                           .text = bot_call_display_text(call),
                       });
    }

    for (std::size_t index = 0; index < action.results.size(); ++index) {
        const std::string text = index < action.result_kinds.size()
                                     ? bot_result_display_text(action, index)
                                     : action.results.at(index);

        bot_push_entry(bot, bot_entry_kind::ToolResult,
                       {.speaker = std::string_view{}, .text = text});
    }

    if (!reply_text.empty()) {
        bot_push_entry(bot, bot_entry_kind::Reply,
                       {.speaker = bot.character_name, .text = reply_text});
    }
}

void server_state::bot_apply_item_calls(server_bot &bot, bot_action &action) {
    for (const bot_item_call &call : action.item_calls) {
        if (call.kind == item::action_kind::Search) {
            if (!item_search_ready(bot.player_id)) {
                detail::bot_item_outcome::set_outcome(
                    action, call, bot_tool_result_kind::ItemCooldown,
                    "You searched too recently. Wait a few seconds before "
                    "searching again.",
                    {}, {});

                continue;
            }

            const std::vector<std::uint32_t> floors =
                detail::bot_item_outcome::floor_ids(item_state().items,
                                                    bot.info.scene);

            const item_error error = item_action(bot.player_id, call.kind,
                                                 {.item = 0U, .target = 0U});

            if (error != item_error::None) {
                detail::bot_item_outcome::set_error(action, call, error);
                continue;
            }

            detail::bot_item_outcome::set_search_outcome(
                action, call,
                detail::bot_item_outcome::found(item_state().items, floors,
                                                bot.info.scene));

            continue;
        }

        std::uint32_t target_id = 0U;
        std::string target_name;

        if (call.kind == item::action_kind::Give) {
            target_id = detail::bot_item_outcome::resolve_target(
                peers(), bots(), roles(), bot, call, target_name);

            if (!detail::bot_item_outcome::give_target_ready(
                    action, call, bot.player_id, target_id)) {
                continue;
            }
        }

        const item::definition *entry =
            detail::bot_item_outcome::find_definition(item_state().items,
                                                      call.item);

        const item_error error = item_action(
            bot.player_id, call.kind, {.item = call.item, .target = target_id});

        if (error != item_error::None) {
            detail::bot_item_outcome::set_error(
                action, call,
                error == item_error::InvalidLocation && entry == nullptr
                    ? item_error::NotFound
                    : error);

            continue;
        }

        detail::bot_item_outcome::set_action_outcome(
            action, call,
            detail::bot_item_outcome::find_definition(item_state().items,
                                                      call.item),
            target_name);
    }
}

void server_state::bot_finish_normal(server_bot &bot, bot_call_result &result,
                                     std::uint64_t now) {
    const data::map *map_ptr = server_map();
    const data::map no_map;
    const data::map &map_data = map_ptr != nullptr ? *map_ptr : no_map;

    const bot_content_cleaning cleaning =
        bot_sanitize_content(result.result.content);

    if (cleaning.stripped) {
        // A body that arrived as reasoning is a provider misbehaving, not a
        // choice the bot made, so it belongs in the log and not in the room.
        engine::core::log_warning(engine::i18n::key::logBotsThinkingStripped,
                                  bot.character_name);
    }

    // The tools run before the utterance is settled: the chosen preset decides
    // the very text this round records, and a note the bot kept must already
    // read back from the situational prompt of the next call.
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
        // A round that ended up with nothing to say and nothing done rests as
        // long as one that stepped aside on purpose, so a model stuck producing
        // bodies the room cannot speak does not spend one call every heartbeat.
        bot.next_call_ticks = now + bot_noop_interval_ms;
    }

    const std::size_t assistant_index =
        detail::bot_reply_transcript::open_reply(bot, result, action.speech);

    bot_apply_item_calls(bot, action);

    bot_append_tool_traffic(bot, result, action, action.speech);

    bot.folded_ordinal = bot.next_ordinal - 1;

    if (action.tone_set) {
        bot.tone = action.tone;
    }

    if (action.expression) {
        bot_set_expression(bot, action.expression_index);
    }

    bot_speak_outcome outcome = bot_speak_outcome::Delivered;
    std::uint32_t published_utterance = 0;

    if (action.speak) {
        outcome = bot_speak(bot, action.speech, &published_utterance,
                            speech.preset_index);
    }

    if (outcome == bot_speak_outcome::Cooldown ||
        outcome == bot_speak_outcome::Blocked) {
        detail::bot_reply_transcript::drop_refused_reply(bot, assistant_index);
    }

    // Only the moderation refusal is reported: the cooldown says nothing to
    // the bot or anybody by design, while a refused line must be explained
    // so the model can say something else instead of repeating it.
    if (outcome == bot_speak_outcome::Blocked) {
        bot_push_entry(
            bot, bot_entry_kind::Notice,
            {.speaker = std::string_view{}, .text = bots_notice_refused});
    }

    if (action.move) {
        bot.pending_move = true;
        bot.pending_move_scene = action.scene;

        // Only an utterance that really published audio defers the move; a
        // reply nobody spoke for, or one the pipeline left without a voice,
        // walks on the next tick the way it always did.
        bot.pending_move_utterance =
            outcome == bot_speak_outcome::Delivered ? published_utterance : 0;
    }

    detail::bot_reply_transcript::record_usage(bot, result.result.usage);

    detail::bot_reply_transcript::release_call_result(result);
}

void server_state::bot_finish_compression(server_bot &bot,
                                          bot_call_result &result) {
    const bot_content_cleaning cleaning =
        bot_sanitize_content(result.result.content);

    if (cleaning.text.empty() || !bot_text_valid_utf8(cleaning.text)) {
        engine::core::log_warning(engine::i18n::key::logBotsCompressionEmpty,
                                  bot.character_name);

        detail::bot_reply_transcript::note_compression_failure(bot);
        detail::bot_reply_transcript::release_call_result(result);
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

    // The last user message opens the one round that must survive whole; the
    // system prompt at index zero is no turn and is rebuilt below.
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
        bot, bot_entry_kind::Notice,
        {.speaker = std::string_view{}, .text = bots_notice_compressed});

    // The compression notice stays admin-window-only: the fold skips notices
    // other than the undelivered ones, so it never reaches the provider
    // messages. Entries heard while the compression call ran stay unfolded,
    // because advancing the watermark here would silently drop lines the
    // transcript never held; they bundle into the first user message of the
    // next normal call.

    bot.compression_failures = 0;

    // The compression prompt was the oversized transcript itself, so its
    // reported occupancy describes the conversation just replaced and would
    // make the next update compress again; the next normal call reports the
    // rebuilt size.
    bot.context_tokens = 0;

    bot.cache_permille = 0;

    detail::bot_reply_transcript::release_call_result(result);
} // namespace

void server_state::bot_collect_call(server_bot &bot, std::uint64_t now) {
    if (bot.pending == nullptr || !bot.pending->done.load()) {
        return;
    }

    const std::shared_ptr<bot_call_result> finished = bot.pending;

    bot.pending.reset();
    bot.call_running = false;

    // Every wait and deferred move belonged to the reply this finished call
    // answers; the finish itself schedules the next round again.
    server_bot_ops::bot_reset_voice_wait(bot);

    const bool failed = finished->failed;
    const bool compression = finished->compression;
    const engine::online::chat_usage usage = finished->result.usage;

    // The heartbeat resets before the finish, not after: a delivered
    // utterance schedules the bot's own next round inside the finish,
    // and that scheduling may only shorten the fresh heartbeat, never
    // be clobbered by it. The finish itself runs while the status still
    // reports Thinking, which the room-action predicate accepts.
    bot.next_call_ticks = now + bot_call_interval_ms;

    if (failed) {
        bot_log_call_failure(bot, finished->error);

        if (compression) {
            // A transport failure counts like an empty summary: one retry is
            // worth a heartbeat, but twice in a row means it never will.
            detail::bot_reply_transcript::note_compression_failure(bot);
        }

        detail::bot_reply_transcript::release_call_result(*finished);
    } else if (compression) {
        bot_finish_compression(bot, *finished);
    } else {
        bot_finish_normal(bot, *finished, now);
    }

    bot.status = bot_status::Joined;
    bot_announce(bot);

    if (!failed && !compression &&
        bot_context_needs_compression(usage.prompt_tokens)) {
        bot_start_call(bot, true, now);
    }
}

void server_state::bot_discard_pending_call(server_bot &bot) {
    if (bot.pending == nullptr || !bot.pending->done.load()) {
        return;
    }

    detail::bot_reply_transcript::release_call_result(*bot.pending);

    bot.pending.reset();
    bot.call_running = false;
    server_bot_ops::bot_reset_voice_wait(bot);
    bot.status = bot_status::Joined;
    bot_announce(bot);
}
} // namespace manotete::game::net
