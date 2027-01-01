#include "manotete/game/ui/character_edit_expressions.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/card_grid_drawer.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/character_edit_expressions_modal.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/thumbnail_reveal.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

void mano_character_edit_draw_expression_modal(const mano_game_t *game,
                                               const mano_frame_t *frame,
                                               float opacity,
                                               bool interactive) {
    mano_character_editor_state_t *editor = mano_game_character_editor(game);

    const mano_character_expression_modal_layout_t metrics =
        mano_character_edit_expression_modal_measure(
            frame, editor->message[0] != '\0');

    const float alpha = mano_modal_alpha(opacity);

    const char *title =
        editor->expression_is_new ? TR("expressionNew") : TR("expressionEdit");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){MANO_CHARACTER_EXPRESSION_PANEL_WIDTH,
                              metrics.list.height, MANO_SCREEN_PAGE_PADDING_Y},
        title, title != NULL ? strlen(title) : 0U, opacity,
        interactive && alpha >= 1.0F);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t content = mano_dialog_window_content(shell);
    const float footer_top = content.y + metrics.list.footer_top;

    const mano_rect_t view = {content.x, content.y, content.w,
                              footer_top > content.y ? footer_top - content.y
                                                     : 0.0F};

    const mano_widget_id_t scroll_id =
        mano_widget_key("expression-scroll", sizeof("expression-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, view, metrics.list.list_height);

    const float track_width =
        mano_scroll_content_width(view, metrics.list.list_height);

    const float row_top = content.y + 8.0F - offset;

    const mano_character_name_preview_row_t row = {track_width, row_top};

    mano_character_edit_expression_modal_draw_name_and_preview(
        game, frame, content, &row, alpha);

    const float preview_bottom = row_top + MANO_ROW_HEIGHT +
                                 MANO_CHARACTER_BODY_GAP +
                                 MANO_CHARACTER_EXPRESSION_PREVIEW_HEIGHT;

    mano_character_edit_expression_modal_draw_controls(
        game, frame, content, track_width, preview_bottom, &metrics, alpha);

    const mano_scroll_view_t scroll_view = {metrics.list.list_height, offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, view,
                                scroll_view, alpha);

    mano_character_edit_expression_modal_draw_footer(
        game, frame, content, footer_top, alpha,
        mano_dialog_window_ready(shell));

    mano_dialog_window_destroy(shell);
}

void mano_character_edit_draw_expressions(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_character_state_t *view, mano_character_t *entry,
    mano_rect_t content, const mano_character_edit_metrics_t *metrics,
    bool assets_ready) {
    const char *section = TR("characterExpressions");

    mano_form_section_title(frame, content, metrics->section_top, section,
                            section != NULL ? strlen(section) : 0U);

    const mano_rect_t grid_area = {content.x, metrics->grid_top, content.w,
                                   metrics->grid_height};

    const float reveal = mano_advance_thumbnail_reveal(
        frame, &view->expressions_fade, assets_ready, true);

    if (!assets_ready) {
        const mano_text_style_t style = mano_make_text_style(
            MANO_THEME_BODY_SIZE, mano_theme_body_text, MANO_TEXT_ALIGN_LEFT,
            0.0F, MANO_FONT_FACE_BODY);

        const float line = mano_text_engine_line_height(
            mano_surface_painter_text(mano_frame_surfaces(frame)), &style);

        const char *loading = TR("loadingTitle");

        mano_screen_label(frame,
                          (mano_rect_t){grid_area.x + 24.0F,
                                        grid_area.y + 24.0F,
                                        grid_area.w - 48.0F, line},
                          loading, loading != NULL ? strlen(loading) : 0U, 18,
                          mano_theme_secondary, MANO_TEXT_ALIGN_CENTER);

        return;
    }

    const size_t count = mano_character_expression_count(entry);
    mano_card_view_t *cards = calloc(count > 0U ? count : 1U, sizeof(*cards));

    if (cards == NULL) {
        return;
    }

    for (size_t index = 0U; index < count; ++index) {
        const mano_expression_t *item =
            mano_character_expression_const_at(entry, index);

        const char *sprite =
            item != NULL && item->sprite != NULL ? item->sprite : "";

        const mano_texture_id_t texture =
            sprite[0] == '\0' ? MANO_TEXTURE_NONE
                              : mano_game_resolve_texture(game, sprite);

        const mano_pixel_size_t size =
            texture == MANO_TEXTURE_NONE
                ? (mano_pixel_size_t){0, 0}

                : mano_renderer_texture_size(mano_game_gpu(game), texture);

        mano_card_view_t card = mano_card_view_defaults();

        card.name = item != NULL && item->name != NULL ? item->name : "";
        card.name_size = strlen(card.name);
        card.image = texture;

        card.image_aspect = size.width > 0 && size.height > 0
                                ? (float)size.width / (float)size.height
                                : 1.0F;

        card.fit = MANO_CARD_FIT_CONTAIN;
        card.deletable = true;

        cards[index] = card;
    }

    const char *plus = TR("expressionNew");
    const mano_card_grid_style_t style = MANO_DEFAULT_CARD_GRID_STYLE;

    const mano_card_grid_result_t result = mano_cards_draw_grid(
        frame, "expr-card", 9U, grid_area, cards, count, plus,
        plus != NULL ? strlen(plus) : 0U, &style, &view->expressions, reveal);

    free(cards);

    if (result.has_moved_from && result.has_moved_to) {
        mano_character_expression_move(entry, result.moved_from,
                                       result.moved_to);

        (void)mano_store_character_save(mano_game_data(game), entry);
    }

    if (result.has_deleted) {
        *mano_game_delete_confirm_open(game) = true;
        *mano_game_delete_type(game) = MANO_DELETE_KIND_EXPRESSION;
        *mano_game_delete_index(game) = result.deleted;
    }

    if (result.plus_pressed) {
        mano_character_edit_expression_modal_open(game, view, true, 0U);
    } else if (result.has_pressed) {
        mano_character_edit_expression_modal_open(game, view, false,
                                                  result.pressed);
    }
}
