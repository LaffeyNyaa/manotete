#include "manotete/game/ui/recording_manager_info.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/recording_info_view.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"

void mano_lobby_host_draw_details_column(const mano_lobby_host_t *host,
                                         mano_frame_t *frame,
                                         mano_recording_manager_state_t *state,
                                         const mano_column_boxes_t *boxes) {
    mano_game_t *game = mano_lobby_host_owner(host);

    const mano_panel_look_t panel = {
        .face = mano_theme_panel,
        .line = mano_theme_border,
        .radius = MANO_THEME_PANEL_RADIUS,
    };

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame),
                                       boxes->right_panel, panel, 1.0F);

    const mano_recording_flow_t *flow = mano_game_recordings(game);

    const mano_library_t *library =
        flow == NULL ? NULL : mano_recording_flow_library(flow);

    const mano_recording_info_list_t *entries =
        library == NULL ? NULL : mano_library_entries(library);

    const size_t count = entries == NULL ? 0U : entries->count;

    const bool selected = state->selected < count;

    const bool busy = library != NULL && (mano_library_scanning(library) ||
                                          mano_library_busy(library));

    const char *play_label = mano_locale_tr(
        mano_locale_instance(), "recordingPlay", sizeof("recordingPlay") - 1U);

    const float play_width = mano_screen_button_width(
        frame, play_label, play_label == NULL ? 0U : strlen(play_label),
        (mano_button_metrics_t){.size = MANO_THEME_BODY_SIZE,
                                .padding = 12.0F,
                                .height = MANO_ROW_HEIGHT});

    const mano_rect_t play_box = {
        .x = mano_rect_right(boxes->right_content) - play_width,
        .y = mano_rect_bottom(boxes->right_content) - MANO_ROW_HEIGHT,
        .w = play_width,
        .h = MANO_ROW_HEIGHT,
    };

    const float alpha = state->details_fade.current;

    for (size_t i = 0U; i < count; ++i) {
        const mano_recording_info_t *entry = &entries->items[i];

        if (entry->directory == NULL || state->details_directory == NULL ||
            strcmp(entry->directory, state->details_directory) != 0) {
            continue;
        }

        const float available =
            fmaxf(0.0F, boxes->right_content.h - MANO_ROW_HEIGHT -
                            MANO_RECORDING_THUMBNAIL_GAP);

        const float size = fminf(MANO_RECORDING_THUMBNAIL_SIZE,
                                 fminf(boxes->right_content.w, available));

        const mano_rect_t thumbnail = {
            .x = boxes->right_content.x,
            .y = boxes->right_content.y,
            .w = size,
            .h = size,
        };

        const mano_text_result_t path =
            mano_recording_manager_thumbnail_path(entry);

        mano_recording_info_view_draw_thumbnail(
            game, frame, thumbnail, path.text,
            path.text == NULL ? 0U : strlen(path.text),
            alpha * state->thumbnail_fade.current);

        free(path.text);

        const mano_rect_t details = {
            .x = boxes->right_content.x,
            .y = mano_rect_bottom(thumbnail) + MANO_RECORDING_THUMBNAIL_GAP,
            .w = boxes->right_content.w,
            .h = fmaxf(0.0F, play_box.y - MANO_RECORDING_THUMBNAIL_GAP -
                                 mano_rect_bottom(thumbnail)),
        };

        mano_recording_info_view_draw_details(frame, details, entry, alpha);
        break;
    }

    const bool playable =
        selected && !busy && entries->items[state->selected].playable;

    const mano_button_style_t style = {
        .primary = true,
        .alpha = alpha,
        .disabled = !playable,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("recording-play", sizeof("recording-play") - 1U),
            play_box, play_label, play_label == NULL ? 0U : strlen(play_label),
            &style) &&
        playable) {
        const char *directory = entries->items[state->selected].directory;

        if (directory != NULL) {
            mano_game_start_recording_playback(game, directory);
        }
    }
}
