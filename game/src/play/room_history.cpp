#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/game/net/protocol.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_history_internal.h"

namespace manotete::game::play {
namespace {
/** Memory-only cap on the local history panel: it trims only the oldest
    lines and is never synced whole, so it may run wider than what the server
    retains; `history_restore_limit` governs the networked restore count. */
constexpr std::size_t history_limit = 500;

/** A room seeds itself from the clock only when no caller carried a revision
    over, so two unrelated rooms never hand out the same revision. */
void bump_history_revision(room &target) {
    if (target.next_history_revision == 0) {
        target.next_history_revision = static_cast<std::uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
    }

    target.history_revision = target.next_history_revision++;
}

void push_history_entry(room &target, history_line entry) {
    if (target.history.size() >= history_limit) {
        target.history.erase(target.history.begin());
    }

    target.history.push_back(std::move(entry));

    bump_history_revision(target);
}
} // namespace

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
        return std::string(net::wire_text(target.info.character_name));
    }

    return target.character.name;
}

void append_history(room &target, const player &speaker, std::string_view text,
                    bool distant, std::uint32_t utterance, bool preset_voiced) {
    if (text.empty()) {
        return;
    }

    const bool voiced = utterance != 0;

    if (!target.history.empty()) {
        history_line &last = target.history.back();

        if (last.speaker == speaker.info.id && last.distant == distant &&
            last.voiced == voiced && last.preset_voiced == preset_voiced &&
            last.text.size() + text.size() + 1 < net::chat_capacity) {
            last.text += '\n';
            last.text.append(text);

            if (voiced) {
                last.utterances.push_back(utterance);
                last.utterance_texts.emplace_back(text);
            }

            bump_history_revision(target);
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

    target.history.push_back(std::move(entry));

    bump_history_revision(target);
}

void handle_broadcast(room &target, std::string_view text) {
    if (text.empty()) {
        return;
    }

    /** A broadcast has no speaker, so the dialog shows bare text in every
        scene without an audibility check, and the standing group stays as the
        last utterance left it. */
    target.dialog_speaker_name.clear();

    target.dialog_color = {};
    target.dialog_text = std::string(text);
    ++target.dialog_generation;
    target.dialog_active = true;
    target.dialog_voice = false;
    target.dialog_bot = false;
    target.dialog_preset_voiced = false;

    /** Each broadcast keeps its own history line: a merge would pretend a
        speaker repeated itself. */
    history_line entry;

    entry.id = target.history_next_id++;
    entry.text = std::string(text);
    push_history_entry(target, std::move(entry));
}

void apply_script_line(room &target, const script_line &line) {
    target.script.line = line;
    target.script.total_lines = line.total_lines;
    ++target.script.line_generation;

    /** A script line carries its own speaker identity, so it shows in the
        dialog of every scene without an audibility check and never becomes a
        standing group: the cast the room draws is the script's own. */
    target.dialog_speaker_name = line.name;

    target.dialog_color = line.color;
    target.dialog_text = line.text;
    ++target.dialog_generation;
    target.dialog_active = true;
    target.dialog_voice = line.utterance != 0;
    target.dialog_bot = false;
    target.dialog_preset_voiced = line.preset_voiced;

    history_line entry;

    entry.id = target.history_next_id++;
    entry.name = line.name;
    entry.color = line.color;
    entry.text = line.text;
    entry.voiced = line.voiced;

    entry.preset_voiced = line.preset_voiced;

    if (line.utterance != 0) {
        entry.utterances.push_back(line.utterance);
        entry.utterance_texts.push_back(line.text);
    }

    push_history_entry(target, std::move(entry));
}

void restore_history(room &target, const net::message_history_line *lines,
                     std::size_t count) {
    bool changed = false;

    for (const net::message_history_line &line :
         std::span<const net::message_history_line>{lines, count}) {
        const std::string text{net::wire_text(line.text)};

        if (text.empty()) {
            continue;
        }

        const std::string name{net::wire_text(line.name)};
        const bool voiced = line.voiced != 0;
        const bool preset_voiced = line.preset_voiced != 0;

        if (!target.history.empty()) {
            history_line &last = target.history.back();

            if (last.name == name && last.bot == (line.bot != 0) &&
                last.voiced == voiced && last.preset_voiced == preset_voiced &&
                last.utterances.empty() &&
                last.text.size() + text.size() + 1 < net::chat_capacity) {
                last.text += '\n';
                last.text.append(text);
                changed = true;
                continue;
            }
        }

        if (target.history.size() >= history_limit) {
            target.history.erase(target.history.begin());
        }

        history_line entry;
        entry.id = target.history_next_id++;
        entry.name = name;
        entry.color = {line.color.at(0), line.color.at(1), line.color.at(2)};
        entry.text = text;
        entry.bot = line.bot != 0;
        entry.voiced = voiced;
        entry.preset_voiced = preset_voiced;
        target.history.push_back(std::move(entry));
        changed = true;
    }

    if (changed) {
        bump_history_revision(target);
    }
}
} // namespace manotete::game::play
