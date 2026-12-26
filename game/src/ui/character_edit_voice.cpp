#include <algorithm>
#include <cstddef>
#include <string_view>
#include <tuple>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_key;

constexpr float tone_panel_width = 560.0F;
constexpr float body_top_inset = 8.0F;
constexpr float body_bottom_inset = 8.0F;
constexpr float channel_gap = 8.0F;
constexpr float side_button_extra = 8.0F;

std::string_view file_name(std::string_view path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

modal_list_layout tone_modal_layout() {
    const float body_content = body_top_inset + engine::ui::row_height +
                               body_gap + engine::ui::row_height +
                               body_bottom_inset;

    return list_layout({
        .dialog_overhead =
            dialog_content_top + dialog_padding + engine::ui::theme::stroke,
        .fixed_body = message_gap + engine::ui::theme::modal_footer_height,
        .rows_height = body_content,
        .footer_gap = message_gap,
        .clamp_to_viewport = false,
    });
}
} // namespace

void ui::editor_host::open_tone_modal() const {
    core::game &game = owner();
    core::character_editor_state &editor = game.character_editor();
    data::character *entry = game.current_character();

    if (entry == nullptr) {
        return;
    }

    editor.tone_voice_snapshot = entry->voice;
    editor.tone_fish_snapshot = entry->fish_audio_voice;
    editor.tone_modal_open = true;
}

void ui::editor_host::confirm_tone_modal() const {
    core::game &game = owner();
    core::character_editor_state &editor = game.character_editor();

    if (!editor.tone_modal_open) {
        return;
    }

    if (data::character *entry = game.current_character()) {
        std::ignore = game.data()->character_save(*entry);
    }

    editor.tone_modal_open = false;
}

void ui::editor_host::close_tone_modal() const {
    core::game &game = owner();
    core::character_editor_state &editor = game.character_editor();

    if (!editor.tone_modal_open) {
        return;
    }

    if (data::character *entry = game.current_character()) {
        entry->voice = editor.tone_voice_snapshot;
        entry->fish_audio_voice = editor.tone_fish_snapshot;
        std::ignore = game.data()->character_save(*entry);
    }

    editor.tone_modal_open = false;
}

void ui::editor_host::draw_tone_field(frame &frame, const rect &content,
                                      const edit_metrics &metrics) const {
    const row_boxes row = split_row(content, metrics.tone_top);

    screen_helpers::field_label(
        frame, row.label, engine::i18n::tr(engine::i18n::key::characterTone));

    const float width =
        button_width(frame,
                     engine::i18n::tr(engine::i18n::key::characterTone)) +
        side_button_extra;

    if (frame.buttons().button(
            widget_key("char-tone"),
            {
                .x = row.control.x,
                .y = metrics.tone_top,
                .w = width,
                .h = engine::ui::row_height,
            },
            engine::i18n::tr(engine::i18n::key::characterTone))) {
        open_tone_modal();
    }
}

void ui::editor_host::draw_tone_modal(frame &frame, float opacity,
                                      bool interactive) const {
    core::game &game = owner();
    data::character *entry = game.current_character();

    if (entry == nullptr) {
        return;
    }

    const modal_list_layout layout = tone_modal_layout();

    const dialog_window shell(
        frame,
        {
            .width = tone_panel_width,
            .height = layout.height,
            .margin = page_padding_y,
        },
        engine::i18n::tr(engine::i18n::key::characterTone), opacity,
        interactive && opacity >= 1.0F);

    const float alpha = shell.alpha();
    const rect content = shell.content();
    const rect footer = shell.footer_box();

    const rect body{
        .x = content.x,
        .y = content.y,
        .w = content.w,
        .h = std::max(0.0F, footer.y - body_gap - content.y),
    };

    const float offset = frame.scrolling().scroll_area(
        widget_key("tone-scroll"), body, layout.list_height);

    const float track_width = engine::ui::widget_detail::scroll_content_width(
        body, layout.list_height);

    const rect track{
        .x = body.x,
        .y = body.y,
        .w = track_width,
        .h = body.h,
    };

    const float sample_top = track.y + body_top_inset - offset;
    const row_boxes sample_row = split_row(track, sample_top);

    screen_helpers::field_label(
        frame, sample_row.label,
        engine::i18n::tr(engine::i18n::key::characterVoiceSample), alpha);

    const float import_width =
        button_width(
            frame, engine::i18n::tr(engine::i18n::key::characterImportVoice)) +
        side_button_extra;

    const rect import_box{
        .x = sample_row.control.right() - import_width,
        .y = sample_top,
        .w = import_width,
        .h = engine::ui::row_height,
    };

    screen_helpers::label(
        frame,
        {
            .x = sample_row.control.x,
            .y = sample_top,
            .w = sample_row.control.w - import_width - channel_gap,
            .h = engine::ui::row_height,
        },
        entry->voice.empty()
            ? engine::i18n::tr(engine::i18n::key::labelNotSelected)
            : file_name(entry->voice),
        engine::ui::theme::small_size,
        engine::ui::theme::secondary.scaled_alpha(alpha));

    engine::ui::button_style import_style;
    import_style.alpha = alpha;

    if (frame.buttons().button(
            widget_key("char-tone-import"), import_box,
            engine::i18n::tr(engine::i18n::key::characterImportVoice),
            import_style)) {
        game.open_dialog(core::dialog_kind::CharacterVoice,
                         engine::i18n::key::filterAudio, "wav;mp3;ogg");
    }

    const float fish_top = sample_top + engine::ui::row_height + body_gap;
    const row_boxes fish_row = split_row(track, fish_top);

    screen_helpers::field_label(
        frame, fish_row.label,
        engine::i18n::tr(engine::i18n::key::characterFishVoiceId), alpha);

    if (frame.text_fields()
            .text_input(widget_key("char-fish-voice-id"), fish_row.control,
                        entry->fish_audio_voice, 64, false, alpha)
            .changed) {
        std::ignore = game.data()->character_save(*entry);
    }

    frame.scrolling().scroll_area_end(
        widget_key("tone-scroll"), body,
        {.content_height = layout.list_height, .offset = offset}, alpha);

    const dialog_action action = form_helpers::dialog_footer(
        frame, footer,
        {
            .confirm = engine::i18n::tr(engine::i18n::key::commonOk),
            .cancel = engine::i18n::tr(engine::i18n::key::commonCancel),
        },
        {.confirm_primary = false, .confirm_enabled = true, .opacity = alpha},
        widget_key("tone-dialog-confirm"), widget_key("tone-dialog-cancel"));

    if (!shell.ready()) {
        return;
    }

    if (form_helpers::dialog_confirmed(frame,
                                       action == dialog_action::Confirm)) {
        confirm_tone_modal();
    } else if (form_helpers::dialog_cancelled(
                   frame, action == dialog_action::Cancel)) {
        close_tone_modal();
    }
}

void ui::editor_host::draw_edit_message(frame &frame, const rect &content,
                                        const edit_metrics &metrics) const {
    core::game &game = owner();

    if (game.character_editor().message.at(0) == '\0') {
        return;
    }

    const float line =
        frame.surfaces().text().line_height(engine::ui::make_text_style(
            engine::ui::theme::body_size, engine::ui::theme::secondary));

    screen_helpers::label(frame,
                          {
                              .x = content.x,
                              .y = metrics.message_top,
                              .w = content.w,
                              .h = line,
                          },
                          game.character_editor().message.data(), 18,
                          engine::ui::theme::secondary);
}
} // namespace manotete::game::ui
