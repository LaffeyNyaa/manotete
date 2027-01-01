#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_script_panel.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

#define MANO_PLAY_SCRIPT_SECTION_HEIGHT 26.0F
#define MANO_PLAY_SCRIPT_ACTION_HEIGHT 56.0F

typedef struct play_teleport_pick {
    mano_play_view_state_t *state;
    bool enabled;
} play_teleport_pick_t;

static void play_on_teleport_pick(int picked, void *user) {
    play_teleport_pick_t *ctx = (play_teleport_pick_t *)user;

    if (!ctx->enabled) {
        return;
    }

    if (picked <= 0) {
        ctx->state->script_panel.has_teleport = false;
        ctx->state->script_panel.teleport = 0;
    } else {
        ctx->state->script_panel.has_teleport = true;
        ctx->state->script_panel.teleport = picked - 1;
    }
}

const char *mano_play_view_script_counts(mano_play_view_t *view,
                                         const mano_play_script_entry_t *entry,
                                         size_t *size) {
    mano_play_view_state_t *state = mano_play_view_state(view);

    if (state->script_panel.counts_scenes == entry->scenes &&
        state->script_panel.counts_lines == entry->lines) {
        *size = state->script_panel.counts.size;
        return mano_play_text_cstr(&state->script_panel.counts);
    }

    const mano_text_result_t formatted =
        mano_locale_format(mano_locale_instance(), "playScriptLines",
                           (int)entry->scenes, (int)entry->lines);

    if (formatted.status == MANO_OK) {
        (void)mano_play_text_set(&state->script_panel.counts, formatted.text,
                                 strlen(formatted.text));

        free(formatted.text);
    } else {
        free(formatted.text);
    }

    state->script_panel.counts_scenes = entry->scenes;
    state->script_panel.counts_lines = entry->lines;
    *size = state->script_panel.counts.size;
    return mano_play_text_cstr(&state->script_panel.counts);
}

float mano_play_view_draw_script_details_lines(
    mano_play_view_t *view, const mano_frame_t *frame,
    const mano_play_script_entry_t *selected, const char *playing,
    size_t playing_size, mano_rect_t details, mano_play_details_lines_t lines) {
    (void)view;
    (void)playing;
    (void)playing_size;
    const float top = lines.top;
    const float opacity = lines.opacity;

    const mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    mano_text_style_t name_style = mano_make_text_style(
        (int)MANO_THEME_SECTION_SIZE,
        mano_color_scaled_alpha(selected != NULL ? mano_theme_body_text
                                                 : mano_theme_secondary,
                                opacity),
        MANO_TEXT_ALIGN_LEFT, MANO_PLAY_SCRIPT_SECTION_HEIGHT,
        MANO_FONT_FACE_TITLE);

    name_style.ellipsis = true;

    const char *shown_name =
        selected != NULL ? selected->name : mano_play_tr("playScriptEmpty");

    const mano_rect_t name_box = {
        details.x,
        top,
        details.w,
        MANO_PLAY_SCRIPT_SECTION_HEIGHT,
    };

    mano_text_engine_draw((mano_text_engine_t *)engine,
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          shown_name, strlen(shown_name), name_box,
                          &name_style);

    float next =
        top + MANO_PLAY_SCRIPT_SECTION_HEIGHT + MANO_PLAY_SCRIPT_ROW_GAP;

    if (selected == NULL) {
        return next;
    }

    size_t counts_size = 0U;

    const char *counts =
        mano_play_view_script_counts(view, selected, &counts_size);

    const mano_text_style_t counts_style = mano_make_text_style(
        (int)MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_LEFT, (float)MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    const mano_rect_t counts_box = {
        details.x,
        next,
        details.w,
        (float)MANO_ROW_HEIGHT,
    };

    mano_text_engine_draw((mano_text_engine_t *)engine,
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          counts, counts_size, counts_box, &counts_style);

    next += (float)MANO_ROW_HEIGHT + MANO_PLAY_SCRIPT_ROW_GAP;

    size_t status_size = 0U;

    const char *status = mano_play_script_panel_status(
        selected, playing, playing_size, &status_size);

    const mano_color_t status_tint =
        playing_size == 0U && selected->synced && selected->published
            ? mano_theme_body_text_hover
            : mano_theme_secondary;

    const mano_text_style_t status_style = mano_make_text_style(
        MANO_PLAY_SCRIPT_STATUS_SIZE,
        mano_color_scaled_alpha(status_tint, opacity), MANO_TEXT_ALIGN_LEFT,
        (float)MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    const mano_rect_t status_box = {
        details.x,
        next,
        details.w,
        (float)MANO_ROW_HEIGHT,
    };

    mano_text_engine_draw((mano_text_engine_t *)engine,
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          status, status_size, status_box, &status_style);

    return next + (float)MANO_ROW_HEIGHT + MANO_PLAY_SCRIPT_PANE_GAP;
}

void mano_play_view_draw_script_teleport(mano_play_view_t *view,
                                         const mano_frame_t *frame,
                                         mano_rect_t det, float top, bool ready,
                                         const char *playing,
                                         size_t playing_size, float opacity) {
    (void)view;
    (void)playing;
    const mano_play_view_state_t *state = mano_play_view_state_const(view);
    const char *label = mano_play_tr("playScriptTeleport");

    const mano_rect_t label_box = {
        det.x,
        top,
        det.w,
        (float)MANO_ROW_HEIGHT,
    };

    mano_screen_field_label(frame, label_box, label, strlen(label), opacity,
                            0.0F);

    const mano_rect_t control = {
        det.x,
        top + (float)MANO_ROW_HEIGHT,
        det.w,
        (float)MANO_ROW_HEIGHT,
    };

    const bool teleport_enabled = ready && playing_size == 0U;

    const int teleport_index =
        state->script_panel.has_teleport ? state->script_panel.teleport + 1 : 0;

    mano_dropdown_state_t dropdown = {
        .open = state->script_panel.teleport_dropdown_open,
        .has_selected = teleport_index > 0,
        .selected = teleport_index > 0 ? (size_t)teleport_index : 0U,
    };

    play_teleport_pick_t ctx = {
        .state = mano_play_view_state(view),
        .enabled = teleport_enabled,
    };

    const char *const *options =
        (const char *const *)state->script_panel.teleport_options.items;

    mano_form_dropdown_field(
        frame,
        mano_widget_key("play-script-teleport",
                        sizeof("play-script-teleport") - 1U),
        control, options, state->script_panel.teleport_options.count, &dropdown,
        play_on_teleport_pick, &ctx, teleport_enabled, opacity);

    mano_play_view_state(view)->script_panel.teleport_dropdown_open =
        dropdown.open;
}

void mano_play_view_draw_script_action_button(
    mano_play_view_t *view, const mano_frame_t *frame,
    const mano_play_room_driver_t *driver, mano_rect_t action_box,
    const mano_play_script_entry_t *selected, const char *playing,
    size_t playing_size, bool ready, float opacity) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    (void)playing;

    const bool playable = selected != NULL && selected->added &&
                          selected->published && selected->synced &&
                          playing_size == 0U;

    const char *label = playing_size == 0U ? mano_play_tr("playScriptPlay")
                                           : mano_play_tr("playScriptStop");

    const mano_button_style_t style = {
        .primary = playing_size == 0U,
        .danger = false,
        .disabled = playing_size == 0U && !playable,
        .font_size = 22,
        .align = MANO_TEXT_ALIGN_CENTER,
        .alpha = opacity,
        .face_alpha = 1.0F,
    };

    if (!mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-script-action",
                            sizeof("play-script-action") - 1U),
            action_box, label, strlen(label), &style) ||
        !ready) {
        return;
    }

    state->script_panel.refresh_delay = 0.0F;

    if (playing_size != 0U) {
        mano_play_room_driver_submit_script_stop(driver);
        return;
    }

    if (playable) {
        mano_play_room_driver_submit_script_play(
            driver, mano_play_text_cstr(&state->script_panel.selected),
            state->script_panel.selected.size, state->script_panel.has_teleport,
            state->script_panel.teleport);
    }
}

void mano_play_view_draw_script_details_pane(
    mano_play_view_t *view, const mano_frame_t *frame,
    const mano_play_room_driver_t *driver, mano_rect_t pane,
    const mano_play_script_entry_t *selected, const char *playing,
    size_t playing_size, bool ready, float opacity) {
    mano_play_pane_face(frame, pane, opacity);

    const mano_rect_t pane_inner = mano_rect_inset(
        pane,
        (mano_edge_insets_t){MANO_BOTS_TEXT_PADDING, MANO_BOTS_TEXT_PADDING,
                             MANO_BOTS_TEXT_PADDING, MANO_BOTS_TEXT_PADDING});

    const char *heading = mano_play_tr("playScriptDetails");

    const mano_rect_t heading_box = {
        pane_inner.x,
        pane_inner.y,
        pane_inner.w,
        MANO_PLAY_SCRIPT_SECTION_HEIGHT,
    };

    (void)mano_play_label(
        frame, heading_box, heading, strlen(heading), (int)MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_LEFT);

    const mano_rect_t pane_body = {
        pane_inner.x,
        pane_inner.y + MANO_PLAY_SCRIPT_SECTION_HEIGHT +
            MANO_PLAY_SCRIPT_ROW_GAP,
        pane_inner.w,
        mano_rect_bottom(pane_inner) - MANO_PLAY_SCRIPT_SECTION_HEIGHT -
            MANO_PLAY_SCRIPT_ROW_GAP - pane_inner.y,
    };

    const mano_rect_t action_box = {
        pane_body.x,
        mano_rect_bottom(pane_body) - MANO_PLAY_SCRIPT_ACTION_HEIGHT,
        pane_body.w,
        MANO_PLAY_SCRIPT_ACTION_HEIGHT,
    };

    const mano_rect_t details = {
        pane_body.x,
        pane_body.y,
        pane_body.w,
        action_box.y - MANO_PLAY_SCRIPT_PANE_GAP - pane_body.y,
    };

    const float details_top = mano_play_view_draw_script_details_lines(
        view, frame, selected, playing, playing_size, details,
        (mano_play_details_lines_t){
            .top = details.y,
            .opacity = opacity,
        });

    mano_play_view_draw_script_teleport(view, frame, details, details_top,
                                        ready, playing, playing_size, opacity);

    mano_play_view_draw_script_action_button(view, frame, driver, action_box,
                                             selected, playing, playing_size,
                                             ready, opacity);
}
