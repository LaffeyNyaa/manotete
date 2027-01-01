#include "manotete/game/ui/recording_manager_list.h"

#include <math.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/action_group.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/recording_list_column.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"

void mano_lobby_host_draw_list_column(const mano_lobby_host_t *host,
                                      const mano_frame_t *frame,
                                      mano_recording_manager_state_t *state,
                                      const mano_column_boxes_t *boxes) {
    mano_game_t *game = mano_lobby_host_owner(host);

    const mano_panel_look_t panel = {
        .face = mano_theme_panel,
        .line = mano_theme_border,
        .radius = MANO_THEME_PANEL_RADIUS,
    };

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame),
                                       boxes->left_panel, panel, 1.0F);

    const mano_recording_flow_t *flow = mano_game_recordings(game);

    const mano_library_t *library =
        flow == NULL ? NULL : mano_recording_flow_library(flow);

    const mano_recording_info_list_t *entries =
        library == NULL ? NULL : mano_library_entries(library);

    const size_t count = entries == NULL ? 0U : entries->count;
    const bool scanning = library != NULL && mano_library_scanning(library);

    size_t label_count = 0U;

    const char *const *labels =
        mano_recording_list_column_action_labels(&label_count);

    const mano_action_group_t group = mano_measure_action_group(
        frame, boxes->left_content, labels, label_count,
        (mano_button_metrics_t){.size = MANO_THEME_BODY_SIZE,
                                .padding = 12.0F,
                                .height = MANO_ROW_HEIGHT},
        MANO_RECORDING_ACTION_GAP, MANO_ROW_HEIGHT);

    /* The foldable group decides the list's own bottom edge, so a folded row
       pair never covers the list's last card. */
    const mano_point_t actions_origin = {
        .x = boxes->left_content.x,
        .y = mano_rect_bottom(boxes->left_content) -
             mano_action_group_band(&group, label_count),
    };

    const mano_rect_t list_box = {
        .x = boxes->list.x,
        .y = boxes->list.y,
        .w = boxes->list.w,
        .h = fmaxf(0.0F, actions_origin.y - MANO_RECORDING_ACTIONS_GAP -
                             boxes->list.y),
    };

    if (scanning || count == 0U) {
        const char *text = mano_locale_tr(
            mano_locale_instance(),
            scanning ? "recordingListLoading" : "recordingListEmpty",
            scanning ? sizeof("recordingListLoading") - 1U
                     : sizeof("recordingListEmpty") - 1U);

        mano_screen_label(
            frame, list_box, text, text == NULL ? 0U : strlen(text),
            MANO_THEME_BODY_SIZE, mano_theme_secondary, MANO_TEXT_ALIGN_CENTER);
    } else {
        const float step =
            MANO_RECORDING_LIST_ROW_HEIGHT + MANO_RECORDING_LIST_ROW_GAP;

        const float content_height =
            ((float)count * step) - MANO_RECORDING_LIST_ROW_GAP;

        if (state->reveal_selection) {
            mano_recording_manager_reveal_selection(frame, state, list_box,
                                                    content_height);

            state->reveal_selection = false;
        }

        const float offset = mano_scroll_widget_area(
            mano_frame_scrolling(frame),
            mano_widget_key("recording-list", sizeof("recording-list") - 1U),
            list_box, content_height);

        state->list_scroll = offset;

        const float row_width =
            mano_scroll_content_width(list_box, content_height);

        for (size_t i = 0U; i < count; ++i) {
            const mano_rect_t row = {
                .x = list_box.x,
                .y = list_box.y - offset + ((float)i * step),
                .w = row_width,
                .h = MANO_RECORDING_LIST_ROW_HEIGHT,
            };

            if (mano_rect_bottom(row) < list_box.y ||
                row.y > mano_rect_bottom(list_box)) {
                continue;
            }

            if (mano_recording_list_column_draw_list_row(
                    frame,
                    mano_widget_key_index("recording-row",
                                          sizeof("recording-row") - 1U, i),
                    row, &entries->items[i], i == state->selected)) {
                state->selected = i;
            }
        }

        mano_scroll_widget_area_end(
            mano_frame_scrolling(frame),
            mano_widget_key("recording-list", sizeof("recording-list") - 1U),
            list_box,
            (mano_scroll_view_t){.content_height = content_height,
                                 .offset = offset},
            1.0F);
    }

    mano_recording_list_column_draw_actions(game, frame, state, &group,
                                            actions_origin, 1.0F);
}
