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
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/server.h"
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
    const std::string detail(bot_utf8_prefix(error, bot_error_log_limit));

    engine::core::log::write(
        engine::core::log_level::Warning,
        engine::i18n::format(engine::i18n::key::logBotsCallFailed,
                             bot.character_name.c_str(), detail.c_str()));
}

/// One presence an item action may name as its receiver, paired with the id
/// that presence resolves to so a name can never travel without its owner.
struct bot_item_target {
    std::string_view name;
    std::uint32_t id = 0;
};

/// The item half of a bot reply: the tools resolve and execute against the
/// room's authoritative item state, then rewrite the placeholder feedback the
/// brain appended into the outcome the model and the admin window read.
struct bot_item_call_io {
    static void set_outcome(bot_action &action, const bot_item_call &call,
                            bot_tool_result_kind kind, std::string text,
                            std::string param, std::string target) {
        if (call.result_index >= action.results.size() ||
            call.result_index >= action.result_kinds.size()) {
            return;
        }

        action.results.at(call.result_index) = std::move(text);
        action.result_kinds.at(call.result_index) = kind;

        if (call.result_index < action.result_params.size()) {
            action.result_params.at(call.result_index) = std::move(param);
        }

        if (call.result_index < action.result_targets.size()) {
            action.result_targets.at(call.result_index) = std::move(target);
        }
    }

    /// Turns one refused action into the text the model reads back.
    static void set_error(bot_action &action, const bot_item_call &call,
                          item_error error) {
        switch (error) {
        case item_error::NotFound:
            set_outcome(
                action, call, bot_tool_result_kind::ItemNotFound,
                "No item has that id. Check the item lists in your current "
                "situation.",
                {}, {});

            return;

        case item_error::InvalidLocation:
            set_outcome(
                action, call, bot_tool_result_kind::ItemNotHeld,
                "You do not hold that item. Check the items you hold in your "
                "current situation.",
                {}, {});

            return;

        default:
            set_outcome(action, call, bot_tool_result_kind::ItemFailed,
                        "The item action could not be completed. Try again.",
                        {}, {});

            return;
        }
    }

    /// The ids of the items lying on `scene`'s floor before a search runs.
    static std::vector<std::uint32_t>
    floor_ids(const std::vector<item::definition> &items, std::int32_t scene) {
        std::vector<std::uint32_t> ids;

        for (const item::definition &entry : items) {
            if (entry.where.kind == item::location_kind::Scene &&
                entry.where.scene == scene) {
                ids.push_back(entry.id);
            }
        }

        return ids;
    }

    static const item::definition *
    find_definition(const std::vector<item::definition> &items,
                    std::uint32_t id) {
        const auto found =
            std::ranges::find_if(items, [id](const item::definition &entry) {
                return entry.id == id;
            });

        return found == items.end() ? nullptr : &*found;
    }

    /// The item a search picked up: the first floor id that no longer lies on
    /// the searcher's floor, because the search moved it to the searcher.
    static const item::definition *
    found(const std::vector<item::definition> &items,
          const std::vector<std::uint32_t> &floor_ids, std::int32_t scene) {
        for (std::uint32_t id : floor_ids) {
            const item::definition *entry = find_definition(items, id);

            if (entry != nullptr &&
                (entry->where.kind != item::location_kind::Scene ||
                 entry->where.scene != scene)) {
                return entry;
            }
        }

        return nullptr;
    }

    static void set_search_outcome(bot_action &action,
                                   const bot_item_call &call,
                                   const item::definition *picked) {
        if (picked == nullptr) {
            set_outcome(action, call, bot_tool_result_kind::ItemNothingFound,
                        "You found nothing.", {}, {});

            return;
        }

        const std::string label = bot_item_label(*picked);

        set_outcome(action, call, bot_tool_result_kind::ItemFound,
                    "You found " + label + ".", label, {});
    }

    /// The same-scene presences one give may name, in the order the room
    /// resolves them: joined peers, the room's other bots, then unheld unique
    /// roles.
    /// @throws std::bad_alloc when collecting the candidates allocates.
    static std::vector<bot_item_target>
    targets(const std::vector<server_peer> &peers,
            const std::vector<server_bot> &bots,
            const std::vector<server_role> &roles, const server_bot &bot) {
        std::vector<bot_item_target> candidates;

        for (const server_peer &peer : peers) {
            const std::string_view name = wire_text(peer.info.character_name);

            if (holds_slot(peer) && peer.ingame && !peer.observer &&
                peer.info.scene == bot.info.scene && !name.empty()) {
                candidates.push_back({.name = name, .id = peer.id});
            }
        }

        for (const server_bot &other : bots) {
            if (other.player_id != bot.player_id && bot_in_room(other.status) &&
                other.info.scene == bot.info.scene &&
                !other.character_name.empty()) {
                candidates.push_back(
                    {.name = other.character_name, .id = other.player_id});
            }
        }

        for (const server_role &role : roles) {
            if (role.unique && role.holder == 0U &&
                role.info.scene == bot.info.scene && !role.name.empty()) {
                candidates.push_back(
                    {.name = role.name, .id = role.virtual_id});
            }
        }

        return candidates;
    }

    /// The receiver one give names: the bot itself when the call folded its own
    /// name, otherwise the first same-scene presence with that name.
    /// @throws std::bad_alloc when collecting the candidates allocates.
    static std::uint32_t resolve_target(const std::vector<server_peer> &peers,
                                        const std::vector<server_bot> &bots,
                                        const std::vector<server_role> &roles,
                                        const server_bot &bot,
                                        const bot_item_call &call,
                                        std::string &target_name) {
        const std::string folded = data::name_folded(call.target);

        if (folded.empty()) {
            return 0U;
        }

        if (folded == data::name_folded(bot.character_name)) {
            return bot.player_id;
        }

        const std::vector<bot_item_target> candidates =
            targets(peers, bots, roles, bot);

        for (const bot_item_target &candidate : candidates) {
            if (data::name_folded(candidate.name) == folded) {
                target_name.assign(candidate.name);
                return candidate.id;
            }
        }

        return 0U;
    }

    /// Writes the refusal for a give whose receiver is the bot itself or nobody
    /// present.
    /// @return True when the give may run.
    static bool give_target_ready(bot_action &action, const bot_item_call &call,
                                  std::uint32_t self_id,
                                  std::uint32_t target_id) {
        if (target_id == self_id) {
            set_outcome(action, call, bot_tool_result_kind::ItemTargetSelf,
                        "You cannot give an item to yourself.", {}, {});

            return false;
        }

        if (target_id == 0U) {
            set_outcome(
                action, call, bot_tool_result_kind::ItemTargetNotFound,
                "No one in this scene has that character name. Check the "
                "present characters in your current situation.",
                {}, {});

            return false;
        }

        return true;
    }

    /// Writes the outcome of a successful targeted action; a give also names
    /// the receiver in the text the model reads back.
    static void set_action_outcome(bot_action &action,
                                   const bot_item_call &call,
                                   const item::definition *entry,
                                   std::string_view target_name) {
        const std::string label =
            entry != nullptr ? bot_item_label(*entry) : std::string{};

        if (call.kind == item::action_kind::Show) {
            set_outcome(action, call, bot_tool_result_kind::ItemShown,
                        "You showed " + label + ".", label, {});

            return;
        }

        if (call.kind == item::action_kind::Give) {
            std::string text{"You gave "};
            text += label;
            text += " to ";
            text += target_name;
            text += '.';

            set_outcome(action, call, bot_tool_result_kind::ItemGiven,
                        std::move(text), label, std::string(target_name));

            return;
        }

        set_outcome(action, call, bot_tool_result_kind::ItemDropped,
                    "You dropped " + label + " here.", label, {});
    }
};

struct server_bot_brain_reply_io {
    static void bot_record_usage(server_bot &bot,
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

    static void bot_release_call_result(bot_call_result &result) {
        std::string{}.swap(result.result.content);
        std::string{}.swap(result.result.reasoning);
        std::string{}.swap(result.result.finish_reason);

        std::vector<engine::online::chat_tool_call>{}.swap(
            result.result.tool_calls);

        std::string{}.swap(result.error);
    }

    static std::size_t bot_open_reply(server_bot &bot,
                                      const bot_call_result &result,
                                      std::string_view reply_text) {
        server_bot_ops::bot_fold_entries(bot);

        const std::size_t assistant_index = bot.messages.size();

        engine::online::chat_message assistant;
        assistant.role = "assistant";
        assistant.content = reply_text;
        assistant.tool_calls = result.result.tool_calls;

        bot.messages.push_back(std::move(assistant));

        return assistant_index;
    }

    static void bot_drop_refused_reply(server_bot &bot,
                                       std::size_t assistant_index) {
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

    static void bot_note_compression_failure(server_bot &bot) {
        ++bot.compression_failures;

        if (bot.compression_failures < 2) {
            return;
        }

        engine::online::chat_message system;
        system.role = "system";

        system.content =
            bot_system_prompt(bot.character_name, bot.persona,
                              bot.character.gender, bot.background);

        bot.messages.clear();
        bot.messages.push_back(std::move(system));

        // The watermark stays where the last fold left it: the lines the bot
        // experienced while the compression call ran are still unfolded, and
        // the next fold must hand them to the rebuilt transcript instead of
        // skipping them.
        bot.context_tokens = 0;

        bot.compression_failures = 0;

        engine::core::log_warning(engine::i18n::key::logBotsContextDiscarded,
                                  bot.character_name);
    }
};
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
                bot_item_call_io::set_outcome(
                    action, call, bot_tool_result_kind::ItemCooldown,
                    "You searched too recently. Wait a few seconds before "
                    "searching again.",
                    {}, {});

                continue;
            }

            const std::vector<std::uint32_t> floors =
                bot_item_call_io::floor_ids(item_state().items, bot.info.scene);

            const item_error error = item_action(bot.player_id, call.kind,
                                                 {.item = 0U, .target = 0U});

            if (error != item_error::None) {
                bot_item_call_io::set_error(action, call, error);
                continue;
            }

            bot_item_call_io::set_search_outcome(
                action, call,
                bot_item_call_io::found(item_state().items, floors,
                                        bot.info.scene));

            continue;
        }

        std::uint32_t target_id = 0U;
        std::string target_name;

        if (call.kind == item::action_kind::Give) {
            target_id = bot_item_call_io::resolve_target(
                peers(), bots(), roles(), bot, call, target_name);

            if (!bot_item_call_io::give_target_ready(
                    action, call, bot.player_id, target_id)) {
                continue;
            }
        }

        const item::definition *entry =
            bot_item_call_io::find_definition(item_state().items, call.item);

        const item_error error = item_action(
            bot.player_id, call.kind, {.item = call.item, .target = target_id});

        if (error != item_error::None) {
            bot_item_call_io::set_error(action, call,
                                        error == item_error::InvalidLocation &&
                                                entry == nullptr
                                            ? item_error::NotFound
                                            : error);

            continue;
        }

        bot_item_call_io::set_action_outcome(
            action, call,
            bot_item_call_io::find_definition(item_state().items, call.item),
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
        server_bot_brain_reply_io::bot_open_reply(bot, result, action.speech);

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
        server_bot_brain_reply_io::bot_drop_refused_reply(bot, assistant_index);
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

    server_bot_brain_reply_io::bot_record_usage(bot, result.result.usage);

    server_bot_brain_reply_io::bot_release_call_result(result);
}

void server_state::bot_finish_compression(server_bot &bot,
                                          bot_call_result &result) {
    const bot_content_cleaning cleaning =
        bot_sanitize_content(result.result.content);

    if (cleaning.text.empty() || !bot_text_valid_utf8(cleaning.text)) {
        engine::core::log_warning(engine::i18n::key::logBotsCompressionEmpty,
                                  bot.character_name);

        server_bot_brain_reply_io::bot_note_compression_failure(bot);
        server_bot_brain_reply_io::bot_release_call_result(result);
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

    server_bot_brain_reply_io::bot_release_call_result(result);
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
            server_bot_brain_reply_io::bot_note_compression_failure(bot);
        }

        server_bot_brain_reply_io::bot_release_call_result(*finished);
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

    server_bot_brain_reply_io::bot_release_call_result(*bot.pending);

    bot.pending.reset();
    bot.call_running = false;
    server_bot_ops::bot_reset_voice_wait(bot);
    bot.status = bot_status::Joined;
    bot_announce(bot);
}
} // namespace manotete::game::net
