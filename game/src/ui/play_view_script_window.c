#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_script_list_row.h"
#include "manotete/game/ui/play_script_panel.h"
#include "manotete/game/ui/play_script_panel_gate.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

#define MANO_PLAY_SCRIPT_WINDOW_WIDTH 880.0F
#define MANO_PLAY_SCRIPT_WINDOW_HEIGHT 620.0F
#define MANO_PLAY_SCRIPT_WINDOW_MARGIN 24.0F
#define MANO_PLAY_SCRIPT_LIST_SHARE 0.4F
#define MANO_PLAY_SCRIPT_FOOTER_GAP 16.0F
#define MANO_PLAY_SCRIPT_TOP_GAP 14.0F

static mano_play_script_window_boxes_t play_script_boxes_for(mano_rect_t area) {
    const mano_rect_t footer = {
        area.x,
        mano_rect_bottom(area) - MANO_THEME_MODAL_FOOTER_HEIGHT,
        area.w,
        MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    const float body_top = area.y + MANO_PLAY_SCRIPT_TOP_GAP;

    const mano_rect_t body = {
        area.x,
        body_top,
        area.w,
        fmaxf(0.0F, footer.y - MANO_PLAY_SCRIPT_FOOTER_GAP - body_top),
    };

    const float list_width = body.w * MANO_PLAY_SCRIPT_LIST_SHARE;
    const float buttons_y = mano_rect_bottom(body) - MANO_ROW_HEIGHT;

    const mano_rect_t list_box = {
        body.x,
        body.y,
        list_width,
        fmaxf(0.0F, buttons_y - MANO_PLAY_SCRIPT_FOOTER_GAP - body.y),
    };

    const mano_rect_t pane = {
        mano_rect_right(list_box) + MANO_PLAY_SCRIPT_PANE_GAP,
        body.y,
        fmaxf(0.0F, mano_rect_right(body) - mano_rect_right(list_box) -
                        MANO_PLAY_SCRIPT_PANE_GAP),
        body.h,
    };

    return (mano_play_script_window_boxes_t){
        .list_box = list_box,
        .pane = pane,
        .footer = footer,
        .buttons_y = buttons_y,
    };
}

static const mano_play_script_entry_t *
play_selected_script(const mano_play_script_entry_list_t *entries,
                     const char *name) {
    if (name == NULL || name[0] == '\0') {
        return NULL;
    }

    for (size_t index = 0U; index < entries->count; ++index) {
        const mano_play_script_entry_t *entry = &entries->items[index];

        if (entry->name != NULL && strcmp(entry->name, name) == 0) {
            return entry;
        }
    }

    return NULL;
}

void mano_play_view_draw_script_entries(mano_play_view_t *view,
                                        const mano_frame_t *frame,
                                        mano_rect_t list_rows,
                                        mano_play_scroll_geometry_t geometry,
                                        bool ready, float opacity) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_script_entry_list_t *entries = &state->script_panel.entries;

    // The band the bar owns comes off the rows only while the list scrolls: a
    // script library of two entries spends the whole width on their names.
    const float row_width =
        mano_scroll_content_width(list_rows, geometry.content);

    float y = list_rows.y - geometry.offset;

    const char *playing =
        mano_play_text_cstr(&state->script_panel.playing_name);

    const size_t playing_size = state->script_panel.playing_name.size;

    for (size_t index = 0U; index < entries->count; ++index) {
        const mano_play_script_entry_t *entry = &entries->items[index];

        const mano_rect_t row_box = {
            list_rows.x,
            y,
            row_width,
            MANO_ROW_HEIGHT,
        };

        const bool chosen =
            entry->name != NULL &&
            strcmp(entry->name,
                   mano_play_text_cstr(&state->script_panel.selected)) == 0;

        size_t status_size = 0U;

        const char *status = mano_play_script_panel_status(
            entry, playing, playing_size, &status_size);

        const char *name = entry->name != NULL ? entry->name : "";

        const mano_widget_id_t id =
            mano_widget_key_suffix((mano_widget_suffix_t){
                .prefix = "play-script-row",
                .prefix_size = sizeof("play-script-row") - 1U,
                .suffix = name,
                .suffix_size = strlen(name),
            });

        if (mano_play_script_list_row_draw(
                frame, id, row_box,
                (mano_play_script_row_texts_t){
                    .name = name,
                    .name_size = strlen(name),
                    .status = status != NULL ? status : "",
                    .status_size = status_size,
                },
                ready, chosen, opacity) &&
            ready) {
            (void)mano_play_text_set(&state->script_panel.selected, name,
                                     strlen(name));

            state->script_panel.remove_open = false;
        }

        y += geometry.stride;
    }

    if (entries->count == 0U) {
        const char *empty = mano_play_tr("playScriptEmpty");

        const mano_text_style_t style = mano_make_text_style(
            MANO_THEME_BODY_SIZE,
            mano_color_scaled_alpha(mano_theme_secondary, opacity),
            MANO_TEXT_ALIGN_CENTER, MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), empty,
            strlen(empty), list_rows, &style);
    }
}

void mano_play_view_draw_script_list_buttons(
    mano_play_view_t *view, const mano_frame_t *frame, mano_rect_t list_box,
    float buttons_y, const mano_play_script_entry_t *selected,
    const char *playing, size_t playing_size, bool ready, float opacity) {
    (void)playing;
    mano_play_view_state_t *state = mano_play_view_state(view);

    const mano_button_metrics_t metrics = {
        .size = MANO_THEME_BODY_SIZE,
        .padding = 12.0F,
        .height = MANO_ROW_HEIGHT,
    };

    const char *add_label = mano_play_tr("commonAdd");
    const size_t add_size = strlen(add_label);

    const mano_rect_t add_box =
        mano_screen_button_box(frame, (mano_point_t){list_box.x, buttons_y},
                               add_label, add_size, metrics);

    const mano_button_style_t add_style = {
        .alpha = opacity,
        .disabled = playing_size > 0U,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-script-add", sizeof("play-script-add") - 1U),
            add_box, add_label, add_size, &add_style) &&
        ready && playing_size == 0U) {
        mano_text_list_clear(&state->script_panel.library_options);
        state->script_panel.dropdown_open = false;
        state->script_panel.add_open = true;
    }

    const char *delete_label = mano_play_tr("commonDelete");
    const size_t delete_size = strlen(delete_label);

    const mano_rect_t delete_box = mano_screen_button_box(
        frame,
        (mano_point_t){mano_rect_right(add_box) + MANO_PLAY_SCRIPT_ROW_GAP,
                       buttons_y},
        delete_label, delete_size, metrics);

    const mano_button_style_t delete_style = {
        .alpha = opacity,
        .disabled = selected == NULL || playing_size > 0U,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-script-delete",
                            sizeof("play-script-delete") - 1U),
            delete_box, delete_label, delete_size, &delete_style) &&
        ready && selected != NULL && playing_size == 0U) {
        state->script_panel.remove_open = true;
    }
}

void mano_play_view_draw_script_list_pane(mano_play_view_t *view,
                                          const mano_frame_t *frame,
                                          mano_play_script_window_boxes_t boxes,
                                          const mano_play_script_entry_t *sel,
                                          bool ready, float opacity) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    mano_play_pane_face(frame, boxes.list_box, opacity);

    const mano_rect_t list_inner =
        mano_rect_inset(boxes.list_box, (mano_edge_insets_t){
                                            MANO_BOTS_TEXT_PADDING,
                                            MANO_BOTS_TEXT_PADDING,
                                            MANO_BOTS_TEXT_PADDING,
                                            MANO_BOTS_TEXT_PADDING,
                                        });

    const char *added = mano_play_tr("playScriptAdded");

    mano_play_label(frame,
                    (mano_rect_t){list_inner.x, list_inner.y, list_inner.w,
                                  MANO_FORM_SECTION_HEIGHT},
                    added, strlen(added), MANO_THEME_BODY_SIZE,
                    mano_color_scaled_alpha(mano_theme_secondary, opacity),
                    MANO_TEXT_ALIGN_LEFT);

    const mano_rect_t list_rows = {
        list_inner.x,
        list_inner.y + MANO_FORM_SECTION_HEIGHT + MANO_FORM_ROW_GAP,
        list_inner.w,
        fmaxf(0.0F, mano_rect_bottom(list_inner) - MANO_FORM_SECTION_HEIGHT -
                        MANO_FORM_ROW_GAP - list_inner.y),
    };

    const float stride = MANO_ROW_HEIGHT + MANO_PLAY_SCRIPT_ROW_GAP;

    const float list_content =
        stride * (float)state->script_panel.entries.count;

    const mano_widget_id_t list_scroll = mano_widget_key(
        "play-script-scroll", sizeof("play-script-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), list_scroll, list_rows, list_content);

    mano_play_view_draw_script_entries(view, frame, list_rows,
                                       (mano_play_scroll_geometry_t){
                                           .offset = offset,
                                           .stride = stride,
                                           .content = list_content,
                                       },
                                       ready, opacity);

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), list_scroll,
                                list_rows,
                                (mano_scroll_view_t){
                                    .content_height = list_content,
                                    .offset = offset,
                                },
                                opacity);

    const char *playing =
        mano_play_text_cstr(&state->script_panel.playing_name);

    mano_play_view_draw_script_list_buttons(
        view, frame, boxes.list_box, boxes.buttons_y, sel, playing,
        state->script_panel.playing_name.size, ready, opacity);
}

void mano_play_view_draw_script_close_button(mano_play_view_t *view,
                                             const mano_frame_t *frame,
                                             mano_rect_t footer, bool ready,
                                             float opacity) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const char *close_label = mano_play_tr("commonClose");
    const size_t close_size = strlen(close_label);

    const mano_rect_t close_box = mano_screen_button_box(
        frame, (mano_point_t){footer.x, footer.y}, close_label, close_size,
        (mano_button_metrics_t){
            .size = MANO_THEME_BODY_SIZE,
            .padding = 12.0F,
            .height = MANO_THEME_MODAL_FOOTER_HEIGHT,
        });

    const float feedback_x =
        mano_rect_right(close_box) + MANO_PLAY_SCRIPT_FOOTER_GAP;

    const float feedback_width = mano_rect_right(footer) - feedback_x;
    const char *feedback = mano_play_text_cstr(&state->script_panel.feedback);

    if (state->script_panel.feedback.size > 0U && feedback_width > 0.0F) {
        mano_text_style_t feedback_style = mano_make_text_style(
            MANO_THEME_BODY_SIZE,
            mano_color_scaled_alpha(mano_theme_error, opacity),
            MANO_TEXT_ALIGN_LEFT, MANO_THEME_MODAL_FOOTER_HEIGHT,
            MANO_FONT_FACE_BODY);

        feedback_style.ellipsis = true;

        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), feedback,
            state->script_panel.feedback.size,
            (mano_rect_t){feedback_x, footer.y, feedback_width, footer.h},
            &feedback_style);
    }

    const mano_button_style_t close_style = {.alpha = opacity};

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-script-close",
                            sizeof("play-script-close") - 1U),
            close_box, close_label, close_size, &close_style) &&
        ready) {
        state->script_panel.open = false;
        state->script_panel.dropdown_open = false;
        state->script_panel.teleport_dropdown_open = false;
    }
}

void mano_play_view_draw_play_script_window(mano_play_view_t *view,
                                            const mano_game_t *game,
                                            const mano_frame_t *frame,
                                            bool open) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const float opacity = state->script_panel.fade.target;

    if (opacity <= 0.0F) {
        return;
    }

    const mano_play_driver_t *active = mano_game_active_play_driver_const(game);

    const mano_play_room_driver_t *driver =
        mano_play_driver_as_room_driver(active);

    if (driver == NULL || !mano_play_room_driver_script_available(driver)) {
        return;
    }

    const bool ready =
        mano_play_script_panel_gate_ready(&state->script_panel.fade, open);

    // A dialog still fading out covers the window, so its controls stay dead
    // until the popup is really gone.
    const bool modal_open = mano_play_fade_visible(&state->script_panel.add) ||
                            mano_play_fade_visible(&state->script_panel.remove);

    const char *title = mano_play_tr("playScriptTitle");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){
            .width = MANO_PLAY_SCRIPT_WINDOW_WIDTH,
            .height = MANO_PLAY_SCRIPT_WINDOW_HEIGHT,
            .margin = MANO_PLAY_SCRIPT_WINDOW_MARGIN,
        },
        title, strlen(title), opacity, ready && !modal_open);

    if (shell == NULL) {
        return;
    }

    const mano_play_script_window_boxes_t boxes =
        play_script_boxes_for(mano_dialog_window_content(shell));

    if (!state->script_panel.teleport_built) {
        mano_play_script_panel_refresh_teleport_options(&state->script_panel,
                                                        driver);
    }

    // The window stays open for a whole playback, so it reads the room on an
    // interval instead of rebuilding its list every frame; the first frame
    // after opening reads it at once.
    state->script_panel.refresh_delay -=
        mano_frame_metrics_dt(mano_frame_metrics_of(frame));

    if (!state->script_panel.entries_valid ||
        state->script_panel.refresh_delay <= 0.0F) {
        mano_play_script_panel_refresh_entries(&state->script_panel, driver);
    }

    const uint64_t feedback_generation =
        mano_play_room_driver_script_feedback_generation(driver);

    if (open) {
        if (state->script_panel.feedback_seen != feedback_generation) {
            state->script_panel.feedback_seen = feedback_generation;

            const mano_text_result_t feedback =
                mano_play_room_driver_script_feedback_text(driver);

            if (feedback.text != NULL) {
                (void)mano_play_text_set(&state->script_panel.feedback,
                                         feedback.text, strlen(feedback.text));

                free(feedback.text);
            }
        }
    } else {
        state->script_panel.teleport_built = false;
        state->script_panel.entries_valid = false;
        state->script_panel.feedback_seen = feedback_generation;
        (void)mano_play_text_clear(&state->script_panel.feedback);
    }

    const mano_play_script_entry_t *selected = play_selected_script(
        &state->script_panel.entries,
        mano_play_text_cstr(&state->script_panel.selected));

    mano_play_view_draw_script_list_pane(view, frame, boxes, selected, ready,
                                         opacity);

    const char *playing =
        mano_play_text_cstr(&state->script_panel.playing_name);

    mano_play_view_draw_script_details_pane(
        view, frame, (mano_play_room_driver_t *)driver, boxes.pane, selected,
        playing, state->script_panel.playing_name.size, ready, opacity);

    mano_play_view_draw_script_close_button(view, frame, boxes.footer, ready,
                                            opacity);

    mano_dialog_window_destroy(shell);
}
