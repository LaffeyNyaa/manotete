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
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_presets_modal_internal.h"
#include "manotete/game/ui/character_edit_presets_shared.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/voice_preview.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_style;
using engine::ui::widget_key;

constexpr float detail_label_max_share = 0.34f;
constexpr float voice_label_gap = 10.0f;
constexpr float voice_button_gap = 8.0f;

/** The share the detail rows give their label, measured from the widest of
    their labels so the name and voice controls line up while the voice row
    still leaves room for its buttons. */
float detail_label_share(frame_state &frame, const rect &pane) {
    const text_style style = engine::ui::make_text_style(
        static_cast<int>(engine::ui::theme::small_size),
        engine::ui::theme::secondary, engine::ui::text_align::Left);

    const float widest =
        std::max(frame.text->measure(
                     engine::i18n::tr(engine::i18n::key::presetsName), style),
                 frame.text->measure(
                     engine::i18n::tr(engine::i18n::key::presetsVoice), style));

    if (pane.w <= 0.0f) {
        return 0.0f;
    }

    return std::clamp((widest + voice_label_gap) / pane.w, 0.0f,
                      detail_label_max_share);
}

std::string_view file_name(std::string_view path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

/** The item a running voice preview belongs to, so selecting another preset
    stops the preview even when two presets share a voice file. */
std::string preset_preview_key(const data::character &entry,
                               std::size_t index) {
    if (index >= entry.presets.size()) {
        return {};
    }

    return std::to_string(index) + '\n' + entry.presets[index].voice;
}

/** The four controls of the voice row, laid out from the right so the three
    buttons keep their measured widths and the file name takes the rest. */
struct preset_voice_boxes {
    rect play;
    rect import;
    rect remove;
    rect display;
};

preset_voice_boxes measure_preset_voice_boxes(frame_state &frame,
                                              const rect &control,
                                              float voice_top) {
    const float import_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonImport)) +
        presets_side_button_extra;

    const float remove_width =
        button_width(frame,
                     engine::i18n::tr(engine::i18n::key::scriptVoiceDelete)) +
        presets_side_button_extra;

    const float play_width =
        std::max(
            button_width(frame,
                         engine::i18n::tr(engine::i18n::key::presetsVoicePlay)),
            button_width(
                frame, engine::i18n::tr(engine::i18n::key::presetsVoiceStop))) +
        presets_side_button_extra;

    const float row_left = control.x;
    const float row_right = control.right();

    const rect remove_box{.x = row_right - remove_width,
                          .y = voice_top,
                          .w = remove_width,
                          .h = engine::ui::row_height};

    const rect import_box{.x = remove_box.x - voice_button_gap - import_width,
                          .y = voice_top,
                          .w = import_width,
                          .h = engine::ui::row_height};

    const rect play_box{.x = import_box.x - voice_button_gap - play_width,
                        .y = voice_top,
                        .w = play_width,
                        .h = engine::ui::row_height};

    const rect display_box{
        .x = row_left,
        .y = voice_top,
        .w = std::max(0.0f, play_box.x - row_left - voice_button_gap),
        .h = engine::ui::row_height};

    return {.play = play_box,
            .import = import_box,
            .remove = remove_box,
            .display = display_box};
}

void draw_preset_voice_display(frame_state &frame, const rect &display_box,
                               const std::string &voice, float alpha) {
    if (display_box.w <= 0.0f) {
        return;
    }

    frame.draw->push_clip(display_box);

    label(frame, display_box,
          voice.empty() ? engine::i18n::tr(engine::i18n::key::presetsVoiceNone)
                        : file_name(voice),
          engine::ui::theme::body_size,
          engine::ui::theme::secondary.scaled_alpha(alpha));

    frame.draw->pop_clip();
}

/** The preview, import and remove buttons of the voice row; the preview button
    reports the preset it belongs to so stopping it targets the same item. */
void draw_preset_voice_buttons(core::state &game, frame_state &frame,
                               data::preset &item,
                               const preset_voice_boxes &boxes,
                               const std::string &identity, float alpha,
                               bool ready) {
    core::character_editor_state &editor = game.character_editor;
    voice_preview *preview = game.preset_voice_preview.get();

    const bool previewing = preview != nullptr && preview->active() &&
                            preview->source() == identity;

    button_style play_style;
    play_style.alpha = alpha;
    play_style.disabled = item.voice.empty() || !ready;

    if (engine::ui::button(
            frame, widget_key("preset-voice-play"), boxes.play,
            previewing ? engine::i18n::tr(engine::i18n::key::presetsVoiceStop)
                       : engine::i18n::tr(engine::i18n::key::presetsVoicePlay),
            play_style)) {
        if (previewing) {
            preview->stop();
        } else if (preview != nullptr && game.data != nullptr) {
            preview->play(game.audio, identity, game.data->path(item.voice));
        }
    }

    button_style import_style;
    import_style.alpha = alpha;
    import_style.disabled = !ready;

    if (engine::ui::button(
            frame, widget_key("preset-voice-import"), boxes.import,
            engine::i18n::tr(engine::i18n::key::commonImport), import_style)) {
        editor.preset_voice_target = item.name;
        editor.presets_message[0] = '\0';

        core::open_dialog(game, core::dialog_kind::CharacterPresetVoice,
                          engine::i18n::key::filterAudio, "wav;mp3;ogg");
    }

    button_style remove_style;
    remove_style.alpha = alpha;
    remove_style.disabled = item.voice.empty() || !ready;

    if (engine::ui::button(
            frame, widget_key("preset-voice-remove"), boxes.remove,
            engine::i18n::tr(engine::i18n::key::scriptVoiceDelete),
            remove_style)) {
        item.voice.clear();
        editor.presets_message[0] = '\0';

        if (preview != nullptr) {
            preview->stop();
        }
    }
}
} // namespace

/** Lays out the right detail pane of the preset the list selected, including
    its recorded-voice preview button. */
void draw_preset_detail(core::state &game, frame_state &frame,
                        data::character &entry, character_state &view,
                        const rect &pane, float body_bottom, bool ready,
                        float alpha) {
    core::character_editor_state &editor = game.character_editor;
    data::preset &item = entry.presets[view.preset_index];

    const float label_share = detail_label_share(frame, pane);

    const row_boxes name_row = split_row(pane, pane.y, {label_share});

    field_label(frame, name_row.label,
                engine::i18n::tr(engine::i18n::key::presetsName), alpha);

    if (engine::ui::text_input(frame, widget_key("preset-name"),
                               name_row.control, item.name,
                               data::preset_name_capacity, false, alpha)
            .changed) {
        editor.presets_message[0] = '\0';
    }

    const float line = frame.text->line_height(engine::ui::make_text_style(
        caption_size, engine::ui::theme::secondary));

    const float speech_caption_top =
        pane.y + engine::ui::row_height + caption_gap;

    label(frame, {.x = pane.x, .y = speech_caption_top, .w = pane.w, .h = line},
          engine::i18n::tr(engine::i18n::key::presetsSpeech), caption_size,
          engine::ui::theme::secondary.scaled_alpha(alpha));

    const float voice_top = body_bottom - engine::ui::row_height;
    const float speech_top = speech_caption_top + line + field_gap;

    const rect speech_box{
        .x = pane.x,
        .y = speech_top,
        .w = pane.w,
        .h = std::max(0.0f, voice_top - speech_top - voice_gap)};

    if (engine::ui::text_area(frame, widget_key("preset-speech"), speech_box,
                              item.text, data::preset_text_capacity, ready,
                              alpha)
            .changed) {
        editor.presets_message[0] = '\0';
    }

    const std::string_view voice_caption =
        engine::i18n::tr(engine::i18n::key::presetsVoice);

    const row_boxes voice_row = split_row(pane, voice_top, {label_share});
    field_label(frame, voice_row.label, voice_caption, alpha);

    const preset_voice_boxes boxes =
        measure_preset_voice_boxes(frame, voice_row.control, voice_top);

    draw_preset_voice_display(frame, boxes.display, item.voice, alpha);

    draw_preset_voice_buttons(game, frame, item, boxes,
                              preset_preview_key(entry, view.preset_index),
                              alpha, ready);
}

/** Stops the preview once the modal stops being interactive or the list moved
    the selection to another preset. */
void sync_preset_preview(core::state &game, data::character &entry,
                         character_state &view, bool ready) {
    voice_preview *preview = game.preset_voice_preview.get();

    if (preview == nullptr) {
        return;
    }

    const std::string wanted =
        entry.presets.empty() ? std::string{}

                              : preset_preview_key(entry, view.preset_index);

    if (preview->active() && (!ready || preview->source() != wanted)) {
        preview->stop();
    }
}
} // namespace manotete::game::ui
