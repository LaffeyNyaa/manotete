#include "manotete/game/net/bot_brain.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/game/net/bot_brain_tone.h"
#include "manotete/game/net/protocol_core.h"

namespace manotete::game::net {
namespace {
/// The prompt occupancy at which a conversation must be summarized before it
/// is sent again: a prompt that reaches the provider's 200K-token window
/// fails the call instead of answering, so the room compresses at half that
/// window and never lets a conversation grow near the failure point.
constexpr std::uint32_t bot_context_token_limit = 100000;

/// `text` with every run of line breaks and tabs folded to one space and the
/// surrounding whitespace trimmed, so a multi-line description stays on the one
/// prompt line that names its item.
/// @param text Borrowed text supplied by the caller.
/// @return The folded single-line copy.
/// @throws std::bad_alloc when building the copy allocates.
std::string fold_single_line(std::string_view text) {
    std::string folded;
    folded.reserve(text.size());

    bool pending_space = false;

    for (const char ch : text) {
        if (ch == '\n' || ch == '\r' || ch == '\t') {
            pending_space = true;
            continue;
        }

        if (pending_space) {
            folded += ' ';
            pending_space = false;
        }

        folded += ch;
    }

    return std::string(engine::core::trim_ascii(folded));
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

/// The lowercased text an inline thinking marker starts with. A body is matched
/// in its ASCII-lowercased copy so the markers are found whatever case the
/// provider used, and folding only ever changes letters, so every offset the
/// search yields is also an offset into the original text. The prefix alone is
/// the match, so a longer tag name and an identifier carried by the closer are
/// tolerated the way a leaked block really arrives.
constexpr std::string_view thinking_open = "<think";

constexpr std::string_view thinking_close = "</think";

/// The byte just past the `>` that ends the marker at `start`, or npos when the
/// marker was cut off before it. The marker's own text holds no `>`, so the
/// first one at or after the start is exactly the one that closes it.
/// @param folded Borrowed UTF-8 text; must outlive the call.
/// @param start Starting position or index, inclusive.
/// @return Computed count or index.
std::size_t marker_end(std::string_view folded, std::size_t start) {
    const std::size_t end = folded.find('>', start);
    return end == std::string_view::npos ? std::string_view::npos : end + 1;
}

/// Where a closer scan runs: the first byte it may read and the byte one past
/// the last a closer may belong to.
struct closer_bounds {
    std::size_t from;
    std::size_t until;
};

/// The byte just past the last whole closer at or after `from` that precedes
/// `bounds.until`, or npos when the run holds none. A closer whose `>` never
/// arrived is
/// still reasoning, so the scan stops there, and a closer behind a later
/// opener belongs to that block instead of this run.
/// @param folded Borrowed UTF-8 text; must outlive the call.
/// @param bounds Borrowed closer_bounds supplied by the caller.
/// @return Computed count or index.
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

/// The byte offset just past the last whole, well-formed code point of `text`
/// within `limit` bytes.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @param limit Count or index used by limit.
/// @return Computed count or index.
std::size_t utf8_valid_end(std::string_view text, std::size_t limit) {
    const std::size_t bound = std::min(limit, text.size());

    std::size_t offset = 0;

    while (offset < bound) {
        const engine::core::utf8_codepoint step =
            engine::core::utf8_decode(text, offset);

        // A malformed, truncated, overlong or out-of-range sequence decodes as
        // the replacement character over one byte, while a genuine U+FFFD
        // arrives over three, so the consumed length is what tells them apart.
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
} // namespace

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

std::string bot_item_label(const item::definition &entry) {
    std::string label = "#";
    label += std::to_string(entry.id);
    label += ' ';
    label += entry.name;

    if (entry.description.empty()) {
        return label;
    }

    label += " - ";
    label += fold_single_line(entry.description);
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

    // The adjacent scenes, the expression and the tone ride here instead of
    // the tool or system prompts because those are the bytes the provider
    // caches, and because a rebuilt transcript must not forget what the bot
    // can still see, show and sound like.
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

    if (!situation.held_items.empty()) {
        prompt += "\nItems you hold: ";
        prompt += join_names(situation.held_items);
        prompt += '.';
    }

    if (!situation.floor_items.empty()) {
        prompt += "\nItems on the floor here: ";
        prompt += join_names(situation.floor_items);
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
    tools.reserve(11);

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

    // A preset is offered only to a character that owns preset lines, because
    // a preset is the character's own recorded speech and nothing the model
    // may invent: the room refuses any name the character never wrote.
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

    // The memo is offered always, even to a character with nothing else to do,
    // because what a bot decides to remember is the one thing the room cannot
    // reconstruct for it once its context was summarized.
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
        "search_item",
        "Search the scene you are in for an item lying on its floor and pick "
        "one up if you find it. The items on the floor here are listed in your "
        "current situation.",
        R"({"type":"object","properties":{}})"));

    tools.push_back(make_tool(
        "show_item",
        "Show one item you hold to everyone in the current scene. The items "
        "you hold are listed in your current situation with their numeric ids.",
        R"({"type":"object","properties":{"item":{"type":"integer","description":"The numeric id of the item, as shown after # in your item list"}},"required":["item"]})"));

    tools.push_back(make_tool(
        "give_item",
        "Give one item you hold to another character in the current scene. The "
        "items you hold and the characters present are listed in your current "
        "situation.",
        R"({"type":"object","properties":{"item":{"type":"integer","description":"The numeric id of the item, as shown after # in your item list"},"target":{"type":"string","description":"The character name of the person to give the item to"}},"required":["item","target"]})"));

    tools.push_back(make_tool(
        "drop_item",
        "Drop one item you hold on the floor of the current scene, where "
        "anyone there can pick it up.",
        R"({"type":"object","properties":{"item":{"type":"integer","description":"The numeric id of the item, as shown after # in your item list"}},"required":["item"]})"));

    tools.push_back(make_tool(
        "do_nothing",
        "Stay in the scene, keep the current expression and say nothing.",
        R"({"type":"object","properties":{}})"));

    return tools;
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

/// Removes the inline reasoning a thinking model sometimes publishes as its own
/// answer: such a body is unreadable as speech and is the one text long enough
/// to be cut mid-code-point by a fixed-length wire field. An id-bearing or
/// lengthened marker is tolerated, because that is how a leaked block really
/// arrives, and the match ignores ASCII case only.
/// @param content Inner content rectangle, excluding panel padding.
/// @throws std::bad_alloc when allocating state or buffers.
bot_content_cleaning bot_sanitize_content(std::string_view content) {
    const std::string folded = engine::core::ascii_lower(content);

    std::string kept;

    bool stripped = false;
    std::size_t cursor = 0;

    while (cursor < content.size()) {
        const std::size_t open = folded.find(thinking_open, cursor);

        if (open == std::string::npos) {
            // No opener is left anywhere. A body that lost its opener still
            // began with its reasoning, so everything through the last closer
            // of the run goes and only what follows it can be the answer; a
            // body with no closer at all is whole speech and must survive
            // untouched.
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

        // Only a closer before the next opener can pair with this opener, and
        // an opener whose pair never arrived means the reasoning ran to the end
        // of the body, which is exactly the leak guarded here: that tail is
        // what overruns a wire field, so it goes instead of reaching the room
        // split.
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
    // The room's chat field is fixed-length and a wire copy clips bytes, so
    // the cut happens here instead, at a boundary every client can render: an
    // utterance that runs long loses only its tail.
    return bot_utf8_prefix(text, chat_capacity - 1);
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
