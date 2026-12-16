#include "manotete/game/net/bot_brain.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/utf8.h"
#include "manotete/game/net/protocol_core.h"

namespace manotete::game::net {
namespace {
using nlohmann::json;

/** The prompt occupancy at which a conversation must be summarized before it
    is sent again: a prompt that reaches the provider's 200K-token window
    fails the call instead of answering, so the room compresses at half that
    window and never lets a conversation grow near the failure point. */
constexpr std::uint32_t bot_context_token_limit = 100000;

/** The scene index whose folded display name matches `name`, or nothing; an
    empty name never resolves, so a missing argument reads as unknown. */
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

/** One string member read out of a tool call's JSON arguments; bundled so a
    swapped pair cannot compile. */
struct argument_member {
    std::string_view arguments;
    std::string_view key;
};

/** The string value of one JSON object member, or empty when the arguments
    are not an object holding a string there. */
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

std::string join_names(const std::vector<std::string> &names) {
    std::string joined;

    for (std::size_t index = 0; index < names.size(); ++index) {
        if (index > 0) {
            joined += ", ";
        }

        joined += names.at(index);
    }

    return joined;
}

engine::online::chat_tool make_tool(std::string name, std::string description,
                                    std::string parameters_json) {
    engine::online::chat_tool tool;
    tool.name = std::move(name);
    tool.description = std::move(description);
    tool.parameters_json = std::move(parameters_json);
    return tool;
}

/** One delivery tone the model may name: the English token the tool accepts,
    in the order the schema lists it, and the tone it selects. */
struct tone_token_entry {
    std::string_view token;
    data::tts_tone tone;
};

constexpr std::array<tone_token_entry, 6> tone_tokens{
    {
        {.token = "happy", .tone = data::tts_tone::Happy},
        {.token = "sad", .tone = data::tts_tone::Sad},
        {.token = "angry", .tone = data::tts_tone::Angry},
        {.token = "gentle", .tone = data::tts_tone::Gentle},
        {.token = "excited", .tone = data::tts_tone::Excited},
        {.token = "fearful", .tone = data::tts_tone::Fearful},
    },
};

std::string tone_token_list() {
    std::string list;

    for (const tone_token_entry &entry : tone_tokens) {
        if (!list.empty()) {
            list += ", ";
        }

        list += entry.token;
    }

    return list;
}

const tone_token_entry *tone_token_find(std::string_view token) {
    for (const tone_token_entry &entry : tone_tokens) {
        if (entry.token == token) {
            return &entry;
        }
    }

    return nullptr;
}

/** The lowercased text an inline thinking marker starts with. A body is matched
    in its ASCII-lowercased copy so the markers are found whatever case the
    provider used, and folding only ever changes letters, so every offset the
    search yields is also an offset into the original text. The prefix alone is
    the match, so a longer tag name and an identifier carried by the closer are
    tolerated the way a leaked block really arrives. */
constexpr std::string_view thinking_open = "<think";

constexpr std::string_view thinking_close = "</think";

/** The byte just past the `>` that ends the marker at `start`, or npos when the
    marker was cut off before it. The marker's own text holds no `>`, so the
    first one at or after the start is exactly the one that closes it. */
std::size_t marker_end(std::string_view folded, std::size_t start) {
    const std::size_t end = folded.find('>', start);
    return end == std::string_view::npos ? std::string_view::npos : end + 1;
}

/** Where a closer scan runs: the first byte it may read and the byte one past
    the last a closer may belong to. */
struct closer_bounds {
    std::size_t from;
    std::size_t until;
};

/** The byte just past the last whole closer at or after `from` that precedes
    `bounds.until`, or npos when the run holds none. A closer whose `>` never
    arrived is
    still reasoning, so the scan stops there, and a closer behind a later
    opener belongs to that block instead of this run. */
std::size_t closer_run_end(std::string_view folded, closer_bounds bounds) {
    std::size_t end = std::string_view::npos;

    for (std::size_t at = folded.find(thinking_close, bounds.from);
         at != std::string_view::npos && at < bounds.until;
         at = folded.find(thinking_close, at + 1)) {
        const std::size_t past = marker_end(folded, at);

        if (past == std::string_view::npos) {
            break;
        }

        end = past;
    }

    return end;
}

/** The byte offset just past the last whole, well-formed code point of `text`
    within `limit` bytes. */
std::size_t utf8_valid_end(std::string_view text, std::size_t limit) {
    const std::size_t bound = std::min(limit, text.size());

    std::size_t offset = 0;

    while (offset < bound) {
        const engine::core::utf8_codepoint step =
            engine::core::utf8_decode(text, offset);

        /** A malformed, truncated, overlong or out-of-range sequence decodes as
            the replacement character over one byte, while a genuine U+FFFD
            arrives over three, so the consumed length is what tells them apart.
         */
        if (step.code == char32_t{0xFFFD} && step.length <= 1) {
            break;
        }

        if (offset + step.length > bound) {
            break;
        }

        offset += step.length;
    }

    return offset;
}
} // namespace

std::string_view bot_gender_word(data::gender_kind gender) {
    if (gender == data::gender_kind::Male) {
        return "male";
    }

    if (gender == data::gender_kind::Female) {
        return "female";
    }

    return "other";
}

std::string bot_present_label(std::string_view name, data::gender_kind gender) {
    std::string label{name};
    label += " (";
    label += bot_gender_word(gender);
    label += ')';
    return label;
}

std::string bot_system_prompt(std::string_view character_name,
                              std::string_view persona,
                              data::gender_kind gender,
                              std::string_view background) {
    std::string prompt = "You are a character in the game world, and you play ";
    prompt += character_name;
    prompt += ". You are ";
    prompt += bot_gender_word(gender);

    prompt += ". Your replies are treated directly as your speech; you cannot "
              "speak while the speech cooldown is active. Your speech is "
              "perceived by everyone in the current scene as text. When the "
              "room synthesizes voices, everyone in the current scene hears it "
              "too, and the sound carries to everyone within earshot in nearby "
              "scenes. You can call tools regardless of the speech cooldown. "
              "Your speech is spoken dialogue only: never narrate facial "
              "expressions, gestures, actions or inner thoughts, and never put "
              "anything in parentheses or brackets; say everything out loud as "
              "plain spoken sentences. Say exactly one sentence per reply; you "
              "will be prompted again after each delivered utterance, so "
              "continue longer thoughts over your following replies. Never "
              "speak to yourself: you never answer or continue your own "
              "utterances, and you only speak when somebody else can perceive "
              "you."
              "\n\nYour persona is as follows:\n\n---\n";

    prompt += persona;
    prompt += "\n---";

    if (!background.empty()) {
        prompt += "\n\nThe world background is as follows:\n\n---\n";
        prompt += background;
        prompt += "\n---";
    }

    return prompt;
}

std::string bot_situational_prompt(const bot_situation &situation) {
    std::string prompt = "Current scene: ";
    prompt += situation.scene_name;
    prompt += ". ";

    if (!situation.present_names.empty()) {
        prompt += "Present here: ";
        prompt += join_names(situation.present_names);
        prompt += '.';
    } else if (situation.nearby_listeners) {
        prompt += "Nobody is in this scene, but people nearby can hear you.";
    } else {
        prompt += "You are alone.";
    }

    /** The adjacent scenes, the expression and the tone ride here instead of
       the tool or system prompts because those are the bytes the provider
       caches, and because a rebuilt transcript must not forget what the bot
       can still see, show and sound like. */
    if (!situation.adjacent_names.empty()) {
        prompt += "\nAdjacent scenes: ";
        prompt += join_names(situation.adjacent_names);
        prompt += '.';
    }

    if (!situation.expression.empty()) {
        prompt += "\nYour current expression: ";
        prompt += situation.expression;
        prompt += '.';
    }

    if (!situation.tone.empty()) {
        prompt += "\nYour current delivery tone: ";
        prompt += situation.tone;
        prompt += '.';
    }

    if (!situation.memo.empty()) {
        prompt += "\nYour memo: ";
        prompt += situation.memo;

        prompt += ". This note is yours alone: nobody else can see it, and it "
                  "stays until you change it.";
    }

    return prompt;
}

std::string bot_heard_text(std::string_view speaker, std::string_view text) {
    if (speaker.empty()) {
        return std::string(text);
    }

    return std::string(speaker) + ": " + std::string(text);
}

std::vector<engine::online::chat_tool>
bot_tools(bool can_move, const std::vector<std::string> &expressions,
          bool tone_available, const std::vector<std::string> &presets) {
    std::vector<engine::online::chat_tool> tools;
    tools.reserve(7);

    if (can_move) {
        tools.push_back(make_tool(
            "move_to_adjacent_scene",
            "Walk from the scene you are in to a scene adjacent to it. The "
            "adjacent scenes are listed in your current situation.",
            R"({"type":"object","properties":{"scene":{"type":"string","description":"The name of the adjacent scene to walk to"}},"required":["scene"]})"));
    }

    tools.push_back(make_tool(
        "query_path_to_scene",
        "List the scenes to walk through, in order, to reach any scene of the "
        "map.",
        R"({"type":"object","properties":{"scene":{"type":"string","description":"The name of the scene to find a path to"}},"required":["scene"]})"));

    if (!expressions.empty()) {
        tools.push_back(make_tool(
            "switch_expression",
            "Change the expression your character currently shows.\n\n"
            "Available expressions: " +
                join_names(expressions),
            R"({"type":"object","properties":{"expression":{"type":"string","description":"The name of the expression to show"}},"required":["expression"]})"));
    }

    /** A preset is offered only to a character that owns preset lines, because
        a preset is the character's own recorded speech and nothing the model
       may invent: the room refuses any name the character never wrote. */
    if (!presets.empty()) {
        tools.push_back(make_tool(
            "speak_preset",
            "Speak one of your character's own preset lines instead of writing "
            "your own. Calling this delivers that preset's text as your "
            "utterance, with the preset's recorded voice when it has one, and "
            "whatever else you wrote in the same reply goes unspoken.\n\n"
            "Available presets: " +
                join_names(presets),
            R"({"type":"object","properties":{"preset":{"type":"string","description":"The name of the preset line to speak"}},"required":["preset"]})"));
    }

    if (tone_available) {
        std::string description =
            "Set how all your later replies are delivered; the tone lasts "
            "until you change it again. Omit the tone to clear it.\n\n"
            "Available tones: ";

        description += tone_token_list();

        tools.push_back(make_tool(
            "set_delivery_tone", std::move(description),
            R"({"type":"object","properties":{"tone":{"type":"string","enum":["happy","sad","angry","gentle","excited","fearful"],"description":"The delivery tone for all your later replies; omit it to clear the tone"}}})"));
    }

    /** The memo is offered always, even to a character with nothing else to do,
        because what a bot decides to remember is the one thing the room cannot
        reconstruct for it once its context was summarized. */
    tools.push_back(make_tool(
        "set_memo",
        "Keep one note to yourself that every later round reads back, even "
        "after "
        "your conversation was summarized away; nobody but you ever sees it. "
        "Write "
        "down what must not be forgotten: facts you learned, agreements you "
        "made, "
        "what you are investigating and how far you got. The note is a single "
        "block of text that replaces the previous one, so rewrite the whole "
        "note "
        "you want kept, and keep it short. Omit the text to clear the note.",
        R"({"type":"object","properties":{"memo":{"type":"string","description":"The whole note to keep from now on; empty or omitted clears it"}}})"));

    tools.push_back(make_tool(
        "do_nothing",
        "Stay in the scene, keep the current expression and say nothing.",
        R"({"type":"object","properties":{}})"));

    return tools;
}

std::string bot_tool_argument(std::string_view arguments,
                              std::string_view name) {
    return string_argument({.arguments = arguments, .key = name});
}

data::tts_tone bot_tone_from_token(std::string_view token) {
    const tone_token_entry *entry = tone_token_find(token);
    return entry != nullptr ? entry->tone : data::tts_tone::Default;
}

std::string_view bot_tone_token(data::tts_tone tone) {
    for (const tone_token_entry &entry : tone_tokens) {
        if (entry.tone == tone) {
            return entry.token;
        }
    }

    return {};
}

/** Records one outcome the model reads back without naming a value for the
    window; the two lists stay parallel, so a kind that carries a parameter
    appends through the sibling below instead. */
void record_kind(bot_action &action, std::string text,
                 bot_tool_result_kind kind) {
    action.results.push_back(std::move(text));
    action.result_kinds.push_back(kind);
}

/** Records one outcome together with the scene, expression or tone token it was
    about, which the window localizes from. */
void record_param(bot_action &action, std::string text,
                  bot_tool_result_kind kind, std::string param) {
    action.results.push_back(std::move(text));
    action.result_params.push_back(std::move(param));
    action.result_kinds.push_back(kind);
}

/** The scenes of one path joined in walking order, the way the model reads them
    back. */
std::string path_names(const data::map &map_data,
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

/** `move_to_adjacent_scene`: the request resolves against the map the same way
    a peer's move does, and only a neighbour of the scene the bot stood in when
    it replied is accepted. */
void apply_move_call(bot_action &action, const data::map &map_data,
                     std::int32_t scene,
                     const engine::online::chat_tool_call &call_data) {
    const std::string requested =
        string_argument({.arguments = call_data.arguments, .key = "scene"});

    const std::optional<std::size_t> target =
        scene_index_folded(map_data, requested);

    if (!target.has_value()) {
        record_kind(action, "Unknown scene.",
                    bot_tool_result_kind::UnknownScene);

        return;
    }

    if (scene < 0 ||
        static_cast<std::size_t>(scene) >= map_data.scenes.size() ||
        !map_data.scene_is_adjacent(static_cast<std::size_t>(scene), *target)) {
        record_kind(action, "That scene is not adjacent to you.",
                    bot_tool_result_kind::NotAdjacent);

        return;
    }

    action.move = true;
    action.scene = static_cast<std::int32_t>(*target);

    record_param(action,
                 "You moved to " + map_data.scenes.at(*target).name + ".",
                 bot_tool_result_kind::Moved, map_data.scenes.at(*target).name);
}

/** `query_path_to_scene`: a scene the bot already stands in needs no trip, and
    a disconnected one reports the failure with the requested name. */
void apply_path_call(bot_action &action, const data::map &map_data,
                     std::int32_t scene,
                     const engine::online::chat_tool_call &call_data) {
    const std::string requested =
        string_argument({.arguments = call_data.arguments, .key = "scene"});

    const std::optional<std::size_t> target =
        scene_index_folded(map_data, requested);

    if (!target.has_value()) {
        record_kind(action, "Unknown scene.",
                    bot_tool_result_kind::UnknownScene);

        return;
    }

    if (std::cmp_equal(*target, scene)) {
        record_param(action,
                     "You are already in " + map_data.scenes.at(*target).name +
                         ".",
                     bot_tool_result_kind::AlreadyThere,
                     map_data.scenes.at(*target).name);

        return;
    }

    const std::vector<std::int32_t> path =
        bot_path_to_scene(map_data, scene, static_cast<std::int32_t>(*target));

    if (path.empty()) {
        record_param(
            action,
            "No path leads to " + map_data.scenes.at(*target).name + ".",
            bot_tool_result_kind::PathNone, map_data.scenes.at(*target).name);

        return;
    }

    const std::string names = path_names(map_data, path);

    record_param(action, "The path is: " + names + ".",
                 bot_tool_result_kind::PathFound, names);
}

/** `switch_expression`: the character's own expression list decides, so a name
    it never defined is rejected rather than silently ignored. */
void apply_expression_call(bot_action &action,
                           const std::vector<std::string> &expressions,
                           const engine::online::chat_tool_call &call_data) {
    const std::string requested = string_argument(
        {.arguments = call_data.arguments, .key = "expression"});

    const auto found = std::ranges::find(expressions, requested);

    if (found == expressions.end()) {
        record_kind(action, "Unknown expression.",
                    bot_tool_result_kind::UnknownExpression);

        return;
    }

    action.expression = true;

    action.expression_index =
        static_cast<std::uint32_t>(found - expressions.begin());

    record_param(action, "Your expression is now " + *found + ".",
                 bot_tool_result_kind::ExpressionSet, *found);
}

/** `set_delivery_tone`: an absent tone clears the sticky one, and an unknown
    token is refused while naming the tones the tool offers. */
void apply_tone_call(bot_action &action,
                     const engine::online::chat_tool_call &call_data) {
    const std::string requested =
        string_argument({.arguments = call_data.arguments, .key = "tone"});

    const tone_token_entry *entry = tone_token_find(requested);

    if (requested.empty()) {
        action.tone_set = true;
        action.tone = data::tts_tone::Default;

        record_param(action, "Tone cleared.", bot_tool_result_kind::ToneCleared,
                     "");

        return;
    }

    if (entry == nullptr) {
        record_kind(action,
                    "Unknown tone. Available tones: " + tone_token_list() + ".",
                    bot_tool_result_kind::UnknownTone);

        return;
    }

    action.tone_set = true;
    action.tone = entry->tone;

    record_param(action, "Tone set to " + requested + ".",
                 bot_tool_result_kind::ToneSet, requested);
}

/** `speak_preset`: the character's own preset list decides, so a name it never
    defined is rejected rather than silently answered with something else. Only
    one line can leave the mouth at a time, so the last call of a round wins and
    the earlier one is rewritten to say it was replaced, which keeps the model
    from reading back two utterances it never spoke. */
void apply_preset_call(bot_action &action,
                       const std::vector<std::string> &presets,
                       const engine::online::chat_tool_call &call_data) {
    const std::string requested =
        string_argument({.arguments = call_data.arguments, .key = "preset"});

    const auto found = std::ranges::find(presets, requested);

    if (found == presets.end()) {
        record_kind(action, "Unknown preset.",
                    bot_tool_result_kind::UnknownPreset);

        return;
    }

    for (std::size_t index = action.result_kinds.size(); index > 0; --index) {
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

/** `set_memo`: one note per bot that always replaces the previous one, so a
   call carrying nothing clears the note instead of quietly keeping what the
   model meant to throw away. The stored text is what the prompt quotes every
   round, so it is clipped at a code-point boundary within the room's ceiling.
 */
void apply_memo_call(bot_action &action,
                     const engine::online::chat_tool_call &call_data) {
    const std::string arguments =
        string_argument({.arguments = call_data.arguments, .key = "memo"});

    const std::string_view note = engine::core::trim_ascii(arguments);

    const std::string_view kept = bot_utf8_prefix(note, bot_memo_bytes);

    action.memo_set = true;
    action.memo = kept;

    if (kept.empty()) {
        record_param(action, "Memo cleared.", bot_tool_result_kind::MemoCleared,
                     "");

        return;
    }

    if (kept.size() < note.size()) {
        record_param(action,
                     "Memo saved. Your note was longer than the room allows, "
                     "so only its "
                     "beginning was kept.",
                     bot_tool_result_kind::MemoTruncated, "");

        return;
    }

    record_param(action, "Memo saved.", bot_tool_result_kind::MemoSet, "");
}

bot_action
bot_apply_tool_calls(const std::vector<engine::online::chat_tool_call> &calls,
                     const data::map &map_data, std::int32_t scene,
                     const bot_repertoire &repertoire) {
    bot_action action;

    for (const engine::online::chat_tool_call &call_data : calls) {
        if (call_data.name == "move_to_adjacent_scene") {
            apply_move_call(action, map_data, scene, call_data);
            continue;
        }

        if (call_data.name == "query_path_to_scene") {
            apply_path_call(action, map_data, scene, call_data);
            continue;
        }

        if (call_data.name == "switch_expression") {
            apply_expression_call(action, repertoire.expressions, call_data);
            continue;
        }

        if (call_data.name == "set_delivery_tone") {
            apply_tone_call(action, call_data);
            continue;
        }

        if (call_data.name == "speak_preset") {
            apply_preset_call(action, repertoire.presets, call_data);
            continue;
        }

        if (call_data.name == "set_memo") {
            apply_memo_call(action, call_data);
            continue;
        }

        if (call_data.name == "do_nothing") {
            action.noop = true;
            action.results.emplace_back("You do nothing.");
            action.result_kinds.push_back(bot_tool_result_kind::Nothing);
            continue;
        }

        record_param(action, "Unknown tool.", bot_tool_result_kind::UnknownTool,
                     call_data.name);
    }

    return action;
}

/** Removes the inline reasoning a thinking model sometimes publishes as its own
    answer: such a body is unreadable as speech and is the one text long enough
   to be cut mid-code-point by a fixed-length wire field. An id-bearing or
   lengthened marker is tolerated, because that is how a leaked block really
   arrives, and the match ignores ASCII case only. */
bot_content_cleaning bot_sanitize_content(std::string_view content) {
    const std::string folded = engine::core::ascii_lower(content);

    std::string kept;

    bool stripped = false;
    std::size_t cursor = 0;

    while (cursor < content.size()) {
        const std::size_t open = folded.find(thinking_open, cursor);

        if (open == std::string::npos) {
            /** No opener is left anywhere. A body that lost its opener still
                began with its reasoning, so everything through the last closer
               of the run goes and only what follows it can be the answer; a
               body with no closer at all is whole speech and must survive
               untouched. */
            const std::size_t stop = closer_run_end(
                folded, {.from = cursor, .until = std::string_view::npos});

            if (stop == std::string_view::npos) {
                kept += content.substr(cursor);
                break;
            }

            kept += content.substr(stop);
            stripped = true;

            break;
        }

        kept += content.substr(cursor, open - cursor);

        const std::size_t open_end = marker_end(folded, open);
        const std::size_t next = folded.find(thinking_open, open_end);

        /** Only a closer before the next opener can pair with this opener, and
           an opener whose pair never arrived means the reasoning ran to the end
           of the body, which is exactly the leak guarded here: that tail is
           what overruns a wire field, so it goes instead of reaching the room
           split. */
        const std::size_t stop =
            closer_run_end(folded, {.from = open_end, .until = next});

        if (stop == std::string_view::npos) {
            stripped = true;
            break;
        }

        stripped = true;

        if (next == std::string_view::npos) {
            kept += content.substr(stop);
            break;
        }

        cursor = stop;
    }

    bot_content_cleaning cleaning;
    cleaning.text = std::string(engine::core::trim_ascii(kept));
    cleaning.stripped = stripped;

    return cleaning;
}

bool bot_text_valid_utf8(std::string_view text) {
    return utf8_valid_end(text, text.size()) == text.size();
}

std::string_view bot_utf8_prefix(std::string_view text, std::size_t limit) {
    return text.substr(0, utf8_valid_end(text, limit));
}

std::string_view bot_spoken_text(std::string_view text) {
    /** The room's chat field is fixed-length and a wire copy clips bytes, so
       the cut happens here instead, at a boundary every client can render: an
        utterance that runs long loses only its tail. */
    return bot_utf8_prefix(text, chat_capacity - 1);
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

std::uint32_t bot_thinking_budget(std::string_view model) {
    return model == "qwen4-max" ? 0U : 32000U;
}

bool bot_media_needs_resolve(std::string_view path, std::string_view rel) {
    return path.empty() && !rel.empty();
}

bool bot_context_needs_compression(std::uint32_t prompt_tokens) {
    return prompt_tokens > bot_context_token_limit;
}

std::string bot_transcript_text(
    const std::vector<engine::online::chat_message> &transcript) {
    std::vector<std::string> lines;
    lines.reserve(transcript.size());

    for (const engine::online::chat_message &message : transcript) {
        if (message.role == "system") {
            lines.push_back("[system] " + message.content);
            continue;
        }

        if (message.role == "assistant") {
            if (message.tool_calls.empty()) {
                lines.push_back("You said: " + message.content);
                continue;
            }

            for (const engine::online::chat_tool_call &call :
                 message.tool_calls) {
                lines.push_back("You called " + call.name + "(" +
                                call.arguments + ")");
            }

            continue;
        }

        if (message.role == "tool") {
            lines.push_back("Tool result: " + message.content);
            continue;
        }

        lines.push_back(message.content);
    }

    std::string text;

    for (const std::string &line : lines) {
        if (!text.empty()) {
            text += '\n';
        }

        text += line;
    }

    return text;
}

std::vector<engine::online::chat_message> bot_compression_messages(
    const std::vector<engine::online::chat_message> &transcript) {
    engine::online::chat_message system;
    system.role = "system";

    system.content =
        "You summarize roleplay conversations. Write a compact third-person "
        "summary that keeps every fact another character would notice: who is "
        "where, what happened, what was said and by whom, in the order it "
        "happened. Keep the language the conversation used.";

    engine::online::chat_message request;
    request.role = "user";
    request.content = bot_transcript_text(transcript);

    std::vector<engine::online::chat_message> messages;
    messages.push_back(std::move(system));
    messages.push_back(std::move(request));

    return messages;
}
} // namespace manotete::game::net
