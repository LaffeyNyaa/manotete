#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_list_page.h"

static void mano_script_list_draw_rows(const mano_game_t *game,
                                       const mano_frame_t *frame,
                                       mano_rect_t content) {
    const mano_script_list_t *scripts =
        mano_store_scripts(mano_game_data(game));

    if (scripts == NULL || scripts->count == 0) {
        const char *empty =
            mano_locale_tr(mano_locale_instance(), "scriptListEmpty", 15);

        const mano_rect_t box = {content.x, content.y, content.w,
                                 MANO_SCRIPT_LIST_EMPTY_LINE};

        const mano_text_style_t style = mano_make_text_style(
            MANO_THEME_BODY_SIZE, mano_theme_secondary, MANO_TEXT_ALIGN_LEFT,
            MANO_SCRIPT_LIST_EMPTY_LINE, MANO_FONT_FACE_BODY);

        mano_surface_painter_draw_text(mano_frame_surfaces(frame), box, empty,
                                       strlen(empty), &style);

        return;
    }

    const float step = MANO_SCRIPT_LIST_ROW_HEIGHT + MANO_SCRIPT_LIST_ROW_GAP;

    const float content_height =
        ((float)scripts->count * step) - MANO_SCRIPT_LIST_ROW_GAP;

    const float rows_width = mano_scroll_content_width(content, content_height);

    const mano_widget_id_t rows_id =
        mano_widget_key("script-rows", sizeof("script-rows") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), rows_id, content, content_height);

    for (size_t index = 0; index < scripts->count; ++index) {
        const mano_rect_t row = {
            content.x,
            content.y + 1.0F - offset + ((float)index * step),
            rows_width,
            MANO_SCRIPT_LIST_ROW_HEIGHT,
        };

        if (mano_rect_bottom(row) < content.y ||
            row.y > mano_rect_bottom(content)) {
            continue;
        }

        const bool selected =
            index == mano_game_script_editor_const(game)->script_index;

        const char *name = scripts->items[index].name;

        if (mano_script_list_page_draw_script_row(
                frame, mano_widget_key("script-row", index), row, name,
                selected)) {
            mano_game_script_editor(game)->script_index = index;
        }
    }

    const mano_scroll_view_t view = {content_height, offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), rows_id, content,
                                view, 1.0F);
}

static void mano_script_list_draw_modals(const mano_script_editor_host_t *host,
                                         const mano_frame_t *frame,
                                         const mano_script_state_t *state) {
    const bool blocked = mano_focus_state_blocked(mano_frame_focus(frame));

    mano_script_editor_host_draw_delete(
        host, frame, state,
        !blocked && mano_script_state_delete_modal(state)->target > 0.0F);

    mano_script_editor_host_draw_script_message(
        host, frame,
        !blocked && mano_script_state_message_modal(state)->target > 0.0F);

    if (mano_fade_alive(mano_script_state_create_modal(state))) {
        mano_script_editor_host_draw_create(
            host, frame, state, mano_script_state_create_modal(state)->current,
            !blocked &&
                mano_fade_revealed(mano_script_state_create_modal(state)));
    }

    if (mano_fade_alive(mano_script_state_rename_modal(state))) {
        mano_script_editor_host_draw_rename(
            host, frame, state, mano_script_state_rename_modal(state)->current,
            !blocked &&
                mano_fade_revealed(mano_script_state_rename_modal(state)));
    }

    mano_screen_advance_fade(frame, mano_script_state_create_modal(state));
    mano_screen_advance_fade(frame, mano_script_state_rename_modal(state));
}

void mano_script_editor_host_draw_script_list(
    const mano_script_editor_host_t *host) {
    mano_game_t *game = mano_script_editor_host_owner(host);
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));

    if (mano_game_script_view(game) == NULL) {
        mano_script_state_t *state = calloc(1U, sizeof(*state));

        if (state == NULL) {
            return;
        }

        mano_script_state_reset(state);
        mano_game_set_script_view(game, state);
    }

    mano_script_state_t *state = mano_game_script_view(game);

    const bool modal_open =
        mano_fade_alive(mano_script_state_delete_modal(state)) ||
        mano_fade_alive(mano_script_state_message_modal(state)) ||
        mano_fade_alive(mano_script_state_create_modal(state)) ||
        mano_fade_alive(mano_script_state_rename_modal(state));

    if (!modal_open && mano_focus_state_interactive(mano_frame_focus(frame)) &&
        mano_screen_consume_escape(frame)) {
        (void)mano_script_editor_host_escape(host);
    }

    mano_draw_list_fill(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame)),
        mano_theme_backdrop);

    mano_input_block_t *guard = NULL;

    if (modal_open) {
        guard = mano_input_block_create(frame);
    }

    const char *title =
        mano_locale_tr(mano_locale_instance(), "scriptListTitle", 15);

    if (mano_screen_page_header(frame, title, strlen(title), true, 1.0F)) {
        (void)mano_script_editor_host_escape(host);
    }

    mano_rect_t panel =
        mano_screen_page_body(frame, MANO_SCRIPT_LIST_PANEL_GAP);

    panel.h -= MANO_SCRIPT_LIST_ACTIONS_HEIGHT + MANO_SCRIPT_LIST_ACTIONS_GAP;
    mano_screen_page_panel(frame, panel);

    mano_script_list_draw_rows(
        game, frame,
        mano_rect_inset_uniform(panel, MANO_SCRIPT_LIST_PANEL_PADDING));

    mano_script_list_page_clamp_selection(game);
    mano_script_list_page_draw_actions(game, frame, state);

    mano_input_block_destroy(guard);
    mano_script_list_draw_modals(host, frame, state);
}
