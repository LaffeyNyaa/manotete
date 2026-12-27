#include <algorithm>
#include <cstddef>
#include <numeric>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_history_measure.h"
#include "manotete/game/ui/play_history_view.h"
#include "manotete/game/ui/play_history_voice.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
constexpr int history_text_size = 20;
constexpr float history_text_line = 26.0F;

/// The AI annotation and a speakerless broadcast are one small secondary line,
/// kept identical so both read as the same aside rather than two styles.
constexpr int history_small_size = 14;

constexpr float history_small_line = 18.0F;
} // namespace

/// Draws one utterance block of a row and its voice control.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param body Inner body rectangle in logical pixels.
/// @param paint Precomputed colours and geometry for the row.
/// @param entry Single element of the caller's collection, read only.
/// @param block Panel block accumulating the drawn rows.
/// @param record_top Scalar value in record top, in the units of the
/// surrounding layout.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::draw_history_block(frame &frame, const rect &body,
                                   const history_paint &paint,
                                   const play::history_line &entry,
                                   const history_block &block,
                                   float record_top) {
    play_view &state = *this;
    const float piece_y = record_top + block.offset;

    const text_style &speaker_style =
        entry.distant ? paint.distant_style : paint.body_style;

    const text_style &line_style =
        entry.name.empty() ? paint.small_style : speaker_style;

    frame.surfaces().text().draw(frame.surfaces().draw(), block.text,
                                 {
                                     .x = body.x,
                                     .y = piece_y,
                                     .w = paint.text_width,
                                     .h = block.text_height,
                                 },
                                 line_style);

    if (!block.notice.empty()) {
        const float notice_y = piece_y + block.text_height +
                               play_history_measure::history_notice_gap;

        frame.surfaces().text().draw(
            frame.surfaces().draw(), block.notice,
            {
                .x = body.x,
                .y = notice_y,
                .w = paint.text_width,
                .h = block.height - block.text_height -
                     play_history_measure::history_notice_gap,
            },
            paint.small_style);
    }

    if (block.utterance == 0 || paint.driver == nullptr) {
        return;
    }

    const bool playing = state.history_voice_utterance() == block.utterance;
    const bool enabled = paint.driver->history_voice_available(block.utterance);

    const std::string_view label =
        playing ? paint.stop_label : paint.play_label;

    const float label_width =
        button_width(frame, label,
                     {.size = play_history_measure::history_voice_button_size});

    const float button_height = std::min(
        play_history_measure::history_voice_button_height, block.height);

    const rect box{
        .x = body.x + paint.text_width +
             play_history_measure::history_voice_column_gap +
             (paint.column_width - label_width),
        .y = piece_y + std::max(0.0F, (block.height - button_height) * 0.5F),
        .w = label_width,
        .h = button_height,
    };

    const widget_id id = widget_key("play-history-voice", block.utterance);

    if (!play_history_voice::draw(frame, body, id, box, label, enabled,
                                  paint.opacity)) {
        return;
    }

    if (playing) {
        paint.driver->stop_history_voice();
        state.history_voice_utterance() = 0;
        return;
    }

    if (enabled) {
        paint.driver->play_history_voice(block.utterance);
        state.history_voice_utterance() = block.utterance;
    }
}

/// Paints one measured row: its name band, every block under it and the voice
/// control the row kept.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param body Inner body rectangle in logical pixels.
/// @param paint Precomputed colours and geometry for the row.
/// @param entry Single element of the caller's collection, read only.
/// @param measured Read-only history_layout_entry borrowed for the call.
/// @param y Vertical cursor in logical pixels, advanced by the call.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::draw_history_row(frame &frame, const rect &body,
                                 const history_paint &paint,
                                 const play::history_line &entry,
                                 const history_layout_entry &measured,
                                 float y) {
    play_view &state = *this;
    const float entry_height = measured.entry_height;

    if (y + entry_height < body.y || y > body.bottom()) {
        return;
    }

    const float name_height =
        entry.name.empty() ? 0.0F : play_history_measure::history_name_height;

    const engine::ui::color name_tint =
        entry.distant

            ? engine::ui::theme::secondary.scaled_alpha(paint.opacity)

            : engine::ui::color{.r = entry.color.at(0),
                                .g = entry.color.at(1),
                                .b = entry.color.at(2),
                                .a = 255,}

                  .scaled_alpha(paint.opacity);

    text_style name_style =
        engine::ui::make_text_style(22, name_tint, text_align::Left,
                                    play_history_measure::history_name_height);

    name_style.face = engine::ui::font_face::Title;
    name_style.ellipsis = true;

    frame.surfaces().text().draw(
        frame.surfaces().draw(), entry.name,
        {
            .x = body.x,
            .y = y,
            .w = paint.text_width,
            .h = play_history_measure::history_name_height,
        },
        name_style);

    const float record_top = y + name_height;

    for (const history_block &block : measured.blocks) {
        state.draw_history_block(frame, body, paint, entry, block, record_top);
    }

    play_history_voice::draw_restored(frame, body, paint, entry, measured, y);
}

void play_view::stop_stale_history_voice(core::game &game) {
    play_view &state = *this;
    play::driver *driver = game.active_play_driver();

    if (state.history_voice_utterance() != 0 &&
        (driver == nullptr || !state.history_open() ||
         !driver->history_voice_playing())) {
        if (driver != nullptr) {
            driver->stop_history_voice();
        }

        state.history_voice_utterance() = 0;
    }
}

float play_view::prepare_history_layout(core::game &game, frame &frame,
                                        float opacity, const rect &body,
                                        history_paint &paint) {
    play_view &state = *this;
    const play::room &room = *game.active_play_room();

    text_style body_style = engine::ui::make_text_style(
        history_text_size, engine::ui::theme::body_text.scaled_alpha(opacity),
        text_align::Left, history_text_line);

    body_style.wrap = true;

    text_style distant_style = body_style;
    distant_style.tint = engine::ui::theme::secondary.scaled_alpha(opacity);

    // The shared small secondary style: one for a speakerless broadcast's
    // whole line and one for every AI annotation, so both asides read
    // identically and fade with the panel like the body.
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
        button_width(frame, play_label,
                     {.size = play_history_measure::history_voice_button_size});

    const float stop_width =
        button_width(frame, stop_label,
                     {.size = play_history_measure::history_voice_button_size});

    const float column_width = std::max(play_width, stop_width);

    const float text_width =
        std::max(1.0F, body.w - engine::ui::scroll_gutter - column_width -
                           play_history_measure::history_voice_column_gap);

    // The measured list survives between frames: the room's history revision
    // says whether any line changed, its source hash decides which one, and a
    // language, width or scale change re-measures the whole list because it
    // moves the wrap and the localized annotations.
    history_layout_view &layout = state.history_layout();

    play_history_measure::refresh(room, frame, layout, body_style, small_style,
                                  text_width, engine::i18n::locale::language(),
                                  {
                                      .text = text_notice,
                                      .voice = voice_notice,
                                      .text_voice = text_voice_notice,
                                  });

    paint = {
        .driver = game.active_play_driver(),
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

    return std::accumulate(
        layout.entries.begin(), layout.entries.end(), 0.0F,
        [](float total, const history_layout_entry &measured) {
            return total + measured.entry_height;
        });
}

void play_view::draw_history(core::game &game, frame &frame, float opacity) {
    play_view &state = *this;
    const play::room &room = *game.active_play_room();
    const rect body = overlay_body(frame);

    stop_stale_history_voice(game);

    if (room.history.empty()) {
        play_shared_helpers::draw_empty(
            frame, body, engine::i18n::tr(engine::i18n::key::playNoHistory),
            opacity);

        return;
    }

    history_paint paint;

    const float content_height =
        prepare_history_layout(game, frame, opacity, body, paint);

    const widget_id scroll_id = widget_key("play-history-scroll");

    const float offset =
        frame.scrolling().scroll_area(scroll_id, body, content_height);

    const history_layout_view &layout = state.history_layout();

    float y = body.y - offset;

    for (std::size_t index = 0; index < room.history.size(); ++index) {
        const history_layout_entry &measured = layout.entries.at(index);

        state.draw_history_row(frame, body, paint, room.history.at(index),
                               measured, y);

        y += measured.entry_height;
    }

    // The history opens on its newest line the way the conversation pane does.
    // `y` left off at the drawn bottom of the last row, so the rectangle given
    // to the reveal is the one just painted, and the panel settles at its end
    // within the fade's first frames; once the fade is over the player's own
    // position is left alone.
    if (opacity < 1.0F && !layout.entries.empty()) {
        const history_layout_entry &newest = layout.entries.back();

        frame.scrolling().scroll_reveal(scroll_id, body, content_height,
                                        {
                                            .x = body.x,
                                            .y = y - newest.entry_height,
                                            .w = paint.text_width,
                                            .h = newest.entry_height,
                                        });
    }

    frame.scrolling().scroll_area_end(
        scroll_id, body, {.content_height = content_height, .offset = offset},
        opacity);
}
} // namespace manotete::game::ui
