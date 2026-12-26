#include "manotete/game/ui/preset_voice_row.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/character_edit_presets_shared.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/voice_preview.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::button_style;
using engine::ui::text_style;
using engine::ui::widget_key;

constexpr float label_max_share = 0.34F;
constexpr float label_gap = 10.0F;
constexpr float button_gap = 8.0F;

std::string_view file_name(std::string_view path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}
} // namespace

float preset_voice_row::label_share(frame &frame, const rect &pane) {
    const text_style style = engine::ui::make_text_style(
        static_cast<int>(engine::ui::theme::small_size),
        engine::ui::theme::secondary, engine::ui::text_align::Left);

    const float widest =
        std::max(frame.surfaces().text().measure(
                     engine::i18n::tr(engine::i18n::key::presetsName), style),
                 frame.surfaces().text().measure(
                     engine::i18n::tr(engine::i18n::key::presetsVoice), style));

    if (pane.w <= 0.0F) {
        return 0.0F;
    }

    return std::clamp((widest + label_gap) / pane.w, 0.0F, label_max_share);
}

preset_voice_boxes preset_voice_row::measure_boxes(frame &frame,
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

    const float group =
        play_width + import_width + remove_width + (button_gap * 2.0F);

    // A narrow pane cannot seat the three buttons and the file name in one row,
    // so the buttons drop to a second right-aligned row of their own.
    const bool wrap = control.w < group + button_gap;
    const float group_left = std::max(row_left, row_right - group);

    const float button_top =
        wrap ? voice_top + engine::ui::row_height + button_gap : voice_top;

    const float block_height =
        wrap ? (engine::ui::row_height * 2.0F) + button_gap
             : engine::ui::row_height;

    const rect play_box{
        .x = group_left,
        .y = button_top,
        .w = play_width,
        .h = engine::ui::row_height,
    };

    const rect import_box{
        .x = play_box.right() + button_gap,
        .y = button_top,
        .w = import_width,
        .h = engine::ui::row_height,
    };

    const rect remove_box{
        .x = import_box.right() + button_gap,
        .y = button_top,
        .w = remove_width,
        .h = engine::ui::row_height,
    };

    const rect display_box{
        .x = row_left,
        .y = voice_top,
        .w = wrap ? control.w
                  : std::max(0.0F, play_box.x - row_left - button_gap),
        .h = engine::ui::row_height,
    };

    return {
        .play = play_box,
        .import = import_box,
        .remove = remove_box,
        .display = display_box,
        .block_height = block_height,
    };
}

void preset_voice_row::draw_display(frame &frame, const rect &display_box,
                                    std::string_view voice, float alpha) {
    if (display_box.w <= 0.0F) {
        return;
    }

    frame.surfaces().draw().push_clip(display_box);

    screen_helpers::label(
        frame, display_box,
        voice.empty() ? engine::i18n::tr(engine::i18n::key::presetsVoiceNone)
                      : file_name(voice),
        engine::ui::theme::body_size,
        engine::ui::theme::secondary.scaled_alpha(alpha));

    frame.surfaces().draw().pop_clip();
}

void preset_voice_row::draw_buttons(core::game &game, frame &frame,
                                    data::preset &item,
                                    const preset_voice_boxes &boxes,
                                    const std::string &identity, float alpha,
                                    bool ready) {
    core::character_editor_state &editor = game.character_editor();
    voice_preview *preview = game.preset_voice_preview();

    const bool previewing = preview != nullptr && preview->active() &&
                            preview->source() == identity;

    button_style play_style;
    play_style.alpha = alpha;
    play_style.disabled = item.voice.empty() || !ready;

    if (frame.buttons().button(
            widget_key("preset-voice-play"), boxes.play,
            previewing ? engine::i18n::tr(engine::i18n::key::presetsVoiceStop)
                       : engine::i18n::tr(engine::i18n::key::presetsVoicePlay),
            play_style)) {
        if (previewing) {
            preview->stop();
        } else if (preview != nullptr && game.data() != nullptr) {
            preview->play(game.audio(), identity,
                          game.data()->path(item.voice));
        }
    }

    button_style import_style;
    import_style.alpha = alpha;
    import_style.disabled = !ready;

    if (frame.buttons().button(
            widget_key("preset-voice-import"), boxes.import,
            engine::i18n::tr(engine::i18n::key::commonImport), import_style)) {
        editor.preset_voice_target = item.name;
        editor.presets_message.at(0) = '\0';

        game.open_dialog(core::dialog_kind::CharacterPresetVoice,
                         engine::i18n::key::filterAudio, "wav;mp3;ogg");
    }

    button_style remove_style;
    remove_style.alpha = alpha;
    remove_style.disabled = item.voice.empty() || !ready;

    if (frame.buttons().button(
            widget_key("preset-voice-remove"), boxes.remove,
            engine::i18n::tr(engine::i18n::key::scriptVoiceDelete),
            remove_style)) {
        item.voice.clear();
        editor.presets_message.at(0) = '\0';

        if (preview != nullptr) {
            preview->stop();
        }
    }
}

std::string preset_voice_row::preview_key(const data::character &entry,
                                          std::size_t index) {
    if (index >= entry.presets.size()) {
        return {};
    }

    return std::to_string(index) + '\n' + entry.presets.at(index).voice;
}
} // namespace manotete::game::ui::detail
