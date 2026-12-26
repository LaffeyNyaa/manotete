#include "manotete/game/net/tool_call_applier.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/bot_brain_tone.h"

namespace manotete::game::net::detail {
struct tool_call_applier::impl {
    const data::map *map_data;
    std::int32_t scene;
    const bot_repertoire *repertoire;

    /// The scene index whose folded display name matches `name`, or nothing; an
    /// empty name never resolves, so a missing argument reads as unknown.
    /// @param name Borrowed display or entity name; caller keeps ownership.
    /// @return The requested value, or nullopt when none is available.
    /// @throws std::bad_alloc when allocating state or buffers.
    [[nodiscard]] std::optional<std::size_t>
    scene_index_folded(std::string_view name) const {
        const std::string folded = data::name_folded(name);

        if (folded.empty()) {
            return {};
        }

        for (std::size_t index = 0; index < map_data->scenes.size(); ++index) {
            if (data::name_folded(map_data->scenes.at(index).name) == folded) {
                return index;
            }
        }

        return {};
    }

    /// The scenes of one path joined in walking order, the way the model reads
    /// them back.
    /// @param path Game-form path using forward slashes.
    /// @return UTF-8 text produced by the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    [[nodiscard]] std::string
    path_names(const std::vector<std::int32_t> &path) const {
        std::string names;

        for (std::size_t index = 0; index < path.size(); ++index) {
            if (index > 0) {
                names += ", ";
            }

            const auto step = static_cast<std::size_t>(path.at(index));

            names += map_data->scenes.at(step).name;
        }

        return names;
    }

    /// `move_to_adjacent_scene`: the request resolves against the map the same
    /// way a peer's move does, and only a neighbour of the scene the bot stood
    /// in when it replied is accepted.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param call_data Current bot brain call and its accumulated reply.
    /// @throws std::bad_alloc when allocating state or buffers.
    void
    apply_move_call(bot_action &action,
                    const engine::online::chat_tool_call &call_data) const {
        const std::string requested =
            bot_tool_argument(call_data.arguments, "scene");

        const std::optional<std::size_t> target = scene_index_folded(requested);

        if (!target.has_value()) {
            impl::record_kind(action, "Unknown scene.",
                              bot_tool_result_kind::UnknownScene);

            return;
        }

        if (scene < 0 ||
            static_cast<std::size_t>(scene) >= map_data->scenes.size() ||
            !map_data->scene_is_adjacent(static_cast<std::size_t>(scene),
                                         *target)) {
            impl::record_kind(action, "That scene is not adjacent to you.",
                              bot_tool_result_kind::NotAdjacent);

            return;
        }

        action.move = true;
        action.scene = static_cast<std::int32_t>(*target);

        impl::record_param(
            action, "You moved to " + map_data->scenes.at(*target).name + ".",
            bot_tool_result_kind::Moved, map_data->scenes.at(*target).name);
    }

    /// `query_path_to_scene`: a scene the bot already stands in needs no trip,
    /// and a disconnected one reports the failure with the requested name.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param call_data Current bot brain call and its accumulated reply.
    /// @throws std::bad_alloc when allocating state or buffers.
    void
    apply_path_call(bot_action &action,
                    const engine::online::chat_tool_call &call_data) const {
        const std::string requested =
            bot_tool_argument(call_data.arguments, "scene");

        const std::optional<std::size_t> target = scene_index_folded(requested);

        if (!target.has_value()) {
            impl::record_kind(action, "Unknown scene.",
                              bot_tool_result_kind::UnknownScene);

            return;
        }

        if (std::cmp_equal(*target, scene)) {
            impl::record_param(action,
                               "You are already in " +
                                   map_data->scenes.at(*target).name + ".",
                               bot_tool_result_kind::AlreadyThere,
                               map_data->scenes.at(*target).name);

            return;
        }

        const std::vector<std::int32_t> path = bot_path_to_scene(
            *map_data, scene, static_cast<std::int32_t>(*target));

        if (path.empty()) {
            impl::record_param(action,
                               "No path leads to " +
                                   map_data->scenes.at(*target).name + ".",
                               bot_tool_result_kind::PathNone,
                               map_data->scenes.at(*target).name);

            return;
        }

        const std::string names = path_names(path);

        impl::record_param(action, "The path is: " + names + ".",
                           bot_tool_result_kind::PathFound, names);
    }

    /// `switch_expression`: the character's own expression list decides, so a
    /// name it never defined is rejected rather than silently ignored.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param call_data Current bot brain call and its accumulated reply.
    /// @throws std::bad_alloc when allocating state or buffers.
    void apply_expression_call(
        bot_action &action,
        const engine::online::chat_tool_call &call_data) const {
        const std::string requested =
            bot_tool_argument(call_data.arguments, "expression");

        const auto found =
            std::ranges::find(repertoire->expressions, requested);

        if (found == repertoire->expressions.end()) {
            impl::record_kind(action, "Unknown expression.",
                              bot_tool_result_kind::UnknownExpression);

            return;
        }

        action.expression = true;

        action.expression_index =
            static_cast<std::uint32_t>(found - repertoire->expressions.begin());

        impl::record_param(action, "Your expression is now " + *found + ".",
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
            bot_tool_argument(call_data.arguments, "tone");

        const tone_token_entry *entry = tone_token_find(requested);

        if (requested.empty()) {
            action.tone_set = true;
            action.tone = data::tts_tone::Default;

            impl::record_param(action, "Tone cleared.",
                               bot_tool_result_kind::ToneCleared, "");

            return;
        }

        if (entry == nullptr) {
            impl::record_kind(
                action,
                "Unknown tone. Available tones: " + tone_token_list() + ".",
                bot_tool_result_kind::UnknownTone);

            return;
        }

        action.tone_set = true;
        action.tone = entry->tone;

        impl::record_param(action, "Tone set to " + requested + ".",
                           bot_tool_result_kind::ToneSet, requested);
    }

    /// `speak_preset`: the character's own preset list decides, so a name it
    /// never defined is rejected rather than silently answered with something
    /// else. Only one line can leave the mouth at a time, so the last call of a
    /// round wins and the earlier one is rewritten to say it was replaced,
    /// which keeps the model from reading back two utterances it never spoke.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param call_data Current bot brain call and its accumulated reply.
    /// @throws std::bad_alloc when allocating state or buffers.
    void
    apply_preset_call(bot_action &action,
                      const engine::online::chat_tool_call &call_data) const {
        const std::string requested =
            bot_tool_argument(call_data.arguments, "preset");

        const auto found = std::ranges::find(repertoire->presets, requested);

        if (found == repertoire->presets.end()) {
            impl::record_kind(action, "Unknown preset.",
                              bot_tool_result_kind::UnknownPreset);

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

        action.preset_index =
            static_cast<std::size_t>(found - repertoire->presets.begin());

        impl::record_param(action, "You spoke the preset " + *found + ".",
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
            bot_tool_argument(call_data.arguments, "memo");

        const std::string_view note = engine::core::trim_ascii(arguments);

        const std::string_view kept = bot_utf8_prefix(note, bot_memo_bytes);

        action.memo_set = true;
        action.memo = kept;

        if (kept.empty()) {
            impl::record_param(action, "Memo cleared.",
                               bot_tool_result_kind::MemoCleared, "");

            return;
        }

        if (kept.size() < note.size()) {
            impl::record_param(
                action,
                "Memo saved. Your note was longer than the room allows, "
                "so only its "
                "beginning was kept.",
                bot_tool_result_kind::MemoTruncated, "");

            return;
        }

        impl::record_param(action, "Memo saved.", bot_tool_result_kind::MemoSet,
                           "");
    }

    /// `search_item`, `show_item`, `give_item` and `drop_item`: each becomes
    /// the item action the room executes against its authoritative state,
    /// keeping one placeholder outcome whose index the execution rewrites.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param call_data Current bot brain call and its accumulated reply.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void
    apply_item_call(bot_action &action,
                    const engine::online::chat_tool_call &call_data) {
        if (call_data.name == "search_item") {
            impl::record_item_call(action, item::action_kind::Search, 0U, {},
                                   bot_tool_result_kind::ItemSearch);

            return;
        }

        const std::optional<std::uint32_t> item_id =
            bot_tool_uint_argument(call_data.arguments, "item");

        if (!item_id.has_value()) {
            impl::record_kind(
                action,
                "The call did not include a valid item id. Use the number "
                "after # in your item list.",
                bot_tool_result_kind::ItemInvalidId);

            return;
        }

        if (call_data.name == "show_item") {
            impl::record_item_call(action, item::action_kind::Show, *item_id,
                                   {}, bot_tool_result_kind::ItemShow);

            return;
        }

        if (call_data.name == "drop_item") {
            impl::record_item_call(action, item::action_kind::Drop, *item_id,
                                   {}, bot_tool_result_kind::ItemDrop);

            return;
        }

        std::string target = bot_tool_argument(call_data.arguments, "target");

        target = std::string(engine::core::trim_ascii(target));

        if (target.empty()) {
            impl::record_kind(action,
                              "The call did not name a character to give the "
                              "item to.",
                              bot_tool_result_kind::ItemTargetMissing);

            return;
        }

        impl::record_item_call(action, item::action_kind::Give, *item_id,
                               std::move(target),
                               bot_tool_result_kind::ItemGive);
    }

    /// Records one outcome the model reads back without naming a value for the
    /// window; the two lists stay parallel, so a kind that carries a parameter
    /// appends through the sibling below instead.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param text Borrowed UTF-8 text; must outlive the call.
    /// @param kind Category discriminator selecting the handled case.
    /// @throws std::bad_alloc when allocating state or buffers.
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

    /// One item call, whose placeholder outcome sits at the index the execution
    /// later rewrites.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    /// @param kind Category discriminator selecting the handled case.
    /// @param item Item identifier the call names.
    /// @param target Borrowed std::string supplied by the caller.
    /// @param placeholder Category discriminator selecting the handled case.
    /// @throws std::bad_alloc when allocating state or buffers.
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
};

tool_call_applier::tool_call_applier(const data::map &map_data,
                                     std::int32_t scene,
                                     const bot_repertoire &repertoire)
    : impl_(std::make_unique<impl>(impl{
          .map_data = &map_data,
          .scene = scene,
          .repertoire = &repertoire,
      })) {}

tool_call_applier::~tool_call_applier() = default;

[[nodiscard]] bot_action tool_call_applier::apply(
    const std::vector<engine::online::chat_tool_call> &calls) const {
    bot_action action;

    for (const engine::online::chat_tool_call &call_data : calls) {
        if (call_data.name == "move_to_adjacent_scene") {
            impl_->apply_move_call(action, call_data);
            continue;
        }

        if (call_data.name == "query_path_to_scene") {
            impl_->apply_path_call(action, call_data);
            continue;
        }

        if (call_data.name == "switch_expression") {
            impl_->apply_expression_call(action, call_data);
            continue;
        }

        if (call_data.name == "set_delivery_tone") {
            impl::apply_tone_call(action, call_data);
            continue;
        }

        if (call_data.name == "speak_preset") {
            impl_->apply_preset_call(action, call_data);
            continue;
        }

        if (call_data.name == "set_memo") {
            impl::apply_memo_call(action, call_data);
            continue;
        }

        if (call_data.name == "search_item" || call_data.name == "show_item" ||
            call_data.name == "give_item" || call_data.name == "drop_item") {
            impl::apply_item_call(action, call_data);
            continue;
        }

        if (call_data.name == "do_nothing") {
            action.noop = true;

            impl::record_kind(action, "You do nothing.",
                              bot_tool_result_kind::Nothing);

            continue;
        }

        impl::record_param(action, "Unknown tool.",
                           bot_tool_result_kind::UnknownTool, call_data.name);
    }

    return action;
}
} // namespace manotete::game::net::detail
