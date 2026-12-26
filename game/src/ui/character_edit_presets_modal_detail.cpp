#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_presets_modal_detail_internal_types.h"
#include "manotete/game/ui/character_edit_presets_modal_internal.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/preset_voice_row.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/voice_preview.h"

namespace manotete::game::ui {
namespace {
using detail::preset_voice_row;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_key;
} // namespace

void ui::editor_host::draw_preset_detail(frame &frame, data::character &entry,
                                         character_state &view,
                                         const rect &pane, float body_bottom,
                                         bool ready, float alpha) const {
    core::game &game = owner();
    core::character_editor_state &editor = game.character_editor();
    data::preset &item = entry.presets.at(view.preset_index);

    const float label_share = preset_voice_row::label_share(frame, pane);

    const row_boxes name_row = split_row(pane, pane.y, {label_share});

    screen_helpers::field_label(
        frame, name_row.label, engine::i18n::tr(engine::i18n::key::presetsName),
        alpha);

    if (frame.text_fields()
            .text_input(widget_key("preset-name"), name_row.control, item.name,
                        data::preset_name_capacity, false, alpha)
            .changed) {
        editor.presets_message.at(0) = '\0';
    }

    const float line =
        frame.surfaces().text().line_height(engine::ui::make_text_style(
            engine::ui::theme::small_size, engine::ui::theme::secondary));

    const float speech_caption_top =
        pane.y + engine::ui::row_height + caption_gap;

    screen_helpers::label(
        frame, {.x = pane.x, .y = speech_caption_top, .w = pane.w, .h = line},
        engine::i18n::tr(engine::i18n::key::presetsSpeech),
        engine::ui::theme::small_size,
        engine::ui::theme::secondary.scaled_alpha(alpha));

    const row_boxes voice_probe = split_row(pane, 0.0F, {label_share});

    const preset_voice_boxes probe =
        preset_voice_row::measure_boxes(frame, voice_probe.control, 0.0F);

    const float voice_top = body_bottom - probe.block_height;
    const float speech_top = speech_caption_top + line + field_gap;

    const rect speech_box{
        .x = pane.x,
        .y = speech_top,
        .w = pane.w,
        .h = std::max(0.0F, voice_top - speech_top - voice_gap),
    };

    if (frame.text_areas()
            .text_area(widget_key("preset-speech"), speech_box, item.text,
                       data::preset_text_capacity, ready, alpha)
            .changed) {
        editor.presets_message.at(0) = '\0';
    }

    const std::string_view voice_caption =
        engine::i18n::tr(engine::i18n::key::presetsVoice);

    const row_boxes voice_row = split_row(pane, voice_top, {label_share});

    screen_helpers::field_label(frame, voice_row.label, voice_caption, alpha);

    const preset_voice_boxes boxes =
        preset_voice_row::measure_boxes(frame, voice_row.control, voice_top);

    preset_voice_row::draw_display(frame, boxes.display, item.voice, alpha);

    preset_voice_row::draw_buttons(
        game, frame, item, boxes,
        preset_voice_row::preview_key(entry, view.preset_index), alpha, ready);
}

void ui::editor_host::sync_preset_preview(data::character &entry,
                                          character_state &view,
                                          bool ready) const {
    core::game &game = owner();
    voice_preview *preview = game.preset_voice_preview();

    if (preview == nullptr) {
        return;
    }

    const std::string wanted =
        entry.presets.empty()
            ? std::string{}
            : preset_voice_row::preview_key(entry, view.preset_index);

    if (preview->active() && (!ready || preview->source() != wanted)) {
        preview->stop();
    }
}
} // namespace manotete::game::ui
