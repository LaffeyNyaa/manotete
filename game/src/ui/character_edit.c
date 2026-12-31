#include "manotete/game/ui/character_edit.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/package_types.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/character_edit_dialogs.h"
#include "manotete/game/ui/character_edit_expressions.h"
#include "manotete/game/ui/character_edit_fields.h"
#include "manotete/game/ui/character_edit_form.h"
#include "manotete/game/ui/character_edit_page.h"
#include "manotete/game/ui/character_edit_presets.h"
#include "manotete/game/ui/character_edit_presets_modal.h"
#include "manotete/game/ui/character_edit_terms.h"
#include "manotete/game/ui/character_edit_voice.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"

#define LIST_GAP 16.0F
#define LIST_PADDING 16.0F
#define FIRST_ROW_INSET 12.0F
#define ROW_STEP 48.0F
#define SECTION_MARGIN 20.0F
#define SECTION_GAP 4.0F
#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

static mano_character_edit_metrics_t
measure_edit(mano_frame_t *frame, const mano_page_boxes_t *boxes,
             mano_rect_t content, size_t expressions, bool has_message) {
    mano_character_edit_metrics_t metrics = {0};
    metrics.name_top = content.y + FIRST_ROW_INSET;
    metrics.color_top = metrics.name_top + ROW_STEP;
    metrics.gender_top = metrics.color_top + ROW_STEP;
    metrics.tts_top = metrics.gender_top + ROW_STEP;
    metrics.tone_top = metrics.tts_top + ROW_STEP;
    metrics.presets_top = metrics.tone_top + ROW_STEP;
    metrics.persona_top = metrics.presets_top + ROW_STEP;

    metrics.section_top = metrics.persona_top +
                          mano_character_edit_persona_box_height(frame) +
                          SECTION_MARGIN;

    metrics.grid_top =
        metrics.section_top + MANO_CHARACTER_SECTION_HEIGHT + SECTION_GAP;

    const mano_card_grid_style_t style = MANO_DEFAULT_CARD_GRID_STYLE;

    metrics.grid_height =
        mano_cards_measure_grid(content, expressions, true, &style).height;

    metrics.message_top =
        metrics.grid_top + metrics.grid_height + MANO_CHARACTER_BODY_GAP;

    const mano_text_style_t text_style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    const float line = mano_text_engine_line_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), &text_style);

    metrics.content_height =
        metrics.message_top - boxes->scroll.y + LIST_PADDING;

    if (has_message) {
        metrics.content_height += MANO_CHARACTER_BODY_GAP + line;
    }

    return metrics;
}

static void prepare_character_edit(mano_game_t *game, mano_frame_t *frame,
                                   mano_character_state_t *view,
                                   const mano_character_editor_state_t *editor,
                                   const mano_character_t *entry,
                                   bool *blocking) {
    if (!view->expressions_ready) {
        view->expressions_ready = mano_screen_host_screen_assets_ready(
            mano_game_screens_ui(game), MANO_SCREEN_CHARACTER_EDIT);
    }

    if (view->synced_character != editor->character_index ||
        view->synced_id == NULL || entry->id == NULL ||
        strcmp(view->synced_id, entry->id) != 0) {
        mano_character_edit_sync_character(view, entry);
        view->synced_character = editor->character_index;

        mano_scroll_widget_text_reset(mano_frame_scrolling(frame),
                                      mano_widget_key("char-persona", 12U));

        mano_scroll_widget_reset(mano_frame_scrolling(frame),
                                 mano_widget_key("char-edit-scroll", 16U));
    }

    mano_character_edit_latch_modal_targets(game, view);
    mano_character_edit_advance_modals(frame, view);

    *blocking = mano_overlay_blocking(game) ||
                mano_character_edit_dialog_blocking(game, view);

    if (*blocking) {
        view->gender_open = false;
        view->tts_open = false;
    }
}

static void draw_character_edit_fields(mano_game_t *game, mano_frame_t *frame,
                                       mano_character_state_t *view,
                                       mano_character_t *entry) {
    const mano_page_boxes_t boxes = mano_screen_page_panel_boxes(
        frame, (mano_page_insets_t){LIST_GAP, LIST_PADDING});

    const bool has_message =
        mano_game_character_editor(game)->message[0] != '\0';

    mano_character_edit_metrics_t metrics =
        measure_edit(frame, &boxes, boxes.content,
                     mano_character_expression_count(entry), has_message);

    mano_rect_t content = {
        boxes.content.x,
        boxes.content.y,
        mano_scroll_content_width(boxes.scroll, metrics.content_height) -
            (LIST_PADDING * 2.0F),
        boxes.content.h,
    };

    if (content.w < boxes.content.w) {
        metrics =
            measure_edit(frame, &boxes, content,
                         mano_character_expression_count(entry), has_message);
    }

    if (view->expressions.dragging && view->expressions.touch_drag) {
        mano_pointer_input_clear_pan(mano_frame_pointer(frame));
    }

    const mano_widget_id_t scroll_id = mano_widget_key("char-edit-scroll", 16U);

    const float offset =
        mano_scroll_widget_area(mano_frame_scrolling(frame), scroll_id,
                                boxes.scroll, metrics.content_height);

    mano_character_edit_metrics_t shifted = metrics;
    shifted.name_top -= offset;
    shifted.color_top -= offset;
    shifted.gender_top -= offset;
    shifted.tts_top -= offset;
    shifted.tone_top -= offset;
    shifted.presets_top -= offset;
    shifted.persona_top -= offset;
    shifted.section_top -= offset;
    shifted.grid_top -= offset;
    shifted.message_top -= offset;

    mano_panel_block_t *panel = mano_panel_block_create(frame);

    mano_character_edit_draw_fields(game, frame, view, entry, content, &shifted,
                                    panel);

    const mano_row_boxes_t tone_row = mano_form_split_row(
        content, shifted.tone_top, (mano_row_share_t){0.0F});

    mano_character_edit_draw_tone_field(game, frame, tone_row.label,
                                        tone_row.control, shifted.tone_top);

    mano_character_edit_draw_presets_field(game, frame, content, &shifted);

    mano_character_edit_draw_persona_field(game, frame, view, entry, content,
                                           &shifted);

    mano_character_edit_draw_expressions(game, frame, view, entry, content,
                                         &shifted, view->expressions_ready);

    mano_character_edit_draw_edit_message(game, frame, content,
                                          shifted.message_top);

    mano_panel_block_destroy(panel);

    const mano_scroll_view_t scroll_view = {metrics.content_height, offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id,
                                boxes.scroll, scroll_view, 1.0F);
}

static void draw_character_edit_modals(mano_game_t *game, mano_frame_t *frame,
                                       mano_character_state_t *view,
                                       bool overlay) {
    const mano_character_editor_state_t *editor =
        mano_game_character_editor(game);

    const bool interactive = !overlay;

    if (mano_fade_visible(&view->expression_modal)) {
        mano_character_edit_draw_expression_modal(
            game, frame, mano_fade_alpha(&view->expression_modal),
            interactive && editor->expression_modal_open);
    }

    if (mano_fade_visible(&view->terms_modal)) {
        mano_character_edit_draw_terms_modal(
            game, frame, mano_fade_alpha(&view->terms_modal),
            interactive && editor->terms_modal_open);
    }

    if (mano_fade_visible(&view->presets_modal)) {
        mano_character_edit_draw_presets_modal(
            game, frame, mano_fade_alpha(&view->presets_modal),
            interactive && editor->presets_modal_open);
    }

    if (mano_fade_visible(&view->tone_modal)) {
        mano_character_edit_draw_tone_modal(
            game, frame, mano_fade_alpha(&view->tone_modal),
            interactive && editor->tone_modal_open);
    }

    mano_character_edit_update_dialogs(game, frame, view);
}

void mano_character_edit_host_draw(mano_game_t *game) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    mano_character_editor_state_t *editor = mano_game_character_editor(game);
    mano_character_t *entry = mano_game_current_character(game);

    if (entry == NULL) {
        mano_character_edit_close_presets_modal(game);
        mano_character_edit_close_tone_modal(game);

        const mano_rect_t viewport =
            mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)), viewport,
            mano_theme_backdrop);

        mano_game_set_screen(game, MANO_SCREEN_CHARACTER_LIST);
        return;
    }

    if (mano_game_character_view(game) == NULL) {
        mano_character_state_t *view = calloc(1U, sizeof(*view));

        if (view == NULL) {
            return;
        }

        mano_character_state_init(view);
        *mano_game_character_view_slot(game) = view;
    }

    mano_character_state_t *view = mano_game_character_view(game);

    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    mano_draw_list_fill(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                        viewport, mano_theme_backdrop);

    bool blocking = false;
    prepare_character_edit(game, frame, view, editor, entry, &blocking);
    const bool overlay = mano_overlay_blocking(game);
    blocking = overlay || mano_character_edit_dialog_blocking(game, view);

    mano_input_block_t *guard =
        blocking ? mano_input_block_create(frame) : NULL;

    mano_character_edit_handle_escape(frame, view);
    const char *title = TR("characterEdit");

    if (mano_screen_page_header(
            frame, title, title != NULL ? strlen(title) : 0U, true, 1.0F)) {
        mano_character_edit_close_presets_modal(game);
        mano_character_edit_close_terms_modal(game);
        mano_character_edit_close_tone_modal(game);
        mano_game_set_screen(game, MANO_SCREEN_CHARACTER_LIST);
    }

    const char *export = TR("commonExport");

    if (mano_screen_draw_header_action(
            frame, mano_widget_key("char-export", 11U), export,
            export != NULL ? strlen(export) : 0U)) {
        const char *name = entry->name != NULL ? entry->name : "";
        const char *id = entry->id != NULL ? entry->id : "";

        const mano_text_result_t filename = mano_game_package_export_filename(
            name, id, MANO_CHARACTER_PACKAGE_EXTENSION);

        if (filename.status == MANO_OK && filename.text != NULL) {
            mano_dialog_host_open_save_dialog(
                mano_game_dialogs(game), MANO_DIALOG_KIND_CHARACTER_EXPORT,
                "packageFilterCharacter", sizeof("packageFilterCharacter") - 1U,
                "manotetecharacter", sizeof("manotetecharacter") - 1U,
                filename.text, strlen(filename.text));
        }

        free(filename.text);
    }

    const mano_page_boxes_t boxes = mano_screen_page_panel_boxes(
        frame, (mano_page_insets_t){LIST_GAP, LIST_PADDING});

    mano_screen_page_panel(frame, boxes.panel);
    draw_character_edit_fields(game, frame, view, entry);
    mano_input_block_destroy(guard);
    draw_character_edit_modals(game, frame, view, overlay);
}
