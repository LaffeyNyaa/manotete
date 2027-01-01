#include "manotete/game/ui/script_bar_controls.h"

#include <stddef.h>
#include <string.h>

#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/ui/bar_readouts.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/video/export_job.h"

#define MANO_SCRIPT_BAR_TOP_PADDING_RIGHT 110.0F
#define MANO_SCRIPT_BAR_SAVED_MARGIN_RIGHT 4.0F
#define MANO_SCRIPT_BAR_BUTTON_GAP 8.0F
#define MANO_SCRIPT_BAR_HEIGHT 34.0F
#define MANO_SCRIPT_BAR_NAV_HEIGHT 38.0F
#define MANO_SCRIPT_BAR_READOUT_INDENT -3.0F
#define MANO_SCRIPT_BAR_ROW_INDENT -3.0F

static float mano_script_back_button_width(const mano_frame_t *frame) {
    const char *back = mano_script_tr("commonBack");

    const float width = mano_screen_button_width(
        (mano_frame_t *)frame, back, strlen(back),
        (mano_button_metrics_t){MANO_THEME_BODY_SIZE, 12.0F, MANO_ROW_HEIGHT});

    return width > 146.0F ? width : 146.0F;
}

static float mano_script_bar_button_width(const mano_frame_t *frame,
                                          const char *label, size_t label_size,
                                          int size, float padding) {
    return mano_screen_button_width(
        (mano_frame_t *)frame, label, label_size,
        (mano_button_metrics_t){size, padding, MANO_ROW_HEIGHT});
}

static void mano_script_bar_op_labels(const char **out,
                                      size_t sizes[MANO_SCRIPT_BAR_OPS]) {
    static const char *const keys[MANO_SCRIPT_BAR_OPS] = {
        "commonAdd",    "scriptInsert", "scriptActionDuplicate",
        "commonDelete", "scriptMoveUp", "scriptMoveDown",
    };

    for (size_t i = 0; i < MANO_SCRIPT_BAR_OPS; ++i) {
        out[i] = mano_script_tr(keys[i]);
        sizes[i] = strlen(out[i]);
    }
}

static void
mano_script_bar_enabled_ops(bool out[MANO_SCRIPT_BAR_OPS], size_t index,
                            bool scene_row, size_t count,
                            const mano_script_document_t *script,
                            const mano_script_scene_entry_t *scene) {
    const bool has_target = scene_row || (script != NULL && scene != NULL);

    out[0] = has_target;
    out[1] = count > 0;
    out[2] = count > 0;
    out[3] = count > 0;
    out[4] = count > 0 && index > 0;
    out[5] = count > 0 && index + 1U < count;
}

mano_script_bar_row_layout_t mano_script_bar_controls_measure_bar_row(
    const mano_frame_t *frame, const mano_text_style_t *readout_style,
    const char *readout, size_t readout_size) {
    mano_script_bar_row_layout_t layout;
    memset(&layout, 0, sizeof(layout));

    layout.nav_width = mano_script_bar_button_width(frame, "<", 1U, 18, 10.0F);

    layout.readout_width = mano_text_engine_measure(
        mano_surface_painter_text(mano_frame_surfaces(frame)), readout,
        readout_size, readout_style);

    const char *labels[MANO_SCRIPT_BAR_OPS];
    size_t label_sizes[MANO_SCRIPT_BAR_OPS];
    mano_script_bar_op_labels(labels, label_sizes);

    float total = 6.0F + layout.nav_width + 6.0F + layout.readout_width +
                  12.0F + 6.0F + layout.nav_width;

    for (size_t i = 0; i < MANO_SCRIPT_BAR_OPS; ++i) {
        layout.op_widths[i] = mano_script_bar_button_width(
            frame, labels[i], label_sizes[i], 15, 10.0F);

        total += layout.op_widths[i] + 6.0F;
    }

    // A bar narrower than the row keeps its left edge at the page margin.
    const float width =
        (float)mano_frame_metrics_dp_width(mano_frame_metrics_of_const(frame));

    const float centered =
        ((width - total) * 0.5F) + 6.0F + MANO_SCRIPT_BAR_ROW_INDENT;

    layout.x = centered > MANO_SCREEN_PAGE_PADDING_X
                   ? centered
                   : MANO_SCREEN_PAGE_PADDING_X;

    return layout;
}

void mano_script_bar_controls_apply_nav_prev(const mano_game_t *game,
                                             const mano_script_state_t *state,
                                             bool scene_row) {
    if (scene_row) {
        size_t index = mano_script_state_scene_index(state);

        if (index > 0) {
            --index;
        }

        mano_script_state_set_scene_index(state, index);
        mano_script_state_set_line_index(state, 0);
    } else {
        size_t index = mano_script_state_line_index(state);

        if (index > 0) {
            --index;
        }

        mano_script_state_set_line_index(state, index);
    }

    mano_script_state_set_has_text_scene(state, false);
    mano_script_state_set_has_text_line(state, false);
    mano_script_editor_host_reset_column_scroll(mano_game_script_ui(game));
}

void mano_script_bar_controls_apply_nav_next(const mano_game_t *game,
                                             const mano_script_state_t *state,
                                             bool scene_row) {
    if (scene_row) {
        mano_script_state_set_scene_index(
            state, mano_script_state_scene_index(state) + 1U);

        mano_script_state_set_line_index(state, 0);
    } else {
        mano_script_state_set_line_index(
            state, mano_script_state_line_index(state) + 1U);
    }

    mano_script_state_set_has_text_scene(state, false);
    mano_script_state_set_has_text_line(state, false);
    mano_script_editor_host_reset_column_scroll(mano_game_script_ui(game));
}

void mano_script_bar_controls_draw_bar_ops(
    mano_game_t *game, mano_frame_t *frame, mano_script_state_t *state,
    float alpha, float y, bool scene_row,
    const mano_script_bar_row_layout_t *layout,
    const char *const labels[MANO_SCRIPT_BAR_OPS],
    const size_t label_sizes[MANO_SCRIPT_BAR_OPS],
    const bool enabled[MANO_SCRIPT_BAR_OPS]) {
    static const mano_script_edit_op_t ops[MANO_SCRIPT_BAR_OPS] = {
        MANO_SCRIPT_EDIT_OP_ADD,       MANO_SCRIPT_EDIT_OP_INSERT,
        MANO_SCRIPT_EDIT_OP_DUPLICATE, MANO_SCRIPT_EDIT_OP_DELETE,
        MANO_SCRIPT_EDIT_OP_UP,        MANO_SCRIPT_EDIT_OP_DOWN,
    };

    float x =
        layout->x + layout->nav_width + 6.0F + layout->readout_width + 12.0F;

    for (size_t i = 0; i < MANO_SCRIPT_BAR_OPS; ++i) {
        const float width = layout->op_widths[i];

        const mano_widget_id_t id =
            mano_widget_key_index("script-op", 9U, i + (scene_row ? 0U : 8U));

        const mano_rect_t box = {x, y, width, MANO_SCRIPT_BAR_HEIGHT};

        const mano_script_chrome_look_t look = {
            false,
            false,
            enabled[i],
            15,
        };

        if (mano_script_edit_chrome_button(frame, id, box, labels[i],
                                           label_sizes[i], alpha, look)) {
            if (scene_row) {
                mano_script_editor_host_run_scene_op(mano_game_script_ui(game),
                                                     ops[i]);
            } else {
                mano_script_editor_host_run_line_op(mano_game_script_ui(game),
                                                    ops[i]);
            }
        }

        x += width + 6.0F;
    }

    const mano_widget_id_t next_id =
        mano_widget_key_index("script-scene-next", 17U, scene_row ? 0U : 1U);

    const mano_rect_t next_box = {
        x + 6.0F,
        y,
        layout->nav_width,
        MANO_SCRIPT_BAR_NAV_HEIGHT,
    };

    const mano_script_chrome_look_t look = {false, false, enabled[5], 15};

    if (mano_script_edit_chrome_button(frame, next_id, next_box, ">", 1U, alpha,
                                       look)) {
        mano_script_bar_controls_apply_nav_next(game, state, scene_row);
    }
}

mano_script_top_bar_layout_t mano_script_bar_controls_measure_top_bar(
    const mano_frame_t *frame, const mano_game_t *game,
    const mano_script_state_t *state, mano_script_top_bar_geometry_t geometry) {
    const float right_edge = geometry.right_edge;
    const float saved_width = geometry.saved_width;
    const float width = geometry.width;
    mano_script_top_bar_layout_t layout;
    memset(&layout, 0, sizeof(layout));

    layout.preview = mano_script_state_preview_active(state);
    layout.export_supported = mano_video_export_job_supported();

    layout.export_ready =
        !layout.preview && !mano_script_export_settings_open(game) &&
        mano_script_state_video_export_const(state)->job == NULL;

    layout.preview_scene_ready =
        !layout.preview && mano_script_editor_host_preview_available(
                               mano_game_script_ui(game), true);

    layout.preview_script_ready =
        !layout.preview && mano_script_editor_host_preview_available(
                               mano_game_script_ui(game), false);

    layout.saved_width = saved_width;

    layout.saved_left = width - MANO_SCRIPT_BAR_TOP_PADDING_RIGHT -
                        saved_width - MANO_SCRIPT_BAR_SAVED_MARGIN_RIGHT;

    const char *preview_scene = mano_script_tr("scriptPreviewScene");
    const char *preview_script = mano_script_tr("scriptPreviewScript");
    const char *export_label = mano_script_tr("scriptExportVideo");

    layout.preview_width = mano_script_bar_button_width(
        frame, preview_scene, strlen(preview_scene), MANO_THEME_BODY_SIZE,
        12.0F);

    const float script_width = mano_script_bar_button_width(
        frame, preview_script, strlen(preview_script), MANO_THEME_BODY_SIZE,
        12.0F);

    if (script_width > layout.preview_width) {
        layout.preview_width = script_width;
    }

    if (layout.export_supported) {
        const float export_width = mano_script_bar_button_width(
            frame, export_label, strlen(export_label), MANO_THEME_BODY_SIZE,
            12.0F);

        if (export_width > layout.preview_width) {
            layout.preview_width = export_width;
        }
    }

    const char *stop_label = mano_script_tr("scriptStopPreview");

    layout.stop_width = mano_script_bar_button_width(
        frame, stop_label, strlen(stop_label), MANO_THEME_BODY_SIZE, 12.0F);

    const float group_width =
        (layout.preview ? layout.stop_width + MANO_SCRIPT_BAR_BUTTON_GAP
                        : 0.0F) +
        (layout.export_supported
             ? (layout.preview_width * 3.0F) +
                   (MANO_SCRIPT_BAR_BUTTON_GAP * 2.0F)
             : (layout.preview_width * 2.0F) + MANO_SCRIPT_BAR_BUTTON_GAP);

    // Keep preview, export and stop reachable on a short bar without covering
    // the back button.
    const float right_limit = width - MANO_SCRIPT_BAR_TOP_PADDING_RIGHT -
                              saved_width - MANO_SCRIPT_BAR_SAVED_MARGIN_RIGHT -
                              group_width;

    const float preferred = right_edge + 12.0F + MANO_SCRIPT_BAR_BUTTON_GAP;

    const float left_limit = MANO_SCREEN_PAGE_PADDING_X +
                             mano_script_back_button_width(frame) + 12.0F;

    const float chosen = preferred < right_limit ? preferred : right_limit;
    layout.buttons_left = chosen > left_limit ? chosen : left_limit;

    return layout;
}

void mano_script_bar_controls_draw_top_buttons(
    const mano_game_t *game, const mano_frame_t *frame, float alpha,
    const mano_script_top_bar_layout_t *layout) {
    const char *preview_scene = mano_script_tr("scriptPreviewScene");
    const char *preview_script = mano_script_tr("scriptPreviewScript");
    const char *export_label = mano_script_tr("scriptExportVideo");

    const mano_rect_t scene_button = {
        layout->buttons_left,
        14.0F,
        layout->preview_width,
        MANO_ROW_HEIGHT,
    };

    const mano_script_chrome_look_t scene_look = {
        false,
        false,
        layout->preview_scene_ready,
        MANO_THEME_BODY_SIZE,
    };

    if (mano_script_edit_chrome_button(
            frame, mano_widget_key("script-preview-scene", 20U), scene_button,
            preview_scene, strlen(preview_scene), alpha, scene_look)) {
        mano_script_editor_host_begin_preview(mano_game_script_ui(game), true);
    }

    const mano_rect_t script_button = {
        mano_rect_right(scene_button) + MANO_SCRIPT_BAR_BUTTON_GAP,
        14.0F,
        layout->preview_width,
        MANO_ROW_HEIGHT,
    };

    const mano_script_chrome_look_t script_look = {
        false,
        false,
        layout->preview_script_ready,
        MANO_THEME_BODY_SIZE,
    };

    if (mano_script_edit_chrome_button(
            frame, mano_widget_key("script-preview-script", 21U), script_button,
            preview_script, strlen(preview_script), alpha, script_look)) {
        mano_script_editor_host_begin_preview(mano_game_script_ui(game), false);
    }

    if (layout->export_supported) {
        const mano_rect_t export_button = {
            mano_rect_right(script_button) + MANO_SCRIPT_BAR_BUTTON_GAP,
            14.0F,
            layout->preview_width,
            MANO_ROW_HEIGHT,
        };

        const mano_script_chrome_look_t export_look = {
            false,
            false,
            layout->export_ready,
            MANO_THEME_BODY_SIZE,
        };

        if (mano_script_edit_chrome_button(
                frame, mano_widget_key("script-export-video", 19U),
                export_button, export_label, strlen(export_label), alpha,
                export_look)) {
            mano_script_work_host_open_settings(mano_game_script_work_ui(game));
        }
    }

    if (layout->preview) {
        const float stop_x =
            layout->export_supported
                ? mano_rect_right(script_button) + MANO_SCRIPT_BAR_BUTTON_GAP +
                      layout->preview_width + MANO_SCRIPT_BAR_BUTTON_GAP
                : mano_rect_right(script_button) + MANO_SCRIPT_BAR_BUTTON_GAP;

        const mano_rect_t stop_button = {
            stop_x,
            14.0F,
            layout->stop_width,
            MANO_ROW_HEIGHT,
        };

        const char *stop_label = mano_script_tr("scriptStopPreview");

        const mano_script_chrome_look_t stop_look = {
            false,
            false,
            true,
            MANO_THEME_BODY_SIZE,
        };

        if (mano_script_edit_chrome_button(
                frame, mano_widget_key("script-preview-stop", 19U), stop_button,
                stop_label, strlen(stop_label), alpha, stop_look)) {
            mano_script_editor_host_end_preview(mano_game_script_ui(game));
        }
    }
}

void mano_script_bar_controls_draw_back_and_title(const mano_game_t *game,
                                                  const mano_frame_t *frame,
                                                  float alpha,
                                                  float *right_edge) {
    const float back_width = mano_script_back_button_width(frame);

    const mano_rect_t back_box = {
        MANO_SCREEN_PAGE_PADDING_X,
        12.0F,
        back_width,
        40.0F,
    };

    const char *back = mano_script_tr("commonBack");

    const mano_script_chrome_look_t back_look = {
        false,
        false,
        true,
        MANO_THEME_BODY_SIZE,
    };

    if (mano_script_edit_chrome_button(
            frame, mano_widget_key("script-back", 11U), back_box, back,
            strlen(back), alpha, back_look)) {
        (void)mano_script_editor_host_escape(mano_game_script_ui(game));
    }

    const float title_left = mano_rect_right(back_box) + 12.0F;
    const char *title = mano_script_tr("scriptEditorTitle");
    const size_t title_size = strlen(title);

    const mano_text_style_t style = mano_make_text_style(
        MANO_THEME_TITLE_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, alpha),
        MANO_TEXT_ALIGN_LEFT, back_box.h, MANO_FONT_FACE_TITLE);

    mano_surface_painter_t *surfaces = mano_frame_surfaces(frame);

    const float title_width = mano_text_engine_measure(
        mano_surface_painter_text(surfaces), title, title_size, &style);

    const mano_rect_t title_box = {
        title_left + 13.0F,
        back_box.y,
        title_width,
        back_box.h,
    };

    mano_surface_painter_draw_text(surfaces, title_box, title, title_size,
                                   &style);

    *right_edge = title_left + 13.0F + title_width;
}

void mano_script_bar_controls_draw_bar_row(const mano_game_t *game,
                                           const mano_frame_t *frame,
                                           const mano_script_state_t *state,
                                           float alpha, float y,
                                           bool scene_row) {
    const mano_script_editor_host_t *host = mano_game_script_ui(game);

    mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    const mano_script_scene_entry_t *scene =
        mano_script_editor_host_selected_scene(host);

    const char *readout =
        mano_bar_readouts_readout(state, script, scene, scene_row);

    const size_t readout_size = strlen(readout);

    const size_t index = scene_row ? mano_script_state_scene_index(state)
                                   : mano_script_state_line_index(state);

    size_t count = 0;

    if (scene_row) {
        if (script != NULL) {
            count = script->scenes.count;
        }
    } else if (scene != NULL) {
        count = scene->lines.count;
    }

    const char *labels[MANO_SCRIPT_BAR_OPS];
    size_t label_sizes[MANO_SCRIPT_BAR_OPS];
    mano_script_bar_op_labels(labels, label_sizes);

    bool enabled[MANO_SCRIPT_BAR_OPS];

    mano_script_bar_enabled_ops(enabled, index, scene_row, count, script,
                                scene);

    const mano_text_style_t readout_style = mano_make_text_style(
        MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, alpha),
        MANO_TEXT_ALIGN_LEFT, MANO_SCRIPT_BAR_HEIGHT, MANO_FONT_FACE_TITLE);

    const mano_script_bar_row_layout_t layout =
        mano_script_bar_controls_measure_bar_row(frame, &readout_style, readout,
                                                 readout_size);

    const mano_widget_id_t prev_id =
        mano_widget_key_index("script-scene-prev", 17U, scene_row ? 0U : 1U);

    const mano_rect_t prev_box = {
        layout.x,
        y,
        layout.nav_width,
        MANO_SCRIPT_BAR_NAV_HEIGHT,
    };

    const mano_script_chrome_look_t prev_look = {
        false,
        false,
        index > 0,
        15,
    };

    if (mano_script_edit_chrome_button(frame, prev_id, prev_box, "<", 1U, alpha,
                                       prev_look)) {
        mano_script_bar_controls_apply_nav_prev(game, state, scene_row);
    }

    const mano_rect_t readout_box = {
        layout.x + layout.nav_width + 6.0F + MANO_SCRIPT_BAR_READOUT_INDENT,
        y + 3.0F,
        layout.readout_width,
        MANO_SCRIPT_BAR_HEIGHT,
    };

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), readout_box,
                                   readout, readout_size, &readout_style);

    mano_script_bar_controls_draw_bar_ops(game, frame, state, alpha, y,
                                          scene_row, &layout, labels,
                                          label_sizes, enabled);
}
