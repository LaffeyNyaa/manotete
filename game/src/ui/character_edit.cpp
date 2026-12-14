#include <cstddef>
#include <memory>
#include <optional>
#include <string_view>
#include <tuple>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/package.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/character_edit_expressions.h"
#include "manotete/game/ui/character_edit_form.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/character_edit_presets.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float list_gap = 16.0f;
constexpr float list_padding = 16.0f;
constexpr float first_row_inset = 12.0f;
constexpr float row_step = 48.0f;
constexpr float section_margin = 20.0f;
constexpr float section_gap = 4.0f;

constexpr int persona_box_lines = 7;
constexpr std::size_t persona_capacity = 8192;

/** The fixed height of the persona editor: exactly `persona_box_lines` wrapped
    rows of the body font the shared editor paints, so a text that fits that
    many rows needs no scrolling. */
float persona_box_height(const frame_state &frame) {
    engine::ui::text_style style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text,
        engine::ui::text_align::Left);

    style.wrap = true;

    const float line = frame.text->line_height(style);

    return (2.0f * engine::ui::text_box_padding_y) +
           (static_cast<float>(persona_box_lines) * line) +
           (static_cast<float>(persona_box_lines - 1) * style.line_gap);
}

/** Draws the persona row: the localized label left and the fixed height
    editor box bound to the character right, saving on every edit like the
    other directly bound fields. */
void draw_persona_field(core::state &game, frame_state &frame,
                        data::character &entry, const rect &content,
                        const edit_metrics &metrics) {
    const row_boxes row = split_row(content, metrics.persona_top);

    field_label(frame, row.label,
                engine::i18n::tr(engine::i18n::key::characterPersona));

    const rect box{
        .x = row.control.x,
        .y = metrics.persona_top,
        .w = row.control.w,
        .h = persona_box_height(frame),
    };

    if (engine::ui::text_area(frame, widget_key("char-persona"), box,
                              entry.persona, persona_capacity)
            .changed) {
        std::ignore = game.data->character_save(entry);
    }
}

edit_metrics measure_edit(const frame_state &frame, const page_boxes &boxes,
                          const rect &content, std::size_t expressions,
                          bool has_message) {
    edit_metrics metrics;

    metrics.name_top = content.y + first_row_inset;
    metrics.color_top = metrics.name_top + row_step;
    metrics.gender_top = metrics.color_top + row_step;
    metrics.humanoid_top = metrics.gender_top + row_step;
    metrics.tts_top = metrics.humanoid_top + row_step;
    metrics.presets_top = metrics.tts_top + row_step;
    metrics.persona_top = metrics.presets_top + row_step;

    metrics.section_top =
        metrics.persona_top + persona_box_height(frame) + section_margin;

    metrics.grid_top = metrics.section_top + section_height + section_gap;
    metrics.grid_height = measure_card_grid(content, expressions, true).height;
    metrics.voice_top = metrics.grid_top + metrics.grid_height + body_gap;
    metrics.fish_id_top = metrics.voice_top + row_step;

    const engine::ui::text_style style =
        engine::ui::make_text_style(18, engine::ui::theme::body_text);

    const float line = frame.text->line_height(style);

    // The scroll area measures from its own top edge, so the padding above and
    // below the rows is part of the range and the last row stays off the edge.
    metrics.content_height = metrics.fish_id_top + engine::ui::row_height -
                             boxes.scroll.y + list_padding;

    if (has_message) {
        metrics.content_height += body_gap + line;
    }

    return metrics;
}

/** Freezes each dialog's fade target from this frame's open flags. */
void latch_modal_targets(const core::character_editor_state &editor,
                         const core::state &game, character_state &view) {
    view.expression_modal.target = editor.expression_modal_open ? 1.0f : 0.0f;
    view.terms_modal.target = editor.terms_modal_open ? 1.0f : 0.0f;
    view.presets_modal.target = editor.presets_modal_open ? 1.0f : 0.0f;
    view.delete_modal.target = game.delete_confirm_open ? 1.0f : 0.0f;

    view.package_message_modal.target =
        game.package_modal_active == core::package_modal::Message ? 1.0f : 0.0f;
}

/** Whether any dialog still holds this screen's input: open, or fading out. */
bool dialog_blocking(core::character_editor_state &editor, core::state &game,
                     const character_state &view) {
    const bool fading = view.expression_modal.current > 0.0f ||
                        view.terms_modal.current > 0.0f ||
                        view.presets_modal.current > 0.0f ||
                        view.delete_modal.current > 0.0f ||
                        view.package_message_modal.current > 0.0f;

    return editor.expression_modal_open || editor.terms_modal_open ||
           editor.presets_modal_open || game.delete_confirm_open ||
           game.package_modal_active != core::package_modal::None || fading;
}

/** Escape leaves a focused field first, then the open dropdowns. */
void handle_edit_escape(frame_state &frame, character_state &view) {
    if (!frame.interactive || !escape_pressed(frame)) {
        return;
    }

    if (frame.focus_id != 0) {
        consume_escape(frame);
        frame.focus_id = 0;
        return;
    }

    if (view.gender_open || view.tts_open) {
        consume_escape(frame);
        view.gender_open = false;
        view.tts_open = false;
    }
}
} // namespace

void draw_character_edit(core::state &game) {
    frame_state &frame = game.ui->frame();

    if (game.character_view == nullptr) {
        game.character_view = std::make_unique<character_state>();
    }

    character_state &view = *game.character_view;
    core::character_editor_state &editor = game.character_editor;
    data::character *entry = editor::current_character(game);

    if (entry == nullptr) {
        close_presets_modal(game);
        frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);
        editor::enter_character_list(game);

        return;
    }

    frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);

    if (!view.expressions_ready) {
        view.expressions_ready =
            screen_assets_ready(game, core::screen::CharacterEdit);
    }

    if (view.synced_character != editor.character_index ||
        view.synced_id != entry->id) {
        sync_character(game, view, *entry);
        // The persona box keeps its caret and scroll under one widget id, so
        // opening another character resets them, or they would carry over to
        // the other character's text.
        engine::ui::text_reset(frame, widget_key("char-persona"));
        // The page scroll belongs to the character just as much as the persona
        // caret does, so switching characters opens the editor at its top.
        engine::ui::scroll_reset(frame, widget_key("char-edit-scroll"));
    }

    latch_modal_targets(editor, game, view);

    advance_fade(frame, view.expression_modal);
    advance_fade(frame, view.terms_modal);
    advance_fade(frame, view.presets_modal);
    advance_fade(frame, view.delete_modal);
    advance_fade(frame, view.package_message_modal);

    const bool overlay = overlay_blocking(game);

    const bool blocking = overlay || dialog_blocking(editor, game, view);

    if (blocking) {
        view.gender_open = false;
        view.tts_open = false;
    }

    const page_boxes boxes =
        page_panel_boxes(frame, {.gap = list_gap, .padding = list_padding});

    const bool has_message = editor.message.at(0) != '\0';

    edit_metrics metrics = measure_edit(frame, boxes, boxes.content,
                                        entry->expressions.size(), has_message);

    // A scrollbar lives inside the page panel, so once the content scrolls the
    // rows are measured again at the gutter-free width: fewer grid columns fit,
    // which only grows the content, so the second pass is final.
    rect content{
        .x = boxes.content.x,
        .y = boxes.content.y,
        .w = engine::ui::widget_detail::scroll_content_width(
                 boxes.scroll, metrics.content_height) -
             (list_padding * 2.0f),
        .h = boxes.content.h,
    };

    if (content.w < boxes.content.w) {
        metrics = measure_edit(frame, boxes, content, entry->expressions.size(),
                               has_message);
    }

    std::optional<input_block> guard;

    if (blocking) {
        guard.emplace(frame);
    }

    handle_edit_escape(frame, view);

    if (page_header(frame,
                    engine::i18n::tr(engine::i18n::key::characterEdit))) {
        close_presets_modal(game);
        close_terms_modal(game);
        core::set_screen(game, core::screen::CharacterList);
    }

    if (draw_header_action(frame, widget_key("char-export"),
                           engine::i18n::tr(engine::i18n::key::commonExport))) {
        core::open_save_dialog(
            game, core::dialog_kind::CharacterExport,
            engine::i18n::key::packageFilterCharacter, "manotetecharacter",
            core::package_export_filename(entry->name, entry->id,
                                          data::character_package_extension));
    }

    page_panel(frame, boxes.panel);

    if (view.expressions.dragging && view.expressions.touch_drag) {
        frame.touch.panning = false;
        frame.touch.pan_delta = {};
    }

    const float scroll_offset =
        engine::ui::scroll_area(frame, widget_key("char-edit-scroll"),
                                boxes.scroll, metrics.content_height);

    edit_metrics shifted = metrics;
    shifted.name_top -= scroll_offset;
    shifted.color_top -= scroll_offset;
    shifted.gender_top -= scroll_offset;
    shifted.humanoid_top -= scroll_offset;
    shifted.tts_top -= scroll_offset;
    shifted.presets_top -= scroll_offset;
    shifted.persona_top -= scroll_offset;
    shifted.section_top -= scroll_offset;
    shifted.grid_top -= scroll_offset;
    shifted.voice_top -= scroll_offset;
    shifted.fish_id_top -= scroll_offset;

    {
        panel_block panel(frame);

        draw_fields(game, frame, view, *entry, content, shifted, panel);

        draw_presets_field(game, frame, content, shifted);

        draw_persona_field(game, frame, *entry, content, shifted);

        draw_fish_voice(game, frame, *entry, content, shifted);

        draw_expressions(game, frame, view, *entry, content, shifted,
                         view.expressions_ready);

        draw_voice_sample(game, frame, *entry, content, shifted);
    }

    engine::ui::scroll_area_end(
        frame, widget_key("char-edit-scroll"), boxes.scroll,
        {.content_height = metrics.content_height, .offset = scroll_offset});

    guard.reset();

    if (view.expression_modal.current > 0.0f) {
        draw_expression_modal(game, frame, view.expression_modal.current,
                              editor.expression_modal_open && !overlay);
    }

    if (view.terms_modal.current > 0.0f) {
        draw_terms_modal(game, frame, view.terms_modal.current,
                         editor.terms_modal_open && !overlay);
    }

    if (view.presets_modal.current > 0.0f) {
        draw_presets_modal(game, frame, view.presets_modal.current,
                           editor.presets_modal_open && !overlay);
    }

    update_dialogs(game, frame, view);
}
} // namespace manotete::game::ui
