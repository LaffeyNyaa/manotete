#include "manotete/game/ui/play_history_voice.h"

#include <algorithm>

#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/interactivity_scope.h"
#include "manotete/game/ui/play_history_measure.h"

namespace manotete::game::ui {
bool play_history_voice::draw(frame &frame, const rect &body,
                              engine::ui::widget_id id, const rect &box,
                              std::string_view label, bool enabled,
                              float opacity) {
    engine::ui::button_style style;

    style.font_size = play_history_measure::history_voice_button_size;
    style.disabled = !enabled;
    style.alpha = opacity;

    interactivity_scope scope(frame,
                              frame.focus().interactive() &&
                                  body.contains(frame.pointer().mouse()));

    return frame.buttons().button(id, box, label, style);
}

void play_history_voice::draw_restored(frame &frame, const rect &body,
                                       const history_paint &paint,
                                       const play::history_line &entry,
                                       const history_layout_entry &measured,
                                       float y) {

    if (!entry.voiced || paint.driver == nullptr ||
        measured.blocks.size() != 1 || measured.blocks.front().utterance != 0) {
        return;
    }

    const float record_height =
        measured.entry_height - play_history_measure::history_entry_gap;

    const float button_height = std::min(
        play_history_measure::history_voice_button_height, record_height);

    const rect box{
        .x = body.x + paint.text_width +
             play_history_measure::history_voice_column_gap +
             (paint.column_width - paint.play_width),
        .y = y + std::max(0.0F, (record_height - button_height) * 0.5F),
        .w = paint.play_width,
        .h = button_height,
    };

    play_history_voice::draw(
        frame, body,
        engine::ui::widget_key("play-history-voice-unavailable", entry.id), box,
        paint.play_label, false, paint.opacity);
}
} // namespace manotete::game::ui
