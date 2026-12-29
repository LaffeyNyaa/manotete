#include "manotete/game/ui/script_export.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/screen_router_types.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/interactivity_scope.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export_dialog.h"
#include "manotete/game/ui/script_export_layout.h"
#include "manotete/game/ui/script_export_progress_dialog.h"
#include "manotete/game/video/export_job.h"

static void mano_script_export_store(char **dest, const char *text,
                                     size_t size) {
    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return;
    }

    if (text != NULL && size > 0) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    free(*dest);
    *dest = copy;
}

mano_text_result_t mano_script_export_dialog_default_path(mano_game_t *game) {
    const mano_text_result_t root = mano_paths_pref_directory();

    if (root.status != MANO_OK || root.text == NULL) {
        return root;
    }

    const mano_script_document_t *script =
        game != NULL
            ? mano_script_editor_host_current_script(mano_game_script_ui(game))
            : NULL;

    const char *name =
        script != NULL && script->name != NULL ? script->name : "video";

    const size_t name_size = strlen(name);
    size_t clean_size = 0;
    char *clean = malloc(name_size + 5U);

    if (clean == NULL) {
        free(root.text);
        mano_text_result_t fail = {MANO_ERR_ALLOC, NULL};
        return fail;
    }

    for (size_t i = 0; i < name_size; ++i) {
        const unsigned char c = (unsigned char)name[i];

        const bool safe = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                          (c >= '0' && c <= '9') || c == '_' || c == '-' ||
                          c == ' ';

        if (safe) {
            clean[clean_size++] = (char)c;
        }
    }

    memcpy(clean + clean_size, ".mp4", 5U);
    clean_size += 4U;

    const size_t root_size = strlen(root.text);

    const bool separator = root_size > 0 && root.text[root_size - 1U] != '/' &&
                           root.text[root_size - 1U] != '\\';

    char *full = malloc(root_size + (separator ? 1U : 0U) + clean_size + 1U);

    if (full == NULL) {
        free(clean);
        free(root.text);
        mano_text_result_t fail = {MANO_ERR_ALLOC, NULL};
        return fail;
    }

    memcpy(full, root.text, root_size);
    size_t at = root_size;

    if (separator) {
        full[at++] = '/';
    }

    memcpy(full + at, clean, clean_size + 1U);
    free(clean);
    free(root.text);
    mano_text_result_t result = {MANO_OK, full};
    return result;
}

bool mano_script_export_settings_open(const mano_game_t *game) {
    const mano_script_state_t *state = mano_game_script_view(game);

    if (state == NULL) {
        return false;
    }

    return mano_fade_alive(
        &mano_script_state_video_export_const(state)->settings);
}

void mano_script_export_dialog_open(mano_game_t *game,
                                    mano_script_state_t *state) {
    if (state == NULL || !mano_video_export_job_supported()) {
        return;
    }

    mano_video_export_session_t *session =
        mano_script_state_video_export(state);

    if (mano_script_state_preview_active(state) || session->job != NULL ||
        session->settings_open || mano_script_export_settings_open(game)) {
        return;
    }

    if (session->path == NULL || session->path[0] == '\0') {
        const mano_text_result_t path =
            mano_script_export_dialog_default_path(game);

        if (path.status == MANO_OK && path.text != NULL) {
            mano_script_export_store(&session->path, path.text,
                                     strlen(path.text));
        }

        free(path.text);
    }

    if (session->resolution < 0) {
        session->resolution = 0;
    }

    if (session->resolution >= MANO_SCRIPT_EXPORT_RESOLUTION_COUNT) {
        session->resolution = MANO_SCRIPT_EXPORT_RESOLUTION_COUNT - 1;
    }

    if (session->frame_rate < 0) {
        session->frame_rate = 0;
    }

    if (session->frame_rate >= MANO_SCRIPT_EXPORT_FRAME_RATE_COUNT) {
        session->frame_rate = MANO_SCRIPT_EXPORT_FRAME_RATE_COUNT - 1;
    }

    session->resolution_open = false;
    session->frame_rate_open = false;
    session->cancelling = false;
    session->overwrite_pending = false;
    mano_fade_reset(&session->overwrite);
    mano_fade_reset(&session->settings);
    mano_fade_sync(&session->settings, true);
    session->settings_open = true;
}

void mano_script_export_dialog_dismiss_settings(mano_script_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_video_export_session_t *session =
        mano_script_state_video_export(state);

    mano_fade_sync(&session->settings, false);
    session->resolution_open = false;
    session->frame_rate_open = false;
    session->overwrite_pending = false;
}

void mano_script_export_dismiss_overwrite(mano_game_t *game) { (void)game; }

void mano_script_export_dialog_draw_settings(mano_game_t *game,
                                             mano_script_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_video_export_session_t *session =
        mano_script_state_video_export(state);

    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    mano_script_export_dialog_advance(session, frame);

    if (!mano_fade_visible(&session->settings)) {
        return;
    }

    const float opacity = mano_fade_alpha(&session->settings);

    const bool prompt_shown =
        session->overwrite_pending || mano_fade_visible(&session->overwrite);

    const bool interactive =
        mano_fade_revealed(&session->settings) && !prompt_shown;

    const char *title = mano_script_tr("videoExportSettings");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){MANO_SCRIPT_EXPORT_SETTINGS_WIDTH,
                              MANO_SCRIPT_EXPORT_SETTINGS_HEIGHT, 0.0F},
        title, strlen(title), opacity, interactive);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t content = mano_dialog_window_content(shell);

    mano_interactivity_scope_t scope =
        mano_interactivity_scope_begin(frame, interactive);

    mano_panel_block_t *block = mano_panel_block_create(frame);

    if (block != NULL) {
        mano_script_export_dialog_draw_setting_rows(frame, game, session, block,
                                                    content, opacity);

        mano_script_export_dialog_draw_settings_footer(game, session, frame,
                                                       content, opacity);

        mano_panel_block_destroy(block);
    }

    mano_interactivity_scope_end(&scope);
    mano_dialog_window_destroy(shell);
    mano_script_export_dialog_draw_overwrite_prompt(game, session, frame);
}

void mano_script_export_progress_dialog_update(mano_game_t *game) {
    mano_script_state_t *state = mano_game_script_view(game);

    if (state == NULL) {
        return;
    }

    mano_video_export_session_t *session =
        mano_script_state_video_export(state);

    if (session->job == NULL) {
        return;
    }

    if (mano_screen_router_current_screen(mano_game_screens(game)) !=
        MANO_SCREEN_SCRIPT_EDIT) {
        mano_video_export_job_cancel(session->job);
    }

    const mano_video_export_phase_t phase =
        mano_video_export_job_update(session->job, game);

    if (phase == MANO_VIDEO_EXPORT_PHASE_PREPARING ||
        phase == MANO_VIDEO_EXPORT_PHASE_RENDERING ||
        phase == MANO_VIDEO_EXPORT_PHASE_FINISHING) {
        return;
    }

    mano_fade_sync(&session->progress, false);

    if (!mano_fade_settled(&session->progress)) {
        return;
    }

    mano_screen_host_report_result(mano_game_screens_ui(game));
    mano_video_export_job_destroy(session->job);
    session->job = NULL;
    session->cancelling = false;
    mano_script_export_store(&session->progress_title, "", 0);
}
