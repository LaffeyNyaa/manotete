#include "manotete/game/net/bot_brain.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace manotete::game::net {
namespace {
using nlohmann::json;

/** The scene index whose folded display name matches `name`, or SIZE_MAX; an
    empty name never resolves, so a missing argument reads as unknown. */
std::size_t scene_index_folded(const data::map &map_data,
                               std::string_view name) {
    const std::string folded = data::name_folded(name);

    if (folded.empty()) {
        return SIZE_MAX;
    }

    for (std::size_t index = 0; index < map_data.scenes.size(); ++index) {
        if (data::name_folded(map_data.scenes.at(index).name) == folded) {
            return index;
        }
    }

    return SIZE_MAX;
}

/** The string value of one JSON object member, or empty when the arguments
    are not an object holding a string there. */
std::string string_argument(const std::string &arguments,
                            std::string_view key) {
    const json parsed = json::parse(arguments, nullptr, false);

    if (parsed.is_discarded() || !parsed.is_object()) {
        return {};
    }

    const auto member = parsed.find(key);

    if (member == parsed.end() || !member->is_string()) {
        return {};
    }

    return member->get<std::string>();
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

std::string
bot_situational_prompt(std::string_view scene_name,
                       const std::vector<std::string> &present_names,
                       bool nearby_listeners) {
    std::string prompt = "Current scene: ";
    prompt += scene_name;
    prompt += ". ";

    if (!present_names.empty()) {
        prompt += "Present here: ";
        prompt += join_names(present_names);
        prompt += '.';
    } else if (nearby_listeners) {
        prompt += "Nobody is in this scene, but people nearby can hear you.";
    } else {
        prompt += "You are alone.";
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
bot_tools(const std::vector<std::string> &adjacent_scenes,
          const std::vector<std::string> &expressions, bool tone_available) {
    std::vector<engine::online::chat_tool> tools;
    tools.reserve(5);

    if (!adjacent_scenes.empty()) {
        tools.push_back(make_tool(
            "move_to_adjacent_scene",
            "Walk from the scene you are in to one of the scenes adjacent to "
            "it.\n\nAdjacent scenes: " +
                join_names(adjacent_scenes),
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

    tools.push_back(make_tool(
        "do_nothing",
        "Stay in the scene, keep the current expression and say nothing.",
        R"({"type":"object","properties":{}})"));

    return tools;
}

std::string bot_tool_argument(std::string_view arguments,
                              std::string_view name) {
    return string_argument(std::string(arguments), name);
}

data::tts_tone bot_tone_from_token(std::string_view token) {
    const tone_token_entry *entry = tone_token_find(token);
    return entry != nullptr ? entry->tone : data::tts_tone::Default;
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
    const std::string requested = string_argument(call_data.arguments, "scene");

    const std::size_t target = scene_index_folded(map_data, requested);

    if (target == SIZE_MAX) {
        record_kind(action, "Unknown scene.",
                    bot_tool_result_kind::UnknownScene);

        return;
    }

    if (scene < 0 ||
        static_cast<std::size_t>(scene) >= map_data.scenes.size() ||
        !map_data.scene_is_adjacent(static_cast<std::size_t>(scene), target)) {
        record_kind(action, "That scene is not adjacent to you.",
                    bot_tool_result_kind::NotAdjacent);

        return;
    }

    action.move = true;
    action.scene = static_cast<std::int32_t>(target);

    record_param(action,
                 "You moved to " + map_data.scenes.at(target).name + ".",
                 bot_tool_result_kind::Moved, map_data.scenes.at(target).name);
}

/** `query_path_to_scene`: a scene the bot already stands in needs no trip, and
    a disconnected one reports the failure with the requested name. */
void apply_path_call(bot_action &action, const data::map &map_data,
                     std::int32_t scene,
                     const engine::online::chat_tool_call &call_data) {
    const std::string requested = string_argument(call_data.arguments, "scene");

    const std::size_t target = scene_index_folded(map_data, requested);

    if (target == SIZE_MAX) {
        record_kind(action, "Unknown scene.",
                    bot_tool_result_kind::UnknownScene);

        return;
    }

    if (std::cmp_equal(target, scene)) {
        record_param(action,
                     "You are already in " + map_data.scenes.at(target).name +
                         ".",
                     bot_tool_result_kind::AlreadyThere,
                     map_data.scenes.at(target).name);

        return;
    }

    const std::vector<std::int32_t> path =
        bot_path_to_scene(map_data, scene, static_cast<std::int32_t>(target));

    if (path.empty()) {
        record_param(
            action, "No path leads to " + map_data.scenes.at(target).name + ".",
            bot_tool_result_kind::PathNone, map_data.scenes.at(target).name);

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
    const std::string requested =
        string_argument(call_data.arguments, "expression");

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
    const std::string requested = string_argument(call_data.arguments, "tone");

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

bot_action
bot_apply_tool_calls(const std::vector<engine::online::chat_tool_call> &calls,
                     const data::map &map_data, std::int32_t scene,
                     const std::vector<std::string> &expressions) {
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
            apply_expression_call(action, expressions, call_data);
            continue;
        }

        if (call_data.name == "set_delivery_tone") {
            apply_tone_call(action, call_data);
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
    return model == "qwen4-max" ? 0u : 200000u;
}

bool bot_context_needs_compression(const engine::online::chat_usage &usage) {
    return usage.total_tokens > 200000;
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
