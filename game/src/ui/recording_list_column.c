#include "manotete/game/ui/recording_list_column.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/recording_wall_clock.h"
#include "manotete/game/ui/screen.h"

#define MANO_RECORDING_ACTION_COUNT 4U

const char *const *mano_recording_list_column_action_labels(size_t *count) {
    static const char *labels[MANO_RECORDING_ACTION_COUNT] = {0};
    static char *language = NULL;

    const char *active = mano_locale_language(mano_locale_instance());

    if (language != NULL && strcmp(language, active) == 0 &&
        labels[0] != NULL) {
        if (count != NULL) {
            *count = MANO_RECORDING_ACTION_COUNT;
        }

        return labels;
    }

    free(language);
    language = malloc(strlen(active) + 1U);

    if (language == NULL) {
        if (count != NULL) {
            *count = 0U;
        }

        return NULL;
    }

    memcpy(language, active, strlen(active) + 1U);

    static const char *const keys[MANO_RECORDING_ACTION_COUNT] = {
        "recordingActionRename", "commonDelete", "commonImport",
        "commonExport"};

    for (size_t i = 0U; i < MANO_RECORDING_ACTION_COUNT; ++i) {
        labels[i] =
            mano_locale_tr(mano_locale_instance(), keys[i], strlen(keys[i]));
    }

    if (count != NULL) {
        *count = MANO_RECORDING_ACTION_COUNT;
    }

    return labels;
}

bool mano_recording_list_column_draw_list_row(
    const mano_frame_t *frame, mano_widget_id_t id, mano_rect_t box,
    const mano_recording_info_t *entry, bool selected) {
    const mano_row_paint_t paint = mano_list_row_paint(
        frame, id, box,
        (mano_row_look_t){.selected = selected, .enabled = true}, 1.0F);

    const float line_top = box.y + ((MANO_RECORDING_LIST_ROW_HEIGHT -
                                     MANO_RECORDING_ROW_FIRST_LINE -
                                     MANO_RECORDING_ROW_SECOND_LINE) *
                                    0.5F);

    const float text_width = box.w - (MANO_RECORDING_ROW_TEXT_PADDING * 2.0F);
    const float map_width = text_width * 0.42F;
    const float room_width = text_width - map_width - MANO_RECORDING_ACTION_GAP;

    const char *room =
        entry->meta.room_name != NULL && entry->meta.room_name[0] != '\0'
            ? entry->meta.room_name
            : (entry->name == NULL ? "" : entry->name);

    mano_text_style_t room_style = mano_make_text_style(
        MANO_THEME_BODY_SIZE,
        mano_color_mix(mano_theme_body_text, mano_theme_body_text_hover,
                       paint.blend),
        MANO_TEXT_ALIGN_LEFT, MANO_RECORDING_ROW_FIRST_LINE,
        MANO_FONT_FACE_BODY);

    room_style.ellipsis = true;

    mano_text_engine_draw(
        mano_surface_painter_text(mano_frame_surfaces(frame)),
        mano_surface_painter_draw(mano_frame_surfaces(frame)), room,
        strlen(room),
        (mano_rect_t){.x = box.x + MANO_RECORDING_ROW_TEXT_PADDING,
                      .y = line_top,
                      .w = room_width,
                      .h = MANO_RECORDING_ROW_FIRST_LINE},
        &room_style);

    mano_text_style_t map_style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE, mano_theme_secondary, MANO_TEXT_ALIGN_RIGHT,
        MANO_RECORDING_ROW_FIRST_LINE, MANO_FONT_FACE_BODY);

    map_style.ellipsis = true;

    const char *map_name =
        entry->meta.map_name == NULL ? "" : entry->meta.map_name;

    mano_text_engine_draw(
        mano_surface_painter_text(mano_frame_surfaces(frame)),
        mano_surface_painter_draw(mano_frame_surfaces(frame)), map_name,
        strlen(map_name),
        (mano_rect_t){.x = box.x + MANO_RECORDING_ROW_TEXT_PADDING +
                           room_width + MANO_RECORDING_ACTION_GAP,
                      .y = line_top,
                      .w = map_width,
                      .h = MANO_RECORDING_ROW_FIRST_LINE},
        &map_style);

    const char *stamp = mano_recording_wall_clock_text(
        mano_recording_wall_clock_instance(), entry->meta.start_ms);

    const mano_text_style_t stamp_style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE, mano_theme_secondary, MANO_TEXT_ALIGN_LEFT,
        MANO_RECORDING_ROW_SECOND_LINE, MANO_FONT_FACE_BODY);

    mano_text_engine_draw(
        mano_surface_painter_text(mano_frame_surfaces(frame)),
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        stamp == NULL ? "" : stamp, stamp == NULL ? 0U : strlen(stamp),
        (mano_rect_t){.x = box.x + MANO_RECORDING_ROW_TEXT_PADDING,
                      .y = line_top + MANO_RECORDING_ROW_FIRST_LINE,
                      .w = text_width,
                      .h = MANO_RECORDING_ROW_SECOND_LINE},
        &stamp_style);

    return paint.pressed;
}

void mano_recording_list_column_draw_actions(
    const mano_game_t *game, const mano_frame_t *frame,
    mano_recording_manager_state_t *state, const mano_action_group_t *group,
    mano_point_t origin, float opacity) {
    size_t count = 0U;

    const char *const *labels =
        mano_recording_list_column_action_labels(&count);

    if (labels == NULL) {
        return;
    }

    static const char *const ids[MANO_RECORDING_ACTION_COUNT] = {
        "recording-rename", "recording-delete", "recording-import",
        "recording-export"};

    const mano_recording_flow_t *flow = mano_game_recordings(game);

    const mano_library_t *library =
        flow == NULL ? NULL : mano_recording_flow_library(flow);

    const size_t entries =
        library == NULL ? 0U : mano_library_entries(library)->count;

    const bool busy = library != NULL && (mano_library_scanning(library) ||
                                          mano_library_busy(library));

    const bool selected = entries > 0U && state->selected < entries;

    const bool enabled[MANO_RECORDING_ACTION_COUNT] = {
        selected && !busy, selected && !busy, !busy, selected && !busy};

    for (size_t i = 0U; i < count && i < MANO_RECORDING_ACTION_COUNT; ++i) {
        const mano_button_style_t style = {.disabled = !enabled[i],
                                           .alpha = opacity};

        const mano_rect_t box = mano_action_group_cell(group, origin, i);
        const char *label = labels[i];

        const bool pressed = mano_button_widget_button(
            mano_frame_buttons(frame), mano_widget_key(ids[i], strlen(ids[i])),
            box, label, label == NULL ? 0U : strlen(label), &style);

        if (!pressed || !enabled[i]) {
            continue;
        }

        switch (i) {
        case 0: {
            const char *name =
                mano_library_entries(library)->items[state->selected].name;

            mano_screen_store_text(state->name, sizeof(state->name),
                                   name == NULL ? "" : name,
                                   name == NULL ? 0U : strlen(name));

            state->name_focus = true;
            state->rename_open = true;
            mano_fade_sync(&state->rename_modal, true);
            break;
        }
        case 1:
            state->delete_open = true;
            mano_fade_sync(&state->delete_modal, true);
            break;
        case 2:
            state->pending_action = MANO_RECORDING_MANAGER_ACTION_IMPORT;

            mano_dialog_host_open_dialog(
                mano_game_dialogs(game), MANO_DIALOG_KIND_RECORDING_IMPORT,
                "recordingFilter", sizeof("recordingFilter") - 1U,
                "manoteterecord", sizeof("manoteterecord") - 1U);

            break;

        case 3: {
            state->pending_action = MANO_RECORDING_MANAGER_ACTION_EXPORT;

            mano_recording_flow_set_recording_export_index(
                mano_game_recordings(game), state->selected);

            const char *name =
                mano_library_entries(library)->items[state->selected].name;

            const size_t name_size = name == NULL ? 0U : strlen(name);
            const size_t ext_size = sizeof(MANO_PACKAGE_EXTENSION) - 1U;
            char *suggested = malloc(name_size + ext_size + 1U);

            if (suggested != NULL) {
                if (name_size != 0U) {
                    memcpy(suggested, name, name_size);
                }

                memcpy(suggested + name_size, MANO_PACKAGE_EXTENSION,
                       ext_size + 1U);

                mano_dialog_host_open_save_dialog(
                    mano_game_dialogs(game), MANO_DIALOG_KIND_RECORDING_EXPORT,
                    "recordingFilter", sizeof("recordingFilter") - 1U,
                    "manoteterecord", sizeof("manoteterecord") - 1U, suggested,
                    name_size + ext_size);

                free(suggested);
            }

            break;
        }
        default:
            break;
        }
    }
}
