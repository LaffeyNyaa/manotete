#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/utf8.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/bot_brain_tone.h"
#include "manotete/game/net/protocol_core.h"

namespace manotete::game::net {
namespace {
using nlohmann::json;

/// The scene index whose folded display name matches `name`, or nothing; an
/// empty name never resolves, so a missing argument reads as unknown.
/// @param map_data Mutable map entity whose fields and files are updated.
/// @param name Borrowed display or entity name; caller keeps ownership.
/// @return The requested value, or nullopt when none is available.
/// @throws std::bad_alloc when allocating state or buffers.
std::optional<std::size_t> scene_index_folded(const data::map &map_data,
                                              std::string_view name) {
    const std::string folded = data::name_folded(name);

    if (folded.empty()) {
        return {};
    }

    for (std::size_t index = 0; index < map_data.scenes.size(); ++index) {
        if (data::name_folded(map_data.scenes.at(index).name) == folded) {
            return index;
        }
    }

    return {};
}

/// One string member read out of a tool call's JSON arguments; bundled so a
/// swapped pair cannot compile.
struct argument_member {
    std::string_view arguments;
    std::string_view key;
};

/// The string value of one JSON object member, or empty when the arguments
/// are not an object holding a string there.
/// @param argument Read-only argument_member borrowed for the call.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc or std::exception when allocating or when file, JSON
/// or engine operations
///         fail.
std::string string_argument(const argument_member &argument) {
    const json parsed =
        json::parse(std::string(argument.arguments), nullptr, false);

    if (parsed.is_discarded() || !parsed.is_object()) {
        return {};
    }

    const auto found = parsed.find(argument.key);

    if (found == parsed.end() || !found->is_string()) {
        return {};
    }

    return found->get<std::string>();
}

std::optional<std::uint32_t> uint_argument(const argument_member &argument) {
    const json parsed =
        json::parse(std::string(argument.arguments), nullptr, false);

    if (parsed.is_discarded() || !parsed.is_object()) {
        return {};
    }

    const auto found = parsed.find(argument.key);

    if (found == parsed.end() || !found->is_number_integer()) {
        return {};
    }

    if (found->is_number_unsigned()) {
        const std::uint64_t value = found->get<std::uint64_t>();

        if (value == 0U || value > std::numeric_limits<std::uint32_t>::max()) {
            return {};
        }

        return static_cast<std::uint32_t>(value);
    }

    const std::int64_t value = found->get<std::int64_t>();

    if (value <= 0 ||
        std::cmp_greater(value, std::numeric_limits<std::uint32_t>::max())) {
        return {};
    }

    return static_cast<std::uint32_t>(value);
}
} // namespace

std::string bot_tool_argument(std::string_view arguments,
                              std::string_view name) {
    return string_argument({.arguments = arguments, .key = name});
}

std::optional<std::uint32_t> bot_tool_uint_argument(std::string_view arguments,
                                                    std::string_view name) {
    return uint_argument({.arguments = arguments, .key = name});
}

/// Records one outcome the model reads back without naming a value for the
/// window; the two lists stay parallel, so a kind that carries a parameter
/// appends through the sibling below instead.
struct bot_brain_apply_io {
    static void record_kind(bot_action &action, std::string text,
                            bot_tool_result_kind kind) {
        action.results.push_back(std::move(text));
        action.result_params.emplace_back();
        action.result_targets.emplace_back();
        action.result_kinds.push_back(kind);
    }

    /// Records one outcome together with the scene, expression or tone token it
    /// was about, which the window localizes from.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param text Borrowed UTF-8 text; must outlive the call.
    /// @param kind Category discriminator selecting the handled case.
    /// @param param Borrowed std::string supplied by the caller.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void record_param(bot_action &action, std::string text,
                             bot_tool_result_kind kind, std::string param) {
        action.results.push_back(std::move(text));
        action.result_params.push_back(std::move(param));
        action.result_targets.emplace_back();
        action.result_kinds.push_back(kind);
    }

    static void record_item_call(bot_action &action, item::action_kind kind,
                                 std::uint32_t item, std::string target,
                                 bot_tool_result_kind placeholder) {
        const std::size_t index = action.results.size();

        record_kind(action, "The item action was not completed.", placeholder);

        action.item_calls.push_back({
            .kind = kind,
            .item = item,
            .target = std::move(target),
            .result_index = index,
        });
    }

    /// The scenes of one path joined in walking order, the way the model reads
    /// them back.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param path Game-form path using forward slashes.
    /// @return UTF-8 text produced by the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static std::string path_names(const data::map &map_data,
                                  const std::vector<std::int32_t> &path) {
        std::string names;

        for (std::size_t index = 0; index < path.size(); ++index) {
            if (index > 0) {
                names += ", ";
            }

            const auto step = static_cast<std::size_t>(path.at(index));

            names += map_data.scenes.at(step).name;
        }

        return names;
    }

    /// `move_to_adjacent_scene`: the request resolves against the map the same
    /// way a peer's move does, and only a neighbour of the scene the bot stood
    /// in when it replied is accepted.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param scene Scene identifier selecting the displayed scene.
    /// @param call_data Current bot brain call and its accumulated reply.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void
    apply_move_call(bot_action &action, const data::map &map_data,
                    std::int32_t scene,
                    const engine::online::chat_tool_call &call_data) {
        const std::string requested =
            string_argument({.arguments = call_data.arguments, .key = "scene"});

        const std::optional<std::size_t> target =
            scene_index_folded(map_data, requested);

        if (!target.has_value()) {
            bot_brain_apply_io::record_kind(action, "Unknown scene.",
                                            bot_tool_result_kind::UnknownScene);

            return;
        }

        if (scene < 0 ||
            static_cast<std::size_t>(scene) >= map_data.scenes.size() ||
            !map_data.scene_is_adjacent(static_cast<std::size_t>(scene),
                                        *target)) {
            bot_brain_apply_io::record_kind(
                action, "That scene is not adjacent to you.",
                bot_tool_result_kind::NotAdjacent);

            return;
        }

        action.move = true;
        action.scene = static_cast<std::int32_t>(*target);

        record_param(
            action, "You moved to " + map_data.scenes.at(*target).name + ".",
            bot_tool_result_kind::Moved, map_data.scenes.at(*target).name);
    }

    /// `query_path_to_scene`: a scene the bot already stands in needs no trip,
    /// and a disconnected one reports the failure with the requested name.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param scene Scene identifier selecting the displayed scene.
    /// @param call_data Current bot brain call and its accumulated reply.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void
    apply_path_call(bot_action &action, const data::map &map_data,
                    std::int32_t scene,
                    const engine::online::chat_tool_call &call_data) {
        const std::string requested =
            string_argument({.arguments = call_data.arguments, .key = "scene"});

        const std::optional<std::size_t> target =
            scene_index_folded(map_data, requested);

        if (!target.has_value()) {
            bot_brain_apply_io::record_kind(action, "Unknown scene.",
                                            bot_tool_result_kind::UnknownScene);

            return;
        }

        if (std::cmp_equal(*target, scene)) {
            bot_brain_apply_io::record_param(
                action,
                "You are already in " + map_data.scenes.at(*target).name + ".",
                bot_tool_result_kind::AlreadyThere,
                map_data.scenes.at(*target).name);

            return;
        }

        const std::vector<std::int32_t> path = bot_path_to_scene(
            map_data, scene, static_cast<std::int32_t>(*target));

        if (path.empty()) {
            record_param(action,
                         "No path leads to " +
                             map_data.scenes.at(*target).name + ".",
                         bot_tool_result_kind::PathNone,
                         map_data.scenes.at(*target).name);

            return;
        }

        const std::string names = path_names(map_data, path);

        record_param(action, "The path is: " + names + ".",
                     bot_tool_result_kind::PathFound, names);
    }

    /// `switch_expression`: the character's own expression list decides, so a
    /// name it never defined is rejected rather than silently ignored.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param expressions Read-only std::vector<std::string> borrowed for the
    /// call.
    /// @param call_data Current bot brain call and its accumulated reply.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void
    apply_expression_call(bot_action &action,
                          const std::vector<std::string> &expressions,
                          const engine::online::chat_tool_call &call_data) {
        const std::string requested = string_argument(
            {.arguments = call_data.arguments, .key = "expression"});

        const auto found = std::ranges::find(expressions, requested);

        if (found == expressions.end()) {
            bot_brain_apply_io::record_kind(
                action, "Unknown expression.",
                bot_tool_result_kind::UnknownExpression);

            return;
        }

        action.expression = true;

        action.expression_index =
            static_cast<std::uint32_t>(found - expressions.begin());

        record_param(action, "Your expression is now " + *found + ".",
                     bot_tool_result_kind::ExpressionSet, *found);
    }

    /// `set_delivery_tone`: an absent tone clears the sticky one, and an
    /// unknown token is refused while naming the tones the tool offers.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param call_data Current bot brain call and its accumulated reply.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void
    apply_tone_call(bot_action &action,
                    const engine::online::chat_tool_call &call_data) {
        const std::string requested =
            string_argument({.arguments = call_data.arguments, .key = "tone"});

        const tone_token_entry *entry = tone_token_find(requested);

        if (requested.empty()) {
            action.tone_set = true;
            action.tone = data::tts_tone::Default;

            bot_brain_apply_io::record_param(
                action, "Tone cleared.", bot_tool_result_kind::ToneCleared, "");

            return;
        }

        if (entry == nullptr) {
            bot_brain_apply_io::record_kind(
                action,
                "Unknown tone. Available tones: " + tone_token_list() + ".",
                bot_tool_result_kind::UnknownTone);

            return;
        }

        action.tone_set = true;
        action.tone = entry->tone;

        record_param(action, "Tone set to " + requested + ".",
                     bot_tool_result_kind::ToneSet, requested);
    }

    /// `speak_preset`: the character's own preset list decides, so a name it
    /// never defined is rejected rather than silently answered with something
    /// else. Only one line can leave the mouth at a time, so the last call of a
    /// round wins and the earlier one is rewritten to say it was replaced,
    /// which keeps the model from reading back two utterances it never spoke.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param presets Read-only std::vector<std::string> borrowed for the call.
    /// @param call_data Current bot brain call and its accumulated reply.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void
    apply_preset_call(bot_action &action,
                      const std::vector<std::string> &presets,
                      const engine::online::chat_tool_call &call_data) {
        const std::string requested = string_argument(
            {.arguments = call_data.arguments, .key = "preset"});

        const auto found = std::ranges::find(presets, requested);

        if (found == presets.end()) {
            bot_brain_apply_io::record_kind(
                action, "Unknown preset.", bot_tool_result_kind::UnknownPreset);

            return;
        }

        for (std::size_t index = action.result_kinds.size(); index > 0;
             --index) {
            if (action.result_kinds.at(index - 1) !=
                bot_tool_result_kind::PresetSpoken) {
                continue;
            }

            action.result_kinds.at(index - 1) =
                bot_tool_result_kind::PresetReplaced;

            action.results.at(index - 1) =
                "A later call spoke another preset instead.";

            break;
        }

        action.preset = true;

        action.preset_index = static_cast<std::size_t>(found - presets.begin());

        record_param(action, "You spoke the preset " + *found + ".",
                     bot_tool_result_kind::PresetSpoken, *found);
    }

    /// `set_memo`: one note per bot that always replaces the previous one, so a
    /// call carrying nothing clears the note instead of quietly keeping what
    /// the model meant to throw away. The stored text is what the prompt quotes
    /// every round, so it is clipped at a code-point boundary within the room's
    /// ceiling.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param call_data Current bot brain call and its accumulated reply.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void
    apply_memo_call(bot_action &action,
                    const engine::online::chat_tool_call &call_data) {
        const std::string arguments =
            string_argument({.arguments = call_data.arguments, .key = "memo"});

        const std::string_view note = engine::core::trim_ascii(arguments);

        const std::string_view kept = bot_utf8_prefix(note, bot_memo_bytes);

        action.memo_set = true;
        action.memo = kept;

        if (kept.empty()) {
            bot_brain_apply_io::record_param(
                action, "Memo cleared.", bot_tool_result_kind::MemoCleared, "");

            return;
        }

        if (kept.size() < note.size()) {
            bot_brain_apply_io::record_param(
                action,
                "Memo saved. Your note was longer than the room allows, "
                "so only its "
                "beginning was kept.",
                bot_tool_result_kind::MemoTruncated, "");

            return;
        }

        record_param(action, "Memo saved.", bot_tool_result_kind::MemoSet, "");
    }

    static void
    apply_item_call(bot_action &action,
                    const engine::online::chat_tool_call &call_data) {
        if (call_data.name == "search_item") {
            record_item_call(action, item::action_kind::Search, 0U, {},
                             bot_tool_result_kind::ItemSearch);

            return;
        }

        const std::optional<std::uint32_t> item_id =
            bot_tool_uint_argument(call_data.arguments, "item");

        if (!item_id.has_value()) {
            record_kind(
                action,
                "The call did not include a valid item id. Use the number "
                "after # in your item list.",
                bot_tool_result_kind::ItemInvalidId);

            return;
        }

        if (call_data.name == "show_item") {
            record_item_call(action, item::action_kind::Show, *item_id, {},
                             bot_tool_result_kind::ItemShow);

            return;
        }

        if (call_data.name == "drop_item") {
            record_item_call(action, item::action_kind::Drop, *item_id, {},
                             bot_tool_result_kind::ItemDrop);

            return;
        }

        std::string target = string_argument(
            {.arguments = call_data.arguments, .key = "target"});

        target = std::string(engine::core::trim_ascii(target));

        if (target.empty()) {
            record_kind(action,
                        "The call did not name a character to give the item "
                        "to.",
                        bot_tool_result_kind::ItemTargetMissing);

            return;
        }

        record_item_call(action, item::action_kind::Give, *item_id,
                         std::move(target), bot_tool_result_kind::ItemGive);
    }
};

bot_action
bot_apply_tool_calls(const std::vector<engine::online::chat_tool_call> &calls,
                     const data::map &map_data, std::int32_t scene,
                     const bot_repertoire &repertoire) {
    bot_action action;

    for (const engine::online::chat_tool_call &call_data : calls) {
        if (call_data.name == "move_to_adjacent_scene") {
            bot_brain_apply_io::apply_move_call(action, map_data, scene,
                                                call_data);

            continue;
        }

        if (call_data.name == "query_path_to_scene") {
            bot_brain_apply_io::apply_path_call(action, map_data, scene,
                                                call_data);

            continue;
        }

        if (call_data.name == "switch_expression") {
            bot_brain_apply_io::apply_expression_call(
                action, repertoire.expressions, call_data);

            continue;
        }

        if (call_data.name == "set_delivery_tone") {
            bot_brain_apply_io::apply_tone_call(action, call_data);
            continue;
        }

        if (call_data.name == "speak_preset") {
            bot_brain_apply_io::apply_preset_call(action, repertoire.presets,
                                                  call_data);

            continue;
        }

        if (call_data.name == "set_memo") {
            bot_brain_apply_io::apply_memo_call(action, call_data);
            continue;
        }

        if (call_data.name == "search_item" || call_data.name == "show_item" ||
            call_data.name == "give_item" || call_data.name == "drop_item") {
            bot_brain_apply_io::apply_item_call(action, call_data);
            continue;
        }

        if (call_data.name == "do_nothing") {
            action.noop = true;

            bot_brain_apply_io::record_kind(action, "You do nothing.",
                                            bot_tool_result_kind::Nothing);

            continue;
        }

        bot_brain_apply_io::record_param(action, "Unknown tool.",
                                         bot_tool_result_kind::UnknownTool,
                                         call_data.name);
    }

    return action;
}

std::vector<std::int32_t> bot_path_to_scene(const data::map &map_data,
                                            std::int32_t from,
                                            std::int32_t to) {
    const std::size_t count = map_data.scenes.size();

    if (from < 0 || to < 0 || from == to ||
        std::cmp_greater_equal(from, count) ||
        std::cmp_greater_equal(to, count)) {
        return {};
    }

    std::vector<std::int32_t> parent(count, -1);
    std::vector<bool> visited(count, false);
    std::vector<std::int32_t> queue;
    queue.reserve(count);
    queue.push_back(from);
    visited.at(static_cast<std::size_t>(from)) = true;

    for (std::size_t head = 0;
         head < queue.size() && !visited.at(static_cast<std::size_t>(to));
         ++head) {
        const auto current = static_cast<std::size_t>(queue.at(head));

        for (int next : map_data.scenes.at(current).adjacent) {
            if (next < 0 || std::cmp_greater_equal(next, count)) {
                continue;
            }

            const auto neighbor = static_cast<std::size_t>(next);

            if (visited.at(neighbor)) {
                continue;
            }

            visited.at(neighbor) = true;
            parent.at(neighbor) = static_cast<std::int32_t>(current);
            queue.push_back(next);
        }
    }

    if (!visited.at(static_cast<std::size_t>(to))) {
        return {};
    }

    std::vector<std::int32_t> path;

    for (std::int32_t step = to; step != from;
         step = parent.at(static_cast<std::size_t>(step))) {
        path.push_back(step);
    }

    std::ranges::reverse(path);

    return path;
}
} // namespace manotete::game::net
