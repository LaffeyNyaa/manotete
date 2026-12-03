#include "mano/game/ui/character_edit_form.h"

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/widgets.h"

namespace mano::game::ui {

void draw_fish_voice(core::state &game, frame_state &frame,
                     data::character &entry, const rect &content,
                     const edit_metrics &metrics) {
    const row_boxes row = split_row(content, metrics.fish_id_top);

    field_label(frame, row.label,
                engine::i18n::tr(engine::i18n::key::characterFishVoiceId));

    if (engine::ui::text_input(frame, widget_key("char-fish-voice-id"),
                               row.control, entry.fish_audio_voice, 64)
            .changed) {
        game.data->character_save(entry);
    }
}

} // namespace mano::game::ui
