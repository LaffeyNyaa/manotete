#include "manotete/game/ui/map_edit_overlays.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/editor/editor_types.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/cards_dialog.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/map_music.h"
#include "manotete/game/ui/map_scene_menu.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/ui_text.h"

#define FLOOR_ARROW_TOP 9.0F
#define FLOOR_ARROW_RIGHT 14.0F
#define FLOOR_ARROW_SIZE 18.0F
#define MENU_WIDTH 192.0F
#define MENU_PADDING 6.0F
#define MENU_ITEM_HEIGHT 38.0F
#define MENU_ITEM_GAP 6.0F
#define MENU_BORDER 1.0F
#define MENU_BODY ((MENU_PADDING * 2.0F) + (MENU_BORDER * 2.0F))
#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

void mano_map_edit_draw_floor_dropdown(const mano_frame_t *frame,
                                       mano_map_editor_state_t *editor,
                                       mano_map_state_t *view,
                                       const mano_map_layout_t *layout,
                                       bool assets_ready, const float *floors,
                                       size_t floor_count) {
    if (!assets_ready) {
        view->floor_open = false;
        return;
    }

    const mano_rect_t box = mano_map_floor_overlay_box(layout->canvas_inner);
    const mano_widget_id_t id = mano_widget_key("dd-floor", 8);
    mano_widget_state_t *state = mano_frame_state(frame, id);

    if (mano_widget_pressable(frame, id, box, state, true)) {
        view->floor_open = !view->floor_open;
    }

    const mano_color_t face = mano_widget_with_state(
        mano_color_rgb(0x0B0B10U, 255U), mano_theme_control_hover,
        mano_color_rgb(0x0D0D12U, 255U), state->hover, state->press);

    const mano_color_t line = mano_widget_with_state(
        mano_theme_border_strong, mano_theme_border_hover,
        mano_theme_border_press, state->hover, state->press);

    const mano_corners_t radius =
        mano_uniform_corners(MANO_THEME_CONTROL_RADIUS);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill_rounded(draw, box, face, radius);
    mano_draw_list_stroke(draw, box, line, radius, MANO_THEME_STROKE);

    size_t selected = 0U;

    for (size_t index = 0U; index < floor_count; ++index) {
        if (editor->has_floor_y &&
            fabsf(floors[index] - editor->floor_y) < 0.01F) {
            selected = index;
        }
    }

    if (floor_count > 0U) {
        const mano_text_result_t shown = mano_floor_label(floors[selected]);

        if (shown.status == MANO_OK && shown.text != NULL) {
            mano_screen_label(frame, box, shown.text, strlen(shown.text),
                              MANO_THEME_BODY_SIZE, mano_theme_body_text,
                              MANO_TEXT_ALIGN_CENTER);
        }

        free(shown.text);
    }

    const char *glyph = "\xE2\x96\xBC";

    const mano_text_style_t glyph_style = mano_make_text_style(
        MANO_THEME_BODY_SIZE, mano_theme_secondary, MANO_TEXT_ALIGN_CENTER,
        FLOOR_ARROW_SIZE, MANO_FONT_FACE_BODY);

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          draw, glyph, strlen(glyph),
                          (mano_rect_t){.x = mano_rect_right(box) -
                                             FLOOR_ARROW_RIGHT -
                                             FLOOR_ARROW_SIZE,
                                        .y = box.y + FLOOR_ARROW_TOP,
                                        .w = FLOOR_ARROW_SIZE,
                                        .h = FLOOR_ARROW_SIZE},
                          &glyph_style);

    if (floor_count == 0U) {
        view->floor_open = false;
        return;
    }

    // The editor keeps floors in ascending order; the list presents the
    // highest storey first, so a shown index mirrors the data array.
    char **options = calloc(floor_count, sizeof(*options));

    if (options == NULL) {
        view->floor_open = false;
        return;
    }

    for (size_t shown = 0U; shown < floor_count; ++shown) {
        const size_t index = floor_count - 1U - shown;
        const mano_text_result_t label = mano_floor_label(floors[index]);

        if (label.status == MANO_OK && label.text != NULL) {
            options[shown] = label.text;
        } else {
            free(label.text);
            options[shown] = mano_ui_text_duplicate("", 0U);
        }

        if (options[shown] == NULL) {
            for (size_t other = 0U; other < floor_count; ++other) {
                free(options[other]);
            }

            free(options);
            view->floor_open = false;
            return;
        }
    }

    const size_t shown_selected = floor_count - 1U - selected;

    mano_dropdown_state_t state_choice = {
        .open = view->floor_open,
        .has_selected = true,
        .selected = shown_selected,
    };

    const int picked = mano_form_dropdown_animated(
        frame, id, box, (const char *const *)options, floor_count,
        &state_choice, 1.0F);

    view->floor_open = state_choice.open;

    if (picked >= 0 && (size_t)picked < floor_count) {
        editor->has_floor_y = true;
        editor->floor_y = floors[floor_count - 1U - (size_t)picked];
    }

    for (size_t index = 0U; index < floor_count; ++index) {
        free(options[index]);
    }

    free(options);
}

void mano_map_edit_draw_coordinates(const mano_frame_t *frame,
                                    const mano_map_layout_t *layout,
                                    const mano_map_editor_state_t *editor,
                                    float unit, bool assets_ready) {
    if (!assets_ready) {
        return;
    }

    const mano_point_t mouse =
        mano_pointer_input_mouse(mano_frame_pointer(frame));

    const double x =
        (double)((mouse.x - layout->canvas_inner.x - editor->pan_x) / unit);

    const double z = (double)(-(mouse.y - layout->canvas_inner.y -
                                editor->pan_y - MANO_EDITOR_MAP_TOP) /
                              unit);

    char x_text[32];
    char z_text[32];
    (void)snprintf(x_text, sizeof(x_text), "%.2f", x);
    (void)snprintf(z_text, sizeof(z_text), "%.2f", z);

    const mano_text_result_t rendered = mano_locale_format(
        mano_locale_instance(), "mapCoordinates", x_text, z_text);

    if (rendered.status != MANO_OK || rendered.text == NULL) {
        return;
    }

    const mano_rect_t readout =
        mano_map_coordinates_overlay_box(layout->canvas_inner);

    const mano_text_style_t style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE, mano_theme_secondary, MANO_TEXT_ALIGN_RIGHT,
        MANO_MAP_COORDINATES_HEIGHT, MANO_FONT_FACE_BODY);

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          rendered.text, strlen(rendered.text), readout,
                          &style);

    free(rendered.text);
}

void mano_map_edit_draw_context_menu(const mano_game_t *game,
                                     const mano_frame_t *frame,
                                     mano_map_editor_state_t *editor,
                                     const mano_map_state_t *view,
                                     mano_map_t *map_data,
                                     const mano_map_layout_t *layout) {
    if (!editor->context_menu_open && !mano_fade_visible(&view->context_menu)) {
        return;
    }

    const bool has_delete = editor->has_context_scene_index;

    const float menu_height =
        MENU_BODY + MENU_ITEM_HEIGHT +
        (has_delete ? MENU_ITEM_GAP + MENU_ITEM_HEIGHT : 0.0F);

    const float menu_left =
        fmaxf(0.0F, fminf(editor->context_menu_x,
                          fmaxf(layout->canvas_inner.w - MENU_WIDTH, 0.0F)));

    const float menu_top =
        fmaxf(0.0F, fminf(editor->context_menu_y,
                          fmaxf(layout->canvas_inner.h - menu_height, 0.0F)));

    const mano_rect_t box = {.x = layout->canvas_inner.x + menu_left,
                             .y = layout->canvas_inner.y + menu_top,
                             .w = MENU_WIDTH,
                             .h = menu_height};

    const mano_point_t mouse =
        mano_pointer_input_mouse(mano_frame_pointer(frame));

    if (editor->context_menu_open &&
        mano_pointer_input_buttons(mano_frame_pointer(frame)).pressed &&
        !mano_rect_contains(box, mouse.x, mouse.y)) {
        editor->context_menu_open = false;
    }

    if (!editor->context_menu_open && !mano_fade_visible(&view->context_menu)) {
        return;
    }

    const bool open = editor->context_menu_open;
    const float opacity = view->context_menu.current;

    const mano_rect_t new_item = {
        .x = box.x + MENU_PADDING + MENU_BORDER,
        .y = box.y + MENU_PADDING + MENU_BORDER,
        .w = MENU_WIDTH - ((MENU_PADDING + MENU_BORDER) * 2.0F),
        .h = MENU_ITEM_HEIGHT,
    };

    const mano_rect_t delete_item = {
        .x = new_item.x,
        .y = new_item.y + MENU_ITEM_HEIGHT + MENU_ITEM_GAP,
        .w = new_item.w,
        .h = MENU_ITEM_HEIGHT,
    };

    mano_input_block_t *guard = open ? NULL : mano_input_block_create(frame);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    const mano_corners_t radius =
        mano_uniform_corners(MANO_THEME_CONTROL_RADIUS);

    mano_draw_list_fill_rounded(
        draw, box, mano_color_scaled_alpha(mano_theme_dialog, opacity), radius);

    mano_draw_list_stroke(
        draw, box, mano_color_scaled_alpha(mano_theme_border_strong, opacity),
        radius, MANO_THEME_STROKE);

    const char *add = TR("mapNewScene");

    if (mano_map_scene_menu_item(frame, mano_widget_key("menu-new-scene", 14),
                                 new_item, add, strlen(add), opacity)) {
        mano_map_scene_menu_add_scene(game, map_data, editor);
    }

    if (has_delete) {
        const char *del = TR("mapDeleteScene");

        if (mano_map_scene_menu_item(
                frame,
                mano_widget_key("menu-delete-scene",
                                sizeof("menu-delete-scene") - 1U),
                delete_item, del, strlen(del), opacity)) {
            mano_map_scene_menu_open_delete(game, editor);
        }
    }

    mano_input_block_destroy(guard);
}

void mano_map_edit_draw_modals(const mano_game_t *game,
                               const mano_frame_t *frame,
                               mano_map_state_t *view) {
    if (mano_fade_visible(&view->music_modal)) {
        mano_map_music_draw_modal(game, frame, view);
    }

    const bool delete_open = *mano_game_delete_confirm_open(game);

    if (delete_open || mano_fade_visible(&view->delete_modal)) {
        char text[MANO_GAME_MESSAGE_CAPACITY];

        if (!mano_cards_dialog_delete_confirm_text(game, text, sizeof(text))) {
            const char *fallback = TR("dialogDeleteTitle");
            snprintf(text, sizeof(text), "%s", fallback);
        }

        const mano_card_dialog_action_t action = mano_cards_draw_delete_modal(
            frame, view->delete_modal.current, delete_open, text, strlen(text));

        if (delete_open) {
            if (action == MANO_CARD_DIALOG_ACTION_CONFIRM) {
                mano_game_execute_delete(game);
                *mano_game_delete_confirm_open(game) = false;
            } else if (action == MANO_CARD_DIALOG_ACTION_CANCEL) {
                *mano_game_delete_confirm_open(game) = false;
            }
        }
    }

    const bool message_open =
        mano_package_flow_active_modal(mano_game_packages(game)) ==
        MANO_PACKAGE_MODAL_MESSAGE;

    if (message_open) {
        char **message = mano_package_flow_message(mano_game_packages(game));

        const char *stored =
            message != NULL && *message != NULL ? *message : "";

        snprintf(view->package_message_text, sizeof(view->package_message_text),
                 "%s", stored);
    }

    if (message_open || mano_fade_visible(&view->package_message_modal)) {
        const char *title = TR("dialogExportTitle");

        const mano_card_dialog_action_t action = mano_cards_draw_message_modal(
            frame, view->package_message_modal.current, message_open, title,
            strlen(title), view->package_message_text,
            strlen(view->package_message_text));

        if (message_open &&
            mano_form_dialog_confirmed(
                frame, action == MANO_CARD_DIALOG_ACTION_CONFIRM)) {
            mano_package_flow_set_active_modal(mano_game_packages(game),
                                               MANO_PACKAGE_MODAL_NONE);
        }
    }

    if (mano_fade_released(&view->package_message_modal)) {
        view->package_message_text[0] = '\0';
    }
}
