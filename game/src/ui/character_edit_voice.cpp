#include <cstddef>
#include <string_view>
#include <tuple>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_form.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_key;

constexpr float channel_gap = 8.0F;
constexpr float side_button_extra = 8.0F;

std::string_view file_name(std::string_view path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}
} // namespace

void draw_voice_sample(core::state &game, frame_state &frame,
                       const data::character &entry, const rect &content,
                       const edit_metrics &metrics) {
    const row_boxes voice_row = split_row(content, metrics.voice_top);

    field_label(frame, voice_row.label,
                engine::i18n::tr(engine::i18n::key::characterVoiceSample));

    const float import_width =
        button_width(
            frame, engine::i18n::tr(engine::i18n::key::characterImportVoice)) +
        side_button_extra;

    const rect import_box{
        .x = voice_row.control.right() - import_width,
        .y = metrics.voice_top,
        .w = import_width,
        .h = engine::ui::row_height,
    };

    label(frame,
          {
              .x = voice_row.control.x,
              .y = metrics.voice_top,
              .w = voice_row.control.w - import_width - channel_gap,
              .h = engine::ui::row_height,
          },
          entry.voice.empty()
              ? engine::i18n::tr(engine::i18n::key::labelNotSelected)
              : file_name(entry.voice),
          engine::ui::theme::small_size, engine::ui::theme::secondary);

    if (engine::ui::button(
            frame, widget_key("char-voice-import"), import_box,
            engine::i18n::tr(engine::i18n::key::characterImportVoice))) {
        core::open_dialog(game, core::dialog_kind::CharacterVoice,
                          engine::i18n::key::filterAudio, "wav;mp3;ogg");
    }

    if (game.character_editor.message.at(0) != '\0') {
        const float line = frame.text->line_height(engine::ui::make_text_style(
            engine::ui::theme::body_size, engine::ui::theme::secondary));

        label(frame,
              {
                  .x = content.x,
                  .y = metrics.fish_id_top + engine::ui::row_height + body_gap,
                  .w = content.w,
                  .h = line,
              },
              game.character_editor.message.data(), 18,
              engine::ui::theme::secondary);
    }
}

void draw_fish_voice(core::state &game, frame_state &frame,
                     data::character &entry, const rect &content,
                     const edit_metrics &metrics) {
    const row_boxes row = split_row(content, metrics.fish_id_top);

    field_label(frame, row.label,
                engine::i18n::tr(engine::i18n::key::characterFishVoiceId));

    if (engine::ui::text_input(frame, widget_key("char-fish-voice-id"),
                               row.control, entry.fish_audio_voice, 64)
            .changed) {
        std::ignore = game.data->character_save(entry);
    }
}
} // namespace manotete::game::ui
