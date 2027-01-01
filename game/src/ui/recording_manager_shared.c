#include "manotete/game/ui/recording_manager_shared.h"

#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/screen.h"

mano_column_boxes_t mano_recording_column_layout(const mano_frame_t *frame) {
    const mano_rect_t area = mano_screen_page_area(frame);

    const float top =
        area.y + MANO_SCREEN_HEADER_HEIGHT + MANO_RECORDING_HEADER_GAP;

    const float height =
        area.h - MANO_SCREEN_HEADER_HEIGHT - MANO_RECORDING_HEADER_GAP;

    const float left_width = area.w * MANO_RECORDING_LIST_SHARE;

    const mano_rect_t left_panel = {
        .x = area.x,
        .y = top,
        .w = left_width,
        .h = height,
    };

    const mano_rect_t right_panel = {
        .x = mano_rect_right(left_panel) + MANO_RECORDING_COLUMN_GAP,
        .y = top,
        .w = area.w - left_width - MANO_RECORDING_COLUMN_GAP,
        .h = height,
    };

    const mano_rect_t left_content =
        mano_rect_inset_uniform(left_panel, MANO_RECORDING_PANEL_PADDING);

    return (mano_column_boxes_t){
        .left_panel = left_panel,
        .left_content = left_content,
        .list = {.x = left_content.x,
                 .y = left_content.y,
                 .w = left_content.w,
                 .h = left_content.h - MANO_ROW_HEIGHT -
                      MANO_RECORDING_ACTIONS_GAP},
        .actions_top = mano_rect_bottom(left_content) - MANO_ROW_HEIGHT,
        .right_panel = right_panel,
        .right_content =
            mano_rect_inset_uniform(right_panel, MANO_RECORDING_PANEL_PADDING),
    };
}

void mano_lobby_host_clamp_selection(const mano_lobby_host_t *host,
                                     mano_recording_manager_state_t *state) {
    (void)host;
    mano_game_t *game = mano_lobby_host_owner(host);
    const mano_recording_flow_t *flow = mano_game_recordings(game);

    const mano_library_t *library =
        flow == NULL ? NULL : mano_recording_flow_library(flow);

    const size_t count =
        library == NULL ? 0U : mano_library_entries(library)->count;

    if (count == 0U) {
        state->selected = 0U;
        return;
    }

    if (state->selected >= count) {
        state->selected = count - 1U;
    }
}

mano_text_result_t
mano_recording_manager_thumbnail_path(const mano_recording_info_t *entry) {
    mano_text_result_t empty = {.status = MANO_OK, .text = NULL};

    if (entry == NULL || entry->directory == NULL ||
        entry->meta.thumbnail == NULL || entry->meta.thumbnail[0] == '\0') {
        return empty;
    }

    return mano_definition_asset_path(
        entry->directory, strlen(entry->directory), entry->meta.thumbnail,
        strlen(entry->meta.thumbnail));
}

void mano_recording_manager_reset_scroll(
    const mano_frame_t *frame, mano_recording_manager_state_t *state) {
    mano_scroll_widget_reset(
        mano_frame_scrolling(frame),
        mano_widget_key("recording-list", sizeof("recording-list") - 1U));

    state->list_scroll = 0.0F;
}

void mano_recording_manager_reveal_selection(
    const mano_frame_t *frame, const mano_recording_manager_state_t *state,
    mano_rect_t viewport, float content_height) {
    const float step =
        MANO_RECORDING_LIST_ROW_HEIGHT + MANO_RECORDING_LIST_ROW_GAP;

    /* The helper expects the row in drawing coordinates, i.e. with the offset
       this frame drew it at, so the reveal only moves a row that actually left
       the viewport instead of fighting the bar's own clamp. */
    const mano_rect_t item = {
        .x = viewport.x,
        .y = viewport.y - state->list_scroll + ((float)state->selected * step),
        .w = viewport.w,
        .h = MANO_RECORDING_LIST_ROW_HEIGHT,
    };

    mano_scroll_widget_reveal(
        mano_frame_scrolling(frame),
        mano_widget_key("recording-list", sizeof("recording-list") - 1U),
        viewport, content_height, item);
}
