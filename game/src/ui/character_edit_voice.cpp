#include "mano/game/ui/character_edit_form.h"

#include <cstddef>
#include <string>
#include <vector>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/assets/fish_voices.h"

namespace mano::game::ui {

void draw_fish_voice(core::state &game, frame_state &frame,
                     character_state &view, data::character &entry,
                     const rect &content, const edit_metrics &metrics,
                     panel_block &panel) {
    namespace i18n = engine::i18n;
    const row_boxes preset_row = split_row(content, metrics.fish_top);
    const row_boxes id_row = split_row(content, metrics.fish_id_top);
    const engine::ui::widget_id preset_id = widget_key("char-fish-voice");

    std::vector<std::string> options{
        std::string(i18n::tr(i18n::key::characterFishUseSample))};

    int selected = 0;

    for (std::size_t index = 0; index < assets::fish_voice_presets.size();
         ++index) {
        const assets::fish_voice_preset &preset =
            assets::fish_voice_presets[index];

        options.emplace_back(i18n::tr(preset.label_key));

        if (entry.fish_audio_voice == preset.reference_id) {
            selected = static_cast<int>(index + 1);
        }
    }

    if (selected == 0 && !entry.fish_audio_voice.empty()) {
        selected = static_cast<int>(options.size());
        options.emplace_back(i18n::tr(i18n::key::characterFishCustom));
    }

    field_label(frame, preset_row.label,
                i18n::tr(i18n::key::characterFishVoice));

    field_label(frame, id_row.label, i18n::tr(i18n::key::characterFishVoiceId));

    if (engine::ui::dropdown_button(frame, preset_id, preset_row.control,
                                    options[static_cast<std::size_t>(selected)],
                                    view.fish_voice_open)) {
        view.gender_open = false;
        view.tts_open = false;
    }

    panel.cover(view.fish_voice_open, preset_row.control, options.size());

    if (engine::ui::text_input(frame, widget_key("char-fish-voice-id"),
                               id_row.control, entry.fish_audio_voice, 64)
            .changed) {
        game.data->character_save(entry);
    }

    const int picked =
        dropdown_animated(frame, preset_id, preset_row.control, options,
                          selected, view.fish_voice_open);

    if (picked == 0) {
        entry.fish_audio_voice.clear();
        game.data->character_save(entry);
    } else if (picked > 0 && static_cast<std::size_t>(picked) <=
                                 assets::fish_voice_presets.size()) {
        entry.fish_audio_voice =
            assets::fish_voice_presets[static_cast<std::size_t>(picked - 1)]
                .reference_id;

        game.data->character_save(entry);
    }
}

} // namespace mano::game::ui
