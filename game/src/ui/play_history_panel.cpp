#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numeric>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
constexpr float history_name_height = 28.0f;
constexpr int history_text_size = 20;
constexpr float history_text_line = 26.0f;
constexpr float history_entry_gap = 14.0f;
constexpr float history_utterance_gap = 10.0f;

constexpr int history_voice_button_size = 14;
constexpr float history_voice_button_height = 26.0f;
constexpr float history_voice_column_gap = 12.0f;

/** Restores the frame's interactivity when the scope exits, so a call that
    throws while a panel temporarily overrides the flag cannot leave every
    later frame non-interactive. */
struct interactivity_scope {
    engine::ui::frame_state &frame;
    bool restore;

    interactivity_scope(engine::ui::frame_state &target, bool value)
        : frame(target), restore(target.interactive) {
        frame.interactive = value;
    }

    ~interactivity_scope() { frame.interactive = restore; }

    interactivity_scope(const interactivity_scope &) = delete;
    interactivity_scope &operator=(const interactivity_scope &) = delete;
};

/** Folds every field a history line's measured blocks depend on, so a line
    rewritten in place is re-measured while its untouched neighbours are not. */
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

/** Defined in `play_panels.cpp` beside the other panel bodies. */
float draw_empty(frame_state &frame, const rect &body, std::string_view text,
                 float opacity);

/** The localized AI annotations appended to a measured history line, bundled
    so the three views can never be handed over in the wrong order. */
struct history_notices {
    std::string_view text;
    std::string_view voice;
    std::string_view text_voice;
};

/** The measured list survives between frames: the room's history revision says
    whether any line changed, its source hash decides which one, and a language,
    width or scale change re-measures the whole list because it moves the wrap
    and the localized annotations. */
void refresh_history_layout(const play::room &room, frame_state &frame,
                            history_layout_view &layout,
                            const text_style &body_style, float text_width,
                            std::string_view language,
                            const history_notices &notices) {
    const std::string_view text_notice = notices.text;
    const std::string_view voice_notice = notices.voice;
    const std::string_view text_voice_notice = notices.text_voice;

    if (layout.width != text_width || layout.scale != frame.scale ||
        std::string_view(layout.language) != language) {
        layout.entries.clear();
        layout.width = text_width;
        layout.scale = frame.scale;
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
            if (layout.entries[index].id == room.history.front().id) {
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
        if (layout.entries[index].id != room.history[index].id ||
            layout.entries[index].source_hash !=
                history_source_hash(room.history[index])) {
            layout.entries.resize(index);
            break;
        }
    }

    for (std::size_t index = layout.entries.size(); index < room.history.size();
         ++index) {
        const play::history_line &entry = room.history[index];

        history_layout_entry measured;
        measured.id = entry.id;
        measured.source_hash = history_source_hash(entry);

        /** A broadcast line has no speaker, so it takes only its text's height;
            an empty name would leave a blank band above it. */
        const float name_height =
            entry.name.empty() ? 0.0f : history_name_height;

        const bool per_utterance =
            entry.voiced &&
            entry.utterance_texts.size() == entry.utterances.size() &&
            !entry.utterance_texts.empty();

        if (per_utterance) {
            measured.blocks.reserve(entry.utterance_texts.size());

            std::ranges::transform(
                std::views::iota(std::size_t{0}, entry.utterance_texts.size()),
                std::back_inserter(measured.blocks),
                [&entry](std::size_t piece) {
                    history_block block;

                    block.text = entry.utterance_texts[piece];
                    block.utterance = entry.utterances[piece];

                    return block;
                });
        } else {
            history_block block;

            block.text = entry.text;

            measured.blocks.push_back(std::move(block));
        }

        if (entry.voiced) {
            if (!entry.preset_voiced) {
                measured.blocks.back().text.append(entry.bot ? text_voice_notice
                                                             : voice_notice);
            }
        } else if (entry.bot) {
            measured.blocks.back().text.append(text_notice);
        }

        float text_height = 0.0f;

        for (std::size_t piece_index = 0; piece_index < measured.blocks.size();
             ++piece_index) {
            history_block &block = measured.blocks[piece_index];

            block.height =
                frame.text->measure_height(block.text, body_style, text_width);

            block.offset = text_height;
            text_height += block.height;

            if (piece_index + 1 < measured.blocks.size()) {
                text_height += history_utterance_gap;
            }
        }

        measured.entry_height = name_height + text_height + history_entry_gap;

        layout.entries.push_back(std::move(measured));
    }

    layout.revision = room.history_revision;
}

void draw_history(core::state &game, frame_state &frame, play_state &state,
                  float opacity) {
    const play::room &room = *core::active_play_room(game);
    const rect body = overlay_body(frame);
    play::driver *driver = core::active_play_driver(game);

    if (state.history_voice_utterance != 0 &&
        (driver == nullptr || !state.history_open ||
         !driver->history_voice_playing())) {
        if (driver != nullptr) {
            driver->stop_history_voice();
        }

        state.history_voice_utterance = 0;
    }

    if (room.history.empty()) {
        draw_empty(frame, body,
                   engine::i18n::tr(engine::i18n::key::playNoHistory), opacity);

        return;
    }

    text_style body_style = engine::ui::make_text_style(
        history_text_size, engine::ui::theme::body_text.scaled_alpha(opacity),
        text_align::Left, history_text_line);

    body_style.wrap = true;

    text_style distant_style = body_style;
    distant_style.tint = engine::ui::theme::secondary.scaled_alpha(opacity);

    const std::string_view text_notice =
        engine::i18n::tr(engine::i18n::key::playHistoryAiTextNotice);

    const std::string_view voice_notice =
        engine::i18n::tr(engine::i18n::key::playHistoryAiVoiceNotice);

    const std::string_view text_voice_notice =
        engine::i18n::tr(engine::i18n::key::playHistoryAiTextVoiceNotice);

    const std::string_view play_label =
        engine::i18n::tr(engine::i18n::key::playHistoryPlay);

    const std::string_view stop_label =
        engine::i18n::tr(engine::i18n::key::playHistoryStop);

    const float play_width =
        button_width(frame, play_label, {.size = history_voice_button_size});

    const float stop_width =
        button_width(frame, stop_label, {.size = history_voice_button_size});

    const float column_width = std::max(play_width, stop_width);

    const float text_width =
        std::max(1.0f, body.w - engine::ui::widget_detail::scroll_gutter -
                           column_width - history_voice_column_gap);

    /** The measured list survives between frames: the room's history revision
        says whether any line changed, its source hash decides which one, and a
        language, width or scale change re-measures the whole list because it
        moves the wrap and the localized annotations. */
    history_layout_view &layout = state.history_layout;

    const std::string_view language = engine::i18n::language();

    refresh_history_layout(room, frame, layout, body_style, text_width,
                           language,
                           {.text = text_notice,
                            .voice = voice_notice,
                            .text_voice = text_voice_notice});

    const float content_height =
        std::accumulate(layout.entries.begin(), layout.entries.end(), 0.0f,
                        [](float total, const history_layout_entry &measured) {
                            return total + measured.entry_height;
                        });

    const auto voice_button = [&](widget_id id, const rect &box,
                                  std::string_view label, bool enabled) {
        engine::ui::button_style style;

        style.font_size = history_voice_button_size;
        style.disabled = !enabled;
        style.alpha = opacity;

        interactivity_scope scope(frame, frame.interactive &&
                                             body.contains(frame.mouse));

        return engine::ui::button(frame, id, box, label, style);
    };

    const widget_id scroll_id = widget_key("play-history-scroll");

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, body, content_height);

    float y = body.y - offset;

    for (std::size_t index = 0; index < room.history.size(); ++index) {
        const play::history_line &entry = room.history[index];

        const history_layout_entry &measured = layout.entries[index];
        const float entry_height = measured.entry_height;

        const float name_height =
            entry.name.empty() ? 0.0f : history_name_height;

        const std::vector<history_block> &record = measured.blocks;

        if (y + entry_height >= body.y && y <= body.bottom()) {
            const engine::ui::color name_tint =
                entry.distant
                    ? engine::ui::theme::secondary.scaled_alpha(opacity)

                    : engine::ui::color{.r = entry.color[0],
                                        .g = entry.color[1],
                                        .b = entry.color[2],
                                        .a = 255}

                          .scaled_alpha(opacity);

            text_style name_style = engine::ui::make_text_style(
                22, name_tint, text_align::Left, history_name_height);

            name_style.face = engine::ui::font_face::Title;
            name_style.ellipsis = true;

            frame.text->draw(*frame.draw, entry.name,
                             {.x = body.x,
                              .y = y,
                              .w = text_width,
                              .h = history_name_height},
                             name_style);

            const float record_top = y + name_height;

            for (const history_block &block : record) {
                const float piece_y = record_top + block.offset;

                frame.text->draw(*frame.draw, block.text,
                                 {.x = body.x,
                                  .y = piece_y,
                                  .w = text_width,
                                  .h = block.height},
                                 entry.distant ? distant_style : body_style);

                if (block.utterance != 0 && driver != nullptr) {
                    const bool playing =
                        state.history_voice_utterance == block.utterance;

                    const bool enabled =
                        driver->history_voice_available(block.utterance);

                    const std::string_view label =
                        playing ? stop_label : play_label;

                    const float label_width = button_width(
                        frame, label, {.size = history_voice_button_size});

                    const float x = body.x + text_width +
                                    history_voice_column_gap +
                                    (column_width - label_width);

                    const float button_height =
                        std::min(history_voice_button_height, block.height);

                    const rect box{
                        .x = x,
                        .y = piece_y +
                             std::max(0.0f,
                                      (block.height - button_height) * 0.5f),
                        .w = label_width,
                        .h = button_height};

                    const widget_id id =
                        widget_key("play-history-voice", block.utterance);

                    if (voice_button(id, box, label, enabled)) {
                        if (playing) {
                            driver->stop_history_voice();
                            state.history_voice_utterance = 0;
                        } else if (enabled) {
                            driver->play_history_voice(block.utterance);
                            state.history_voice_utterance = block.utterance;
                        }
                    }
                }
            }

            /** A restored line carries the voiced flag but no utterance ids,
                so its control stays visible and disabled instead of claiming
                the voice is still here. */
            if (entry.voiced && driver != nullptr && record.size() == 1 &&
                record.front().utterance == 0) {
                const float record_height = entry_height - history_entry_gap;

                const float button_height =
                    std::min(history_voice_button_height, record_height);

                const float x = body.x + text_width + history_voice_column_gap +
                                (column_width - play_width);

                const rect box{
                    .x = x,
                    .y = y +
                         std::max(0.0f, (record_height - button_height) * 0.5f),
                    .w = play_width,
                    .h = button_height};

                voice_button(
                    widget_key("play-history-voice-unavailable", entry.id), box,
                    play_label, false);
            }
        }

        y += entry_height;
    }

    engine::ui::scroll_area_end(
        frame, scroll_id, body,
        {.content_height = content_height, .offset = offset}, opacity);
}
} // namespace manotete::game::ui
