#include "manotete/game/ui/play_history_voice.h"

#include <math.h>
#include <string.h>

#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/play_history_measure.h"
#include "manotete/game/ui/play_layout_types.h"

bool mano_play_history_voice_draw(const mano_frame_t *frame, mano_rect_t body,
                                  mano_widget_id_t id, mano_rect_t box,
                                  const char *label, size_t label_size,
                                  bool enabled, float opacity) {
    const bool interactive =
        mano_focus_state_interactive(mano_frame_focus(frame)) &&
        mano_rect_contains(
            body, mano_pointer_input_mouse(mano_frame_pointer(frame)).x,
            mano_pointer_input_mouse(mano_frame_pointer(frame)).y);

    const bool previous = mano_focus_state_interactive(mano_frame_focus(frame));

    if (!interactive) {
        mano_focus_state_set_interactive(mano_frame_focus(frame), false);
    }

    const mano_button_style_t style = {
        .font_size = MANO_PLAY_HISTORY_VOICE_BUTTON_SIZE,
        .disabled = !enabled,
        .alpha = opacity,
    };

    const bool pressed = mano_button_widget_button(
        mano_frame_buttons(frame), id, box, label, label_size, &style);

    if (!interactive) {
        mano_focus_state_set_interactive(mano_frame_focus(frame), previous);
    }

    return pressed;
}

void mano_play_history_voice_draw_restored(
    const mano_frame_t *frame, mano_rect_t body,
    const mano_play_history_paint_t *paint,
    const mano_play_history_line_t *entry,
    const mano_play_history_layout_entry_t *measured, float y) {
    if (paint == NULL || entry == NULL || measured == NULL || !entry->voiced ||
        paint->driver == NULL || measured->blocks.count != 1U ||
        measured->blocks.items[0].utterance != 0U) {
        return;
    }

    const float record_height =
        measured->entry_height - MANO_PLAY_HISTORY_ENTRY_GAP;

    const float button_height =
        fminf(MANO_PLAY_HISTORY_VOICE_BUTTON_HEIGHT, record_height);

    const mano_rect_t box = (mano_rect_t){
        .x = body.x + paint->text_width + MANO_PLAY_HISTORY_VOICE_COLUMN_GAP +
             (paint->column_width - paint->play_width),
        .y = y + fmaxf(0.0F, (record_height - button_height) * 0.5F),
        .w = paint->play_width,
        .h = button_height,
    };

    const char *label = paint->play_label != NULL ? paint->play_label : "";

    mano_play_history_voice_draw(
        frame, body,
        mano_widget_key_index("play-history-voice-unavailable", 30U,
                              (size_t)entry->id),
        box, label, strlen(label), false, paint->opacity);
}
