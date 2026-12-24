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
struct character_edit_local {

    static void draw_persona_field(core::game &game, frame &frame,
                                   data::character &entry, const rect &content,
                                   const edit_metrics &metrics);

    static bool dialog_blocking(core::character_editor_state &editor,
                                core::game &game, const character_state &view);

    static void handle_edit_escape(frame &frame, character_state &view);

    static void latch_modal_targets(const core::character_editor_state &editor,
                                    const core::game &game,
                                    character_state &view);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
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

constexpr int persona_box_lines = 7;
constexpr std::size_t persona_capacity = 8192;

/// The fixed height of the persona editor: exactly `persona_box_lines` wrapped
/// rows of the body font the shared editor paints, so a text that fits that
/// many rows needs no scrolling.
/// @param frame Current UI frame whose surface draws the widgets.
/// @return Computed value in the units of the surrounding layout.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
float persona_box_height(const frame &frame) {
    engine::ui::text_style style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text,
        engine::ui::text_align::Left);

    style.wrap = true;

    const float line = frame.surfaces().text().line_height(style);

    return (2.0F * engine::ui::text_box_padding_y) +
           (static_cast<float>(persona_box_lines) * line) +
           (static_cast<float>(persona_box_lines - 1) * style.line_gap);
}

/// Draws the persona row: the localized label left and the fixed height
/// editor box bound to the character right, saving on every edit like the
/// other directly bound fields.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param entry Single element of the caller's collection, read only.
/// @param content Inner content rectangle, excluding panel padding.
/// @param metrics Read-only edit_metrics borrowed for the call.
void character_edit_local::draw_persona_field(core::game &game, frame &frame,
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

edit_metrics measure_edit(const frame &frame, const page_boxes &boxes,
                          const rect &content, std::size_t expressions,
                          bool has_message) {
    edit_metrics metrics;

    metrics.name_top = content.y + first_row_inset;
    metrics.color_top = metrics.name_top + row_step;
    metrics.gender_top = metrics.color_top + row_step;
    metrics.tts_top = metrics.gender_top + row_step;
    metrics.presets_top = metrics.tts_top + row_step;
    metrics.persona_top = metrics.presets_top + row_step;

    metrics.section_top =
        metrics.persona_top + persona_box_height(frame) + section_margin;

    metrics.grid_top = metrics.section_top + section_height + section_gap;
    metrics.grid_height = measure_card_grid(content, expressions, true).height;
    metrics.voice_top = metrics.grid_top + metrics.grid_height + body_gap;
    metrics.fish_id_top = metrics.voice_top + row_step;

    const engine::ui::text_style style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text);

    const float line = frame.surfaces().text().line_height(style);

    // The scroll area measures from its own top edge, so the padding above and
    // below the rows is part of the range and the last row stays off the edge.
    metrics.content_height = metrics.fish_id_top + engine::ui::row_height -
                             boxes.scroll.y + list_padding;

    if (has_message) {
        metrics.content_height += body_gap + line;
    }

    return metrics;
}

/// Freezes each dialog's fade target from this frame's open flags.
/// @param editor Editor state owning the current selection.
/// @param game Game services supplying state, settings and engine handles.
/// @param view View state read and updated for this frame.
void character_edit_local::latch_modal_targets(
    const core::character_editor_state &editor, const core::game &game,
    character_state &view) {
    view.expression_modal.sync(editor.expression_modal_open);
    view.terms_modal.sync(editor.terms_modal_open);
    view.presets_modal.sync(editor.presets_modal_open);
    view.delete_modal.sync(game.delete_confirm_open());

    view.package_message_modal.sync(game.packages().active_modal() ==
                                    core::package_modal::Message);
}

/// Whether any dialog still holds this screen's input: open, or fading out.
/// @param editor Editor state owning the current selection.
/// @param game Game services supplying state, settings and engine handles.
/// @param view Read-only view state consulted for this frame.
/// @return True when the operation succeeded; false on refusal or failure.
bool character_edit_local::dialog_blocking(core::character_editor_state &editor,
                                           core::game &game,
                                           const character_state &view) {
    const bool fading =
        view.expression_modal.visible() || view.terms_modal.visible() ||
        view.presets_modal.visible() || view.delete_modal.visible() ||
        view.package_message_modal.visible();

    return editor.expression_modal_open || editor.terms_modal_open ||
           editor.presets_modal_open || game.delete_confirm_open() ||
           game.packages().active_modal() != core::package_modal::None ||
           fading;
}

/// Escape leaves a focused field first, then the open dropdowns.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param view View state read and updated for this frame.
void character_edit_local::handle_edit_escape(frame &frame,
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

    character_edit_local::latch_modal_targets(editor, game, view);

    screen_helpers::advance_fade(frame, view.expression_modal);
    screen_helpers::advance_fade(frame, view.terms_modal);
    screen_helpers::advance_fade(frame, view.presets_modal);
    screen_helpers::advance_fade(frame, view.delete_modal);
    screen_helpers::advance_fade(frame, view.package_message_modal);

    const bool overlay = overlay_blocking(game);

    const bool blocking =
        overlay || character_edit_local::dialog_blocking(editor, game, view);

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
    shifted.presets_top -= scroll_offset;
    shifted.persona_top -= scroll_offset;
    shifted.section_top -= scroll_offset;
    shifted.grid_top -= scroll_offset;
    shifted.voice_top -= scroll_offset;
    shifted.fish_id_top -= scroll_offset;

    {
        panel_block panel(frame);

        game.editors_ui().draw_fields(frame, view, entry, content, shifted,
                                      panel);

        game.editors_ui().draw_presets_field(frame, content, shifted);

        character_edit_local::draw_persona_field(game, frame, entry, content,
                                                 shifted);

        game.editors_ui().draw_fish_voice(frame, entry, content, shifted);

        game.editors_ui().draw_expressions(frame, view, entry, content, shifted,
                                           view.expressions_ready);

        game.editors_ui().draw_voice_sample(frame, entry, content, shifted);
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
        overlay || character_edit_local::dialog_blocking(editor, game, view);

    std::optional<input_block> guard;

    if (blocking) {
        guard.emplace(frame);
    }

    character_edit_local::handle_edit_escape(frame, view);

    if (screen_helpers::page_header(
            frame, engine::i18n::tr(engine::i18n::key::characterEdit))) {
        game.editors_ui().close_presets_modal();
        game.editors_ui().close_terms_modal();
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
