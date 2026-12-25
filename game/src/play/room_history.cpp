#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/core/utf8.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_history_internal.h"

namespace manotete::game::play {
namespace {
struct room_history_io {
    static bool append_merged_line(history_line &line, std::string_view text);
    static void bump_history_revision(room &target);
    static void push_history_entry(room &target, history_line entry);
};
} // namespace

namespace {
/// Memory-only cap on the local history panel: it trims only the oldest
/// lines and is never synced whole, so it may run wider than what the server
/// retains; `history_restore_limit` governs the networked restore count.
constexpr std::size_t history_limit = 500;

/// How much utterance text one room entry may hold. A wire field carries less,
/// so the bound only ever bites text that arrives from a recording or a script
/// document, where nothing on the wire sized it.
constexpr std::size_t room_text_limit = 8 * net::chat_capacity;

/// How many code points one line of that text may hold. Both the dialog box and
/// a history row measure their text wrapped, so an over-long line is broken
/// rather than dropped: the whole utterance stays readable either way.
constexpr std::size_t room_line_limit = 96;

constexpr std::uint32_t line_feed = 0x0AU;
constexpr std::uint32_t horizontal_tab = 0x09U;
constexpr std::uint32_t carriage_return = 0x0DU;
constexpr std::uint32_t replacement_code = 0xFFFDU;

/// The UTF-8 encoding of U+FFFD, emitted in place of a byte that was not valid
/// UTF-8 so the room never holds a split sequence to draw.
constexpr std::string_view replacement_text = "\xEF\xBF\xBD";

/// Whether a code point draws nothing or reorders what follows it: the C0 and
/// C1 controls apart from the line feed and the tab, and the zero-width and
/// bidi formats a leaked log or a crafted clip carries. A recorded utterance
/// with these inside reaches the layout, the locale templates and the recording
/// all at once, so they are dropped where the text enters the room instead of
/// at each site.
/// @param code Exit code reported to the supervisor.
/// @return True when the operation succeeded; false on refusal or failure.
bool invisible_code(std::uint32_t code) {
    if (code < 0x20U || (code >= 0x7FU && code <= 0x9FU)) {
        return true;
    }

    return (code >= 0x200BU && code <= 0x200FU) ||
           (code >= 0x202AU && code <= 0x202EU) ||
           (code >= 0x2060U && code <= 0x2064U) || code == 0xFEFFU;
}

/// Whether a code point separates lines without being a line feed, so it is
/// folded into one instead of dropping.
/// @param code Exit code reported to the supervisor.
/// @return True when the operation succeeded; false on refusal or failure.
bool break_code(std::uint32_t code) {
    return code == carriage_return || code == 0x2028U || code == 0x2029U;
}

/// A room seeds itself from the clock only when no caller carried a revision
/// over, so two unrelated rooms never hand out the same revision.
/// @param target Destination selected by the current layout or request.
void room_history_io::bump_history_revision(room &target) {
    if (target.next_history_revision == 0) {
        target.next_history_revision = static_cast<std::uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
    }

    target.history_revision = target.next_history_revision++;
}

/// Appends `text` as a continuation line when the merged body still fits one
/// wire field; false leaves the caller to start a new entry.
/// @param line Zero-based line index.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @return True when the operation succeeded; false on refusal or failure.
bool room_history_io::append_merged_line(history_line &line,
                                         std::string_view text) {
    if (line.text.size() + text.size() + 1 >= net::chat_capacity) {
        return false;
    }

    line.text += '\n';
    line.text.append(text);
    return true;
}

void room_history_io::push_history_entry(room &target, history_line entry) {
    if (target.history.size() >= history_limit) {
        target.history.erase(target.history.begin());
    }

    target.history.push_back(std::move(entry));

    room_history_io::bump_history_revision(target);
}
} // namespace

std::string sanitize_room_text(std::string_view text) {
    std::string out;

    out.reserve(text.size() < room_text_limit ? text.size() : room_text_limit);

    std::size_t offset = 0;
    std::size_t line = 0;

    while (offset < text.size() && out.size() < room_text_limit) {
        const engine::core::utf8_codepoint unit =
            engine::core::utf8_decode(text, offset);

        offset += unit.length;

        const auto code = static_cast<std::uint32_t>(unit.code);

        if (code == line_feed || break_code(code)) {
            // Every break shape folds into a single line feed: a run of them
            // would stack empty rows in the history and blank pages in the
            // dialog box, and one at either end only pads what the row already
            // shows.
            if (!out.empty() && out.back() != '\n') {
                out.push_back('\n');
                line = 0;
            }

            continue;
        }

        // A tab still separates what it joins, so it survives as a space
        // instead of gluing two words together.
        if (code == horizontal_tab) {
            out.push_back(' ');
            ++line;
            continue;
        }

        if (invisible_code(code)) {
            continue;
        }

        if (out.size() + unit.length > room_text_limit) {
            break;
        }

        if (line >= room_line_limit) {
            out.push_back('\n');
            line = 0;
        }

        if (code == replacement_code && unit.length == 1U) {
            out.append(replacement_text);
        } else {
            out.append(text.substr(offset - unit.length, unit.length));
        }

        ++line;
    }

    // The reveal counts a line feed as more characters to type out, so padding
    // left at the end is dropped instead of animated.
    while (!out.empty() && out.back() == '\n') {
        out.pop_back();
    }

    return out;
}

std::array<std::uint8_t, 3> player_color_of(const player &target) {
    if (!target.character.loaded ||
        target.character.id != net::wire_text(target.info.character_id)) {
        return {
            target.info.color.at(0),
            target.info.color.at(1),
            target.info.color.at(2),
        };
    }

    return target.character.color;
}

std::string player_name_of(const player &target) {
    if (!target.character.loaded ||
        target.character.id != net::wire_text(target.info.character_id)) {
        return sanitize_room_text(net::wire_text(target.info.character_name));
    }

    return sanitize_room_text(target.character.name);
}

void room::append_history(room &target, const player &speaker,
                          std::string_view text, bool distant,
                          std::uint32_t utterance, bool preset_voiced) {
    if (text.empty()) {
        return;
    }

    const bool voiced = utterance != 0;

    if (!target.history.empty()) {
        history_line &last = target.history.back();

        if (last.speaker == speaker.info.id && last.distant == distant &&
            last.voiced == voiced && last.preset_voiced == preset_voiced &&
            room_history_io::append_merged_line(last, text)) {
            if (voiced) {
                last.utterances.push_back(utterance);
                last.utterance_texts.emplace_back(text);
            }

            room_history_io::bump_history_revision(target);
            return;
        }
    }

    history_line entry;
    entry.id = target.history_next_id++;
    entry.speaker = speaker.info.id;
    entry.name = player_name_of(speaker);
    entry.color = player_color_of(speaker);
    entry.text = std::string(text);
    entry.bot = speaker.info.bot != 0;
    entry.voiced = voiced;
    entry.preset_voiced = preset_voiced;
    entry.distant = distant;

    if (voiced) {
        entry.utterances.push_back(utterance);
        entry.utterance_texts.emplace_back(text);
    }

    // The shared push, so a live utterance is trimmed by the same limit as a
    // restored one instead of growing the panel without bound.
    room_history_io::push_history_entry(target, std::move(entry));
}

void room::handle_broadcast(room &target, std::string_view text) {
    room::push_system_line(target, text);
}

void room::push_system_line(room &target, std::string_view text) {
    std::string utterance = sanitize_room_text(text);

    if (utterance.empty()) {
        return;
    }

    // A line with no speaker shows bare text in every scene without an
    // audibility check, and the standing group stays as the last utterance
    // left it.
    target.dialog_speaker_name.clear();

    target.dialog_color = {};
    target.dialog_text = utterance;
    ++target.dialog_generation;
    target.dialog_active = true;
    target.dialog_voice = false;
    target.dialog_bot = false;
    target.dialog_preset_voiced = false;

    // Each system line keeps its own history entry: a merge would pretend a
    // speaker repeated itself.
    history_line entry;

    entry.id = target.history_next_id++;
    entry.text = std::move(utterance);
    room_history_io::push_history_entry(target, std::move(entry));
}

void room::apply_script_line(room &target, const script_line &line) {
    const std::string utterance = sanitize_room_text(line.text);
    const std::string speaker = sanitize_room_text(line.name);

    target.script.line = line;
    target.script.total_lines = line.total_lines;
    ++target.script.line_generation;

    // A script line carries its own speaker identity, so it shows in the
    // dialog of every scene without an audibility check and never becomes a
    // standing group: the cast the room draws is the script's own.
    target.dialog_speaker_name = speaker;

    target.dialog_color = line.color;
    target.dialog_text = utterance;
    ++target.dialog_generation;
    target.dialog_active = true;
    target.dialog_voice = line.utterance != 0;
    target.dialog_bot = false;
    target.dialog_preset_voiced = line.preset_voiced;

    history_line entry;

    entry.id = target.history_next_id++;
    entry.name = speaker;
    entry.color = line.color;
    entry.text = utterance;
    entry.voiced = line.voiced;

    entry.preset_voiced = line.preset_voiced;

    if (line.utterance != 0) {
        entry.utterances.push_back(line.utterance);
        entry.utterance_texts.push_back(utterance);
    }

    room_history_io::push_history_entry(target, std::move(entry));
}

void room::restore_history(room &target, const net::message_history_line *lines,
                           std::size_t count) {
    bool changed = false;
    bool pushed = false;

    for (const net::message_history_line &line :
         std::span<const net::message_history_line>{lines, count}) {
        const std::string text = sanitize_room_text(net::wire_text(line.text));

        if (text.empty()) {
            continue;
        }

        const std::string name = sanitize_room_text(net::wire_text(line.name));

        const bool voiced = line.voiced != 0;
        const bool preset_voiced = line.preset_voiced != 0;

        if (!target.history.empty()) {
            history_line &last = target.history.back();

            if (last.name == name && last.bot == (line.bot != 0) &&
                last.voiced == voiced && last.preset_voiced == preset_voiced &&
                last.utterances.empty() &&
                room_history_io::append_merged_line(last, text)) {
                changed = true;
                continue;
            }
        }

        history_line entry;
        entry.id = target.history_next_id++;
        entry.name = name;
        entry.color = {line.color.at(0), line.color.at(1), line.color.at(2)};
        entry.text = text;
        entry.bot = line.bot != 0;
        entry.voiced = voiced;
        entry.preset_voiced = preset_voiced;

        room_history_io::push_history_entry(target, std::move(entry));
        changed = true;
        pushed = true;
    }

    if (changed && !pushed) {
        room_history_io::bump_history_revision(target);
    }
}
} // namespace manotete::game::play
