#include "manotete/game/ui/character_edit_page.h"

#include <cstddef>
#include <tuple>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::widget_key;

constexpr int persona_box_lines = 7;
constexpr std::size_t persona_capacity = 8192;
} // namespace

float character_edit_page::persona_box_height(const frame &frame) {
    engine::ui::text_style style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text,
        engine::ui::text_align::Left);

    style.wrap = true;

    const float line = frame.surfaces().text().line_height(style);

    return (2.0F * engine::ui::text_box_padding_y) +
           (static_cast<float>(persona_box_lines) * line) +
           (static_cast<float>(persona_box_lines - 1) * style.line_gap);
}

void character_edit_page::draw_persona_field(core::game &game, frame &frame,
                                             data::character &entry,
                                             const rect &content,
                                             const edit_metrics &metrics) {
    const row_boxes row = split_row(content, metrics.persona_top);

    screen_helpers::field_label(
        frame, row.label,
        engine::i18n::tr(engine::i18n::key::characterPersona));

    const rect box{
        .x = row.control.x,
        .y = metrics.persona_top,
        .w = row.control.w,
        .h = persona_box_height(frame),
    };

    if (frame.text_areas()
            .text_area(widget_key("char-persona"), box, entry.persona,
                       persona_capacity)
            .changed) {
        std::ignore = game.data()->character_save(entry);
    }
}

bool character_edit_page::dialog_blocking(core::character_editor_state &editor,
                                          core::game &game,
                                          const character_state &view) {
    const bool fading =
        view.expression_modal.visible() || view.terms_modal.visible() ||
        view.presets_modal.visible() || view.tone_modal.visible() ||
        view.delete_modal.visible() || view.package_message_modal.visible();

    return editor.expression_modal_open || editor.terms_modal_open ||
           editor.presets_modal_open || editor.tone_modal_open ||
           game.delete_confirm_open() ||
           game.packages().active_modal() != core::package_modal::None ||
           fading;
}

void character_edit_page::handle_edit_escape(frame &frame,
                                             character_state &view) {
    if (!frame.focus().interactive() || !escape_pressed(frame)) {
        return;
    }

    if (frame.focus().focus_id() != 0) {
        screen_helpers::consume_escape(frame);
        frame.focus().set_focus_id(0);
        return;
    }

    if (view.gender_open || view.tts_open) {
        screen_helpers::consume_escape(frame);
        view.gender_open = false;
        view.tts_open = false;
    }
}

void character_edit_page::latch_modal_targets(
    const core::character_editor_state &editor, const core::game &game,
    character_state &view) {
    view.expression_modal.sync(editor.expression_modal_open);
    view.terms_modal.sync(editor.terms_modal_open);
    view.presets_modal.sync(editor.presets_modal_open);
    view.tone_modal.sync(editor.tone_modal_open);
    view.delete_modal.sync(game.delete_confirm_open());

    view.package_message_modal.sync(game.packages().active_modal() ==
                                    core::package_modal::Message);
}
} // namespace manotete::game::ui::detail
