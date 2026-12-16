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
#include "manotete/engine/core/utf8.h"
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
#include "manotete/game/ui/interactivity_scope.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
constexpr float history_name_height = 28.0F;
constexpr int history_text_size = 20;
constexpr float history_text_line = 26.0F;
constexpr float history_entry_gap = 14.0F;
constexpr float history_utterance_gap = 10.0F;

/** The AI annotation and a speakerless broadcast are one small secondary line,
    kept identical so both read as the same aside rather than two styles. */
constexpr int history_small_size = 14;

constexpr float history_small_line = 18.0F;
constexpr float history_notice_gap = 3.0F;

constexpr int history_voice_button_size = 14;
constexpr float history_voice_button_height = 26.0F;
constexpr float history_voice_column_gap = 12.0F;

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

/** The localized AI annotations a measured history line draws as its own small
    line, bundled so the three views can never be handed over in the wrong
   order. */
struct history_notices {
    std::string_view text;
    std::string_view voice;
    std::string_view text_voice;
};

namespace {
/** Measures one history row: its blocks, annotation and wrapped heights. */
history_layout_entry measure_history_entry(const play::history_line &entry,
                                           frame_state &frame,
                                           const text_style &body_style,
                                           const text_style &small_style,
                                           float text_width,
                                           const history_notices &notices) {
    history_layout_entry measured;
    measured.id = entry.id;
    measured.source_hash = history_source_hash(entry);

    /** A broadcast line has no speaker, so it takes only its text's height;
        an empty name would leave a blank band above it. */
    const float name_height = entry.name.empty() ? 0.0F : history_name_height;

    /** A speakerless broadcast is drawn as one small secondary line rather than
        a normal utterance, and it carries no voice or bot, so it never earns an
        annotation either. */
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

    /** The annotation is now a small line under the body, not inline text, so
        the leading space the localized strings carried to separate them from an
        inline utterance is trimmed before they stand alone. */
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

        block.text_height =
            frame.text->measure_height(block.text, line_style, text_width);

        block.height = block.text_height;

        if (!block.notice.empty()) {
            const float notice_height = frame.text->measure_height(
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
} // namespace

/** The measured list survives between frames: the room's history revision says
    whether any line changed, its source hash decides which one, and a language,
    width or scale change re-measures the whole list because it moves the wrap
    and the localized annotations. */
void refresh_history_layout(const play::room &room, frame_state &frame,
                            history_layout_view &layout,
                            const text_style &body_style,
                            const text_style &small_style, float text_width,
                            std::string_view language,
                            const history_notices &notices) {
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
        layout.entries.push_back(
            measure_history_entry(room.history.at(index), frame, body_style,
                                  small_style, text_width, notices));
    }

    layout.revision = room.history_revision;
}

namespace {
/** A Play/Stop button inside the history column. */
bool draw_voice_button(frame_state &frame, const rect &body, widget_id id,
                       const rect &box, std::string_view label, bool enabled,
                       float opacity) {
    engine::ui::button_style style;

    style.font_size = history_voice_button_size;
    style.disabled = !enabled;
    style.alpha = opacity;

    interactivity_scope scope(frame,
                              frame.interactive && body.contains(frame.mouse));

    return engine::ui::button(frame, id, box, label, style);
}

/** The styles, labels and widths every history row draws with. */
struct history_paint {
    play::driver *driver;
    float opacity;
    float text_width;
    float column_width;
    float play_width;
    std::string_view play_label;
    std::string_view stop_label;
    text_style body_style;
    text_style distant_style;
    text_style small_style;
};

/** Draws one utterance block of a row and its voice control. */
void draw_history_block(play_state &state, frame_state &frame, const rect &body,
                        const history_paint &paint,
                        const play::history_line &entry,
                        const history_block &block, float record_top) {
    const float piece_y = record_top + block.offset;

    const text_style &speaker_style =
        entry.distant ? paint.distant_style : paint.body_style;

    const text_style &line_style =
        entry.name.empty() ? paint.small_style : speaker_style;

    frame.text->draw(*frame.draw, block.text,
                     {
                         .x = body.x,
                         .y = piece_y,
                         .w = paint.text_width,
                         .h = block.text_height,
                     },
                     line_style);

    if (!block.notice.empty()) {
        const float notice_y = piece_y + block.text_height + history_notice_gap;

        frame.text->draw(
            *frame.draw, block.notice,
            {
                .x = body.x,
                .y = notice_y,
                .w = paint.text_width,
                .h = block.height - block.text_height - history_notice_gap,
            },
            paint.small_style);
    }

    if (block.utterance == 0 || paint.driver == nullptr) {
        return;
    }

    const bool playing = state.history_voice_utterance == block.utterance;
    const bool enabled = paint.driver->history_voice_available(block.utterance);

    const std::string_view label =
        playing ? paint.stop_label : paint.play_label;

    const float label_width =
        button_width(frame, label, {.size = history_voice_button_size});

    const float button_height =
        std::min(history_voice_button_height, block.height);

    const rect box{
        .x = body.x + paint.text_width + history_voice_column_gap +
             (paint.column_width - label_width),
        .y = piece_y + std::max(0.0F, (block.height - button_height) * 0.5F),
        .w = label_width,
        .h = button_height,
    };

    const widget_id id = widget_key("play-history-voice", block.utterance);

    if (!draw_voice_button(frame, body, id, box, label, enabled,
                           paint.opacity)) {
        return;
    }

    if (playing) {
        paint.driver->stop_history_voice();
        state.history_voice_utterance = 0;
        return;
    }

    if (enabled) {
        paint.driver->play_history_voice(block.utterance);
        state.history_voice_utterance = block.utterance;
    }
}

/** A restored line carries the voiced flag but no utterance ids, so its
    control stays visible and disabled instead of claiming the voice is
    still here. */
void draw_restored_voice(frame_state &frame, const rect &body,
                         const history_paint &paint,
                         const play::history_line &entry,
                         const history_layout_entry &measured, float y) {
    if (!entry.voiced || paint.driver == nullptr ||
        measured.blocks.size() != 1 || measured.blocks.front().utterance != 0) {
        return;
    }

    const float record_height = measured.entry_height - history_entry_gap;

    const float button_height =
        std::min(history_voice_button_height, record_height);

    const rect box{
        .x = body.x + paint.text_width + history_voice_column_gap +
             (paint.column_width - paint.play_width),
        .y = y + std::max(0.0F, (record_height - button_height) * 0.5F),
        .w = paint.play_width,
        .h = button_height,
    };

    draw_voice_button(frame, body,
                      widget_key("play-history-voice-unavailable", entry.id),
                      box, paint.play_label, false, paint.opacity);
}

/** Draws one visible history row: name, blocks and voice controls. */
void draw_history_row(play_state &state, frame_state &frame, const rect &body,
                      const history_paint &paint,
                      const play::history_line &entry,
                      const history_layout_entry &measured, float y) {
    const float entry_height = measured.entry_height;

    if (y + entry_height < body.y || y > body.bottom()) {
        return;
    }

    const float name_height = entry.name.empty() ? 0.0F : history_name_height;

    const engine::ui::color name_tint =
        entry.distant

            ? engine::ui::theme::secondary.scaled_alpha(paint.opacity)

            : engine::ui::color{.r = entry.color.at(0),
                                .g = entry.color.at(1),
                                .b = entry.color.at(2),
                                .a = 255,}

                  .scaled_alpha(paint.opacity);

    text_style name_style = engine::ui::make_text_style(
        22, name_tint, text_align::Left, history_name_height);

    name_style.face = engine::ui::font_face::Title;
    name_style.ellipsis = true;

    frame.text->draw(*frame.draw, entry.name,
                     {
                         .x = body.x,
                         .y = y,
                         .w = paint.text_width,
                         .h = history_name_height,
                     },
                     name_style);

    const float record_top = y + name_height;

    for (const history_block &block : measured.blocks) {
        draw_history_block(state, frame, body, paint, entry, block, record_top);
    }

    draw_restored_voice(frame, body, paint, entry, measured, y);
}
} // namespace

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

    /** The shared small secondary style: one for a speakerless broadcast's
       whole line and one for every AI annotation, so both asides read
       identically and fade with the panel like the body. */
    text_style small_style = engine::ui::make_text_style(
        history_small_size, engine::ui::theme::secondary.scaled_alpha(opacity),
        text_align::Left, history_small_line);

    small_style.wrap = true;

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
        std::max(1.0F, body.w - engine::ui::widget_detail::scroll_gutter -
                           column_width - history_voice_column_gap);

    /** The measured list survives between frames: the room's history revision
        says whether any line changed, its source hash decides which one, and a
        language, width or scale change re-measures the whole list because it
        moves the wrap and the localized annotations. */
    history_layout_view &layout = state.history_layout;

    const std::string_view language = engine::i18n::language();

    refresh_history_layout(room, frame, layout, body_style, small_style,
                           text_width, language,
                           {
                               .text = text_notice,
                               .voice = voice_notice,
                               .text_voice = text_voice_notice,
                           });

    const float content_height =
        std::accumulate(layout.entries.begin(), layout.entries.end(), 0.0F,
                        [](float total, const history_layout_entry &measured) {
                            return total + measured.entry_height;
                        });

    const widget_id scroll_id = widget_key("play-history-scroll");

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, body, content_height);

    const history_paint paint{
        .driver = driver,
        .opacity = opacity,
        .text_width = text_width,
        .column_width = column_width,
        .play_width = play_width,
        .play_label = play_label,
        .stop_label = stop_label,
        .body_style = body_style,
        .distant_style = distant_style,
        .small_style = small_style,
    };

    float y = body.y - offset;

    for (std::size_t index = 0; index < room.history.size(); ++index) {
        const history_layout_entry &measured = layout.entries.at(index);

        draw_history_row(state, frame, body, paint, room.history.at(index),
                         measured, y);

        y += measured.entry_height;
    }

    /** The history opens on its newest line the way the conversation pane does.
        `y` left off at the drawn bottom of the last row, so the rectangle given
        to the reveal is the one just painted, and the panel settles at its end
        within the fade's first frames; once the fade is over the player's own
        position is left alone. */
    if (opacity < 1.0F && !layout.entries.empty()) {
        const history_layout_entry &newest = layout.entries.back();

        engine::ui::scroll_reveal(frame, scroll_id, body, content_height,
                                  {
                                      .x = body.x,
                                      .y = y - newest.entry_height,
                                      .w = text_width,
                                      .h = newest.entry_height,
                                  });
    }

    engine::ui::scroll_area_end(
        frame, scroll_id, body,
        {.content_height = content_height, .offset = offset}, opacity);
}
} // namespace manotete::game::ui
