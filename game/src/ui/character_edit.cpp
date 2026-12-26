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
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/package.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/character_edit_expressions.h"
#include "manotete/game/ui/character_edit_form.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/character_edit_page.h"
#include "manotete/game/ui/character_edit_presets.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using detail::character_edit_page;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float list_gap = 16.0F;
constexpr float list_padding = 16.0F;
constexpr float first_row_inset = 12.0F;
constexpr float row_step = 48.0F;
constexpr float section_margin = 20.0F;
constexpr float section_gap = 4.0F;

edit_metrics measure_edit(const frame &frame, const page_boxes &boxes,
                          const rect &content, std::size_t expressions,
                          bool has_message) {
    edit_metrics metrics;

    metrics.name_top = content.y + first_row_inset;
    metrics.color_top = metrics.name_top + row_step;
    metrics.gender_top = metrics.color_top + row_step;
    metrics.tts_top = metrics.gender_top + row_step;
    metrics.tone_top = metrics.tts_top + row_step;
    metrics.presets_top = metrics.tone_top + row_step;
    metrics.persona_top = metrics.presets_top + row_step;

    metrics.section_top = metrics.persona_top +
                          character_edit_page::persona_box_height(frame) +
                          section_margin;

    metrics.grid_top = metrics.section_top + section_height + section_gap;
    metrics.grid_height = measure_card_grid(content, expressions, true).height;
    metrics.message_top = metrics.grid_top + metrics.grid_height + body_gap;

    const engine::ui::text_style style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text);

    const float line = frame.surfaces().text().line_height(style);

    // The scroll area measures from its own top edge, so the padding above and
    // below the rows is part of the range and the last row stays off the edge.
    metrics.content_height =
        metrics.message_top - boxes.scroll.y + list_padding;

    if (has_message) {
        metrics.content_height += body_gap + line;
    }

    return metrics;
}
} // namespace

void ui::editor_host::prepare_character_edit(
    core::game &game, frame &frame, character_state &view,
    core::character_editor_state &editor, data::character &entry) {
    if (!view.expressions_ready) {
        view.expressions_ready =
            game.screens_ui().screen_assets_ready(core::screen::CharacterEdit);
    }

    if (view.synced_character != editor.character_index ||
        view.synced_id != entry.id) {
        game.editors_ui().sync_character(view, entry);
        // The persona box keeps its caret and scroll under one widget id, so
        // opening another character resets them, or they would carry over to
        // the other character's text.
        frame.scrolling().text_reset(widget_key("char-persona"));
        // The page scroll belongs to the character just as much as the persona
        // caret does, so switching characters opens the editor at its top.
        frame.scrolling().scroll_reset(widget_key("char-edit-scroll"));
    }

    character_edit_page::latch_modal_targets(editor, game, view);

    screen_helpers::advance_fade(frame, view.expression_modal);
    screen_helpers::advance_fade(frame, view.terms_modal);
    screen_helpers::advance_fade(frame, view.presets_modal);
    screen_helpers::advance_fade(frame, view.tone_modal);
    screen_helpers::advance_fade(frame, view.delete_modal);
    screen_helpers::advance_fade(frame, view.package_message_modal);

    const bool overlay = overlay_blocking(game);

    const bool blocking =
        overlay || character_edit_page::dialog_blocking(editor, game, view);

    if (blocking) {
        view.gender_open = false;
        view.tts_open = false;
    }
}

void ui::editor_host::draw_character_edit_fields(core::game &game, frame &frame,
                                                 character_state &view,
                                                 data::character &entry) {
    const page_boxes boxes =
        page_panel_boxes(frame, {.gap = list_gap, .padding = list_padding});

    const bool has_message = game.character_editor().message.at(0) != '\0';

    edit_metrics metrics = measure_edit(frame, boxes, boxes.content,
                                        entry.expressions.size(), has_message);

    // A scrollbar lives inside the page panel, so once the content scrolls the
    // rows are measured again at the gutter-free width: fewer grid columns fit,
    // which only grows the content, so the second pass is final.
    rect content{
        .x = boxes.content.x,
        .y = boxes.content.y,
        .w = engine::ui::widget_detail::scroll_content_width(
                 boxes.scroll, metrics.content_height) -
             (list_padding * 2.0F),
        .h = boxes.content.h,
    };

    if (content.w < boxes.content.w) {
        metrics = measure_edit(frame, boxes, content, entry.expressions.size(),
                               has_message);
    }

    if (view.expressions.dragging && view.expressions.touch_drag) {
        frame.pointer().clear_pan();
    }

    const float scroll_offset = frame.scrolling().scroll_area(
        widget_key("char-edit-scroll"), boxes.scroll, metrics.content_height);

    edit_metrics shifted = metrics;
    shifted.name_top -= scroll_offset;
    shifted.color_top -= scroll_offset;
    shifted.gender_top -= scroll_offset;
    shifted.tts_top -= scroll_offset;
    shifted.tone_top -= scroll_offset;
    shifted.presets_top -= scroll_offset;
    shifted.persona_top -= scroll_offset;
    shifted.section_top -= scroll_offset;
    shifted.grid_top -= scroll_offset;
    shifted.message_top -= scroll_offset;

    {
        panel_block panel(frame);

        game.editors_ui().draw_fields(frame, view, entry, content, shifted,
                                      panel);

        game.editors_ui().draw_tone_field(frame, content, shifted);

        game.editors_ui().draw_presets_field(frame, content, shifted);

        character_edit_page::draw_persona_field(game, frame, entry, content,
                                                shifted);

        game.editors_ui().draw_expressions(frame, view, entry, content, shifted,
                                           view.expressions_ready);

        game.editors_ui().draw_edit_message(frame, content, shifted);
    }

    frame.scrolling().scroll_area_end(
        widget_key("char-edit-scroll"), boxes.scroll,
        {.content_height = metrics.content_height, .offset = scroll_offset});
}

void ui::editor_host::draw_character_edit_modals(
    core::game &game, frame &frame, character_state &view,
    core::character_editor_state &editor, bool overlay) {
    if (view.expression_modal.visible()) {
        game.editors_ui().draw_expression_modal(
            frame, view.expression_modal.current,
            editor.expression_modal_open && !overlay);
    }

    if (view.terms_modal.visible()) {
        game.editors_ui().draw_terms_modal(frame, view.terms_modal.current,
                                           editor.terms_modal_open && !overlay);
    }

    if (view.presets_modal.visible()) {
        game.editors_ui().draw_presets_modal(frame, view.presets_modal.current,
                                             editor.presets_modal_open &&
                                                 !overlay);
    }

    if (view.tone_modal.visible()) {
        game.editors_ui().draw_tone_modal(frame, view.tone_modal.current,
                                          editor.tone_modal_open && !overlay);
    }

    game.editors_ui().update_dialogs(frame, view);
}

void ui::editor_host::draw_character_edit() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();

    if (game.character_view() == nullptr) {
        game.character_view_slot() = std::make_unique<character_state>();
    }

    character_state &view = *game.character_view();
    core::character_editor_state &editor = game.character_editor();
    data::character *entry = game.current_character();

    if (entry == nullptr) {
        game.editors_ui().close_presets_modal();
        game.editors_ui().close_tone_modal();

        frame.surfaces().draw().fill(frame.metrics().viewport(),
                                     engine::ui::theme::backdrop);

        game.enter_character_list();

        return;
    }

    frame.surfaces().draw().fill(frame.metrics().viewport(),
                                 engine::ui::theme::backdrop);

    prepare_character_edit(game, frame, view, editor, *entry);

    const bool overlay = overlay_blocking(game);

    const bool blocking =
        overlay || character_edit_page::dialog_blocking(editor, game, view);

    std::optional<input_block> guard;

    if (blocking) {
        guard.emplace(frame);
    }

    character_edit_page::handle_edit_escape(frame, view);

    if (screen_helpers::page_header(
            frame, engine::i18n::tr(engine::i18n::key::characterEdit))) {
        game.editors_ui().close_presets_modal();
        game.editors_ui().close_terms_modal();
        game.editors_ui().close_tone_modal();
        game.screens().set_screen(core::screen::CharacterList);
    }

    if (screen_helpers::draw_header_action(
            frame, widget_key("char-export"),
            engine::i18n::tr(engine::i18n::key::commonExport))) {
        game.open_save_dialog(
            core::dialog_kind::CharacterExport,
            engine::i18n::key::packageFilterCharacter, "manotetecharacter",
            core::package_export_filename(entry->name, entry->id,
                                          data::character_package_extension));
    }

    const page_boxes boxes =
        page_panel_boxes(frame, {.gap = list_gap, .padding = list_padding});

    screen_helpers::page_panel(frame, boxes.panel);

    draw_character_edit_fields(game, frame, view, *entry);

    guard.reset();
    draw_character_edit_modals(game, frame, view, editor, overlay);
}
} // namespace manotete::game::ui
