#include "mano/game/ui/screens.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <string_view>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/assets/fish_voices.h"
#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/data/package.h"
#include "mano/game/editor/editor.h"
#include "mano/game/ui/cards.h"
#include "mano/game/ui/character_edit_expressions.h"
#include "mano/game/ui/character_edit_form.h"
#include "mano/game/ui/character_edit_layout.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/screen_assets.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

namespace {

using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_id;
using engine::ui::widget_key;

constexpr float list_gap = 16.0f;
constexpr float list_padding = 16.0f;
constexpr float first_row_inset = 12.0f;
constexpr float row_step = 48.0f;
constexpr float section_margin = 20.0f;
constexpr float section_gap = 4.0f;

struct edit_boxes {
    rect panel;
    rect scroll;
    rect content;
};

/** The fixed page areas of the character editor. */
edit_boxes edit_layout(const frame_state &frame) {
    const rect panel = page_body(frame, list_gap);
    const rect scroll = panel.inset(engine::ui::theme::stroke);

    return {panel,
            scroll,

            {scroll.x + list_padding, scroll.y + list_padding,
             scroll.w - list_padding * 2.0f, scroll.h - list_padding * 2.0f}};
}

void draw_panel(frame_state &frame, const edit_boxes &boxes) {
    const corners radius{engine::ui::theme::panel_radius};

    frame.draw->fill_rounded(boxes.panel, engine::ui::theme::panel, radius);

    frame.draw->stroke(boxes.panel, engine::ui::theme::border, radius,
                       engine::ui::theme::stroke);
}

bool draw_header_action(frame_state &frame, widget_id id,
                        std::string_view label_text) {
    const rect box = header_action_box(frame, button_width(frame, label_text));

    return engine::ui::button(frame, id, box, label_text);
}

edit_metrics measure_edit(const frame_state &frame, const edit_boxes &boxes,
                          std::size_t expressions, bool has_message) {
    const rect &content = boxes.content;

    edit_metrics metrics;

    metrics.name_top = content.y + first_row_inset;
    metrics.color_top = metrics.name_top + row_step;
    metrics.gender_top = metrics.color_top + row_step;
    metrics.tts_top = metrics.gender_top + row_step;

    metrics.section_top =
        metrics.tts_top + engine::ui::row_height + section_margin;

    metrics.grid_top = metrics.section_top + section_height + section_gap;
    metrics.grid_height = measure_card_grid(content, expressions, true).height;
    metrics.voice_top = metrics.grid_top + metrics.grid_height + body_gap;
    metrics.fish_top = metrics.voice_top + row_step;
    metrics.fish_id_top = metrics.fish_top + row_step;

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

/** Handles the delete and package message dialogs of the editor. */
void update_dialogs(core::state &game, frame_state &frame,
                    character_state &view) {
    if (view.delete_modal.current > 0.0f) {
        const card_dialog_action action = draw_delete_modal(
            frame, view.delete_modal.current, game.delete_confirm_open,
            delete_confirm_text(game));

        if (action == card_dialog_action::Confirm) {
            editor::execute_delete(game);
            game.delete_confirm_open = false;
            view.expressions = reorder_list_view{};
            view.expressions_ready = false;
        } else if (action == card_dialog_action::Cancel) {
            game.delete_confirm_open = false;
        }
    }

    if (game.package_modal_active == core::package_modal::Message) {
        view.package_message_text = game.package_message;
    }

    if (view.package_message_modal.current > 0.0f) {
        const card_dialog_action action = draw_message_modal(
            frame, view.package_message_modal.current,
            game.package_modal_active == core::package_modal::Message,
            engine::i18n::tr(engine::i18n::key::dialogExportTitle),
            view.package_message_text);

        if (action != card_dialog_action::None) {
            core::close_package_modal(game);
        }
    }

    if (dialog_released(view.package_message_modal)) {
        view.package_message_text.clear();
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
    }

    view.expression_modal.target = editor.expression_modal_open ? 1.0f : 0.0f;
    view.terms_modal.target = editor.terms_modal_open ? 1.0f : 0.0f;
    view.delete_modal.target = game.delete_confirm_open ? 1.0f : 0.0f;

    view.package_message_modal.target =
        game.package_modal_active == core::package_modal::Message ? 1.0f : 0.0f;

    advance_fade(frame, view.expression_modal);
    advance_fade(frame, view.terms_modal);
    advance_fade(frame, view.delete_modal);
    advance_fade(frame, view.package_message_modal);

    const bool overlay = overlay_blocking(game);

    const bool blocking =
        overlay || editor.expression_modal_open || editor.terms_modal_open ||
        game.delete_confirm_open ||
        game.package_modal_active != core::package_modal::None ||
        view.expression_modal.current > 0.0f ||
        view.terms_modal.current > 0.0f || view.delete_modal.current > 0.0f ||
        view.package_message_modal.current > 0.0f;

    if (blocking) {
        view.gender_open = false;
        view.tts_open = false;
        view.fish_voice_open = false;
    }

    const edit_boxes boxes = edit_layout(frame);

    const edit_metrics metrics = measure_edit(
        frame, boxes, entry->expressions.size(), editor.message[0] != '\0');

    std::optional<input_block> guard;

    if (blocking) {
        guard.emplace(frame);
    }

    if (frame.interactive && escape_pressed(frame)) {
        if (frame.focus_id != 0) {
            consume_escape(frame);
            frame.focus_id = 0;
        } else if (view.gender_open || view.tts_open || view.fish_voice_open) {
            consume_escape(frame);
            view.gender_open = false;
            view.tts_open = false;
            view.fish_voice_open = false;
        }
    }

    if (page_header(frame,
                    engine::i18n::tr(engine::i18n::key::characterEdit))) {
        close_terms_modal(game);
        core::set_screen(game, core::screen::CharacterList);
    }

    if (draw_header_action(frame, widget_key("char-export"),
                           engine::i18n::tr(engine::i18n::key::commonExport))) {
        core::open_save_dialog(
            game, core::dialog_kind::CharacterExport,
            engine::i18n::key::packageFilterCharacter, "manocharacter",
            core::package_export_filename(entry->name, entry->id,
                                          data::character_package_extension));
    }

    draw_panel(frame, boxes);

    const float scroll_offset =
        engine::ui::scroll_area(frame, widget_key("char-edit-scroll"),
                                boxes.scroll, metrics.content_height);

    const rect content = boxes.content;
    edit_metrics shifted = metrics;
    shifted.name_top -= scroll_offset;
    shifted.color_top -= scroll_offset;
    shifted.gender_top -= scroll_offset;
    shifted.tts_top -= scroll_offset;
    shifted.section_top -= scroll_offset;
    shifted.grid_top -= scroll_offset;
    shifted.voice_top -= scroll_offset;
    shifted.fish_top -= scroll_offset;
    shifted.fish_id_top -= scroll_offset;

    {
        panel_block panel(frame);
        std::size_t fish_options = assets::fish_voice_presets.size() + 1;

        if (!entry->fish_audio_voice.empty() &&
            std::ranges::none_of(
                assets::fish_voice_presets,
                [&entry](const assets::fish_voice_preset &preset) {
                    return preset.reference_id == entry->fish_audio_voice;
                })) {
            ++fish_options;
        }

        panel.cover(view.fish_voice_open,
                    split_row(content, shifted.fish_top).control, fish_options);

        draw_fields(game, frame, view, *entry, content, shifted, panel);

        draw_fish_voice(game, frame, view, *entry, content, shifted, panel);

        draw_expressions(game, frame, view, *entry, content, shifted,
                         view.expressions_ready);

        draw_voice_sample(game, frame, *entry, content, shifted);
    }

    engine::ui::scroll_area_end(frame, widget_key("char-edit-scroll"),
                                boxes.scroll, metrics.content_height,
                                scroll_offset);

    guard.reset();

    if (view.expression_modal.current > 0.0f) {
        draw_expression_modal(game, frame, view.expression_modal.current,
                              editor.expression_modal_open && !overlay);
    }

    if (view.terms_modal.current > 0.0f) {
        draw_terms_modal(game, frame, view.terms_modal.current,
                         editor.terms_modal_open && !overlay);
    }

    update_dialogs(game, frame, view);
}

} // namespace mano::game::ui
