#include "manotete/game/ui/play_history_measure.h"

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numeric>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"

namespace manotete::game::ui::detail {
namespace {
constexpr float history_utterance_gap = 10.0F;

/// Folds every field a history line's measured blocks depend on, so a line
/// rewritten in place is re-measured while its untouched neighbours are not.
/// @param entry Single element of the caller's collection, read only.
/// @return Computed count or index.
/// @throws std::bad_alloc when allocating state or buffers.
std::uint64_t history_source_hash(const play::history_line &entry) {
    std::uint64_t hash = engine::core::fnv1a(entry.text);

    hash = engine::core::fnv1a(entry.name.empty() ? "" : "named", hash);
    hash = engine::core::fnv1a(entry.voiced ? "voiced" : "plain", hash);

    hash = engine::core::fnv1a(entry.preset_voiced ? "preset" : "synthesized",
                               hash);

    hash = engine::core::fnv1a(entry.bot ? "bot" : "person", hash);

    hash = std::accumulate(entry.utterance_texts.begin(),
                           entry.utterance_texts.end(), hash,
                           [](std::uint64_t value, const std::string &piece) {
                               return engine::core::fnv1a(piece, value);
                           });

    if (!entry.utterances.empty()) {
        hash = engine::core::fnv1a_bytes(
            entry.utterances.data(),
            entry.utterances.size() * sizeof(std::uint32_t), {hash});
    }

    return hash;
}
} // namespace

history_layout_entry play_history_measure::measure_entry(
    const play::history_line &entry, frame &frame, const text_style &body_style,
    const text_style &small_style, float text_width,
    const history_notices &notices) {
    history_layout_entry measured;
    measured.id = entry.id;
    measured.source_hash = history_source_hash(entry);

    // A broadcast line has no speaker, so it takes only its text's height;
    // an empty name would leave a blank band above it.
    const float name_height = entry.name.empty() ? 0.0F : history_name_height;

    // A speakerless broadcast is drawn as one small secondary line rather than
    // a normal utterance, and it carries no voice or bot, so it never earns an
    // annotation either.
    const bool broadcast = entry.name.empty();

    const text_style &line_style = broadcast ? small_style : body_style;

    const bool per_utterance =
        entry.voiced &&
        entry.utterance_texts.size() == entry.utterances.size() &&
        !entry.utterance_texts.empty();

    if (per_utterance) {
        measured.blocks.reserve(entry.utterance_texts.size());

        std::ranges::transform(
            std::views::iota(std::size_t{0}, entry.utterance_texts.size()),
            std::back_inserter(measured.blocks), [&entry](std::size_t piece) {
                history_block block;

                block.text = entry.utterance_texts.at(piece);
                block.utterance = entry.utterances.at(piece);

                return block;
            });
    } else {
        history_block block;
        block.text = entry.text;
        measured.blocks.push_back(std::move(block));
    }

    // The annotation is now a small line under the body, not inline text, so
    // the leading space the localized strings carried to separate them from an
    // inline utterance is trimmed before they stand alone.
    if (entry.voiced) {
        if (!entry.preset_voiced) {
            measured.blocks.back().notice =
                std::string(engine::core::trim_ascii(
                    entry.bot ? notices.text_voice : notices.voice));
        }
    } else if (entry.bot) {
        measured.blocks.back().notice =
            std::string(engine::core::trim_ascii(notices.text));
    }

    float text_height = 0.0F;

    for (std::size_t piece_index = 0; piece_index < measured.blocks.size();
         ++piece_index) {
        history_block &block = measured.blocks.at(piece_index);

        block.text_height = frame.surfaces().text().measure_height(
            block.text, line_style, text_width);

        block.height = block.text_height;

        if (!block.notice.empty()) {
            const float notice_height = frame.surfaces().text().measure_height(
                block.notice, small_style, text_width);

            block.height += history_notice_gap + notice_height;
        }

        block.offset = text_height;
        text_height += block.height;

        if (piece_index + 1 < measured.blocks.size()) {
            text_height += history_utterance_gap;
        }
    }

    measured.entry_height = name_height + text_height + history_entry_gap;

    return measured;
}

void play_history_measure::refresh(const play::room &room, frame &frame,
                                   history_layout_view &layout,
                                   const text_style &body_style,
                                   const text_style &small_style,
                                   float text_width, std::string_view language,
                                   const history_notices &notices) {
    if (layout.width != text_width || layout.scale != frame.metrics().scale() ||
        std::string_view(layout.language) != language) {
        layout.entries.clear();
        layout.width = text_width;
        layout.scale = frame.metrics().scale();
        layout.language = std::string(language);
    }

    if (layout.revision == room.history_revision &&
        layout.entries.size() == room.history.size()) {
        return;
    }

    if (!layout.entries.empty() && !room.history.empty() &&
        layout.entries.front().id != room.history.front().id) {
        std::size_t kept = layout.entries.size();

        for (std::size_t index = 0; index < layout.entries.size(); ++index) {
            if (layout.entries.at(index).id == room.history.front().id) {
                kept = index;
                break;
            }
        }

        layout.entries.erase(layout.entries.begin(),
                             layout.entries.begin() +
                                 static_cast<std::ptrdiff_t>(kept));
    }

    if (layout.entries.size() > room.history.size()) {
        layout.entries.resize(room.history.size());
    }

    for (std::size_t index = 0; index < layout.entries.size(); ++index) {
        if (layout.entries.at(index).id != room.history.at(index).id ||
            layout.entries.at(index).source_hash !=
                history_source_hash(room.history.at(index))) {
            layout.entries.resize(index);
            break;
        }
    }

    for (std::size_t index = layout.entries.size(); index < room.history.size();
         ++index) {
        layout.entries.push_back(play_history_measure::measure_entry(
            room.history.at(index), frame, body_style, small_style, text_width,
            notices));
    }

    layout.revision = room.history_revision;
}
} // namespace manotete::game::ui::detail
