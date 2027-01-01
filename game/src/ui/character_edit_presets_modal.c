#include "manotete/game/ui/character_edit_presets_modal.h"

#include <math.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/character.h"
#include "manotete/game/ui/character_edit_presets.h"
#include "manotete/game/ui/character_edit_presets_modal_list.h"
#include "manotete/game/ui/character_edit_presets_modal_pane.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/presets_modal_page.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/voice_preview.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

typedef struct mano_presets_body_ctx {
    mano_game_t *game;
    mano_character_t *entry;
    mano_character_state_t *view;
} mano_presets_body_ctx_t;

static void draw_names(void *user, mano_frame_t *frame,
                       const mano_preset_list_t *presets,
                       size_t *selected_index, mano_rect_t list_area,
                       float body_bottom, bool ready, float alpha) {
    (void)presets;
    mano_presets_body_ctx_t *ctx = user;
    bool pressed = false;
    size_t pressed_index = 0U;

    mano_character_edit_draw_preset_names(
        ctx->game, frame, ctx->entry, ctx->view, list_area, body_bottom, ready,
        alpha, &pressed, &pressed_index);

    if (pressed) {
        if (pressed_index != *selected_index) {
            mano_character_edit_reset_preset_editors(frame);
        }

        *selected_index = pressed_index;
        ctx->view->preset_index = pressed_index;
        mano_game_character_editor(ctx->game)->presets_message[0] = '\0';
    }
}

static void draw_detail(void *user, mano_frame_t *frame,
                        const mano_preset_list_t *presets,
                        size_t selected_index, mano_rect_t pane,
                        float body_bottom, bool ready, float alpha) {
    (void)presets;
    (void)selected_index;
    mano_presets_body_ctx_t *ctx = user;

    mano_character_edit_draw_preset_detail(ctx->game, frame, ctx->entry,
                                           ctx->view, pane, body_bottom, ready,
                                           alpha);
}

static void sync_preview(void *user, size_t selected_index, bool ready) {
    mano_presets_body_ctx_t *ctx = user;
    (void)selected_index;

    mano_character_edit_sync_preset_preview(ctx->game, ctx->entry, ctx->view,
                                            ready);
}

void mano_character_edit_draw_presets_modal(const mano_game_t *game,
                                            const mano_frame_t *frame,
                                            float opacity, bool interactive) {
    mano_character_editor_state_t *editor = mano_game_character_editor(game);
    mano_character_t *entry = mano_game_current_character(game);
    mano_character_state_t *view = mano_game_character_view(game);

    if (view != NULL && view->preset_preview != NULL) {
        mano_voice_preview_update(
            view->preset_preview,
            mano_frame_metrics_dt(mano_frame_metrics_of(frame)));

        if (mano_voice_preview_failed(view->preset_preview)) {
            mano_character_edit_set_presets_message(
                game, "errVoiceUnreadable", sizeof("errVoiceUnreadable") - 1U);
        }
    }

    if (entry == NULL || view == NULL) {
        if (view != NULL && view->preset_preview != NULL) {
            mano_voice_preview_stop(view->preset_preview);
        }

        return;
    }

    const float alpha = mano_modal_alpha(opacity);
    mano_presets_modal_page_clamp_index(&entry->presets, &view->preset_index);

    const mano_presets_modal_metrics_t metrics =
        mano_presets_modal_page_measure_modal(
            frame,
            (float)mano_frame_metrics_dp_height(mano_frame_metrics_of(frame)) -
                (MANO_SCREEN_PAGE_PADDING_Y * 2.0F));

    const char *title = TR("presetsTitle");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){MANO_PRESETS_PANEL_WIDTH, metrics.height,
                              MANO_SCREEN_PAGE_PADDING_Y},
        title, title != NULL ? strlen(title) : 0U, opacity,
        interactive && alpha >= 1.0F);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t content = mano_dialog_window_content(shell);
    const bool ready = mano_dialog_window_ready(shell);

    const float footer_top =
        mano_rect_bottom(content) - MANO_THEME_MODAL_FOOTER_HEIGHT;

    const float message_top = fmaxf(
        content.y, footer_top - MANO_CHARACTER_MESSAGE_GAP - metrics.line);

    const float body_bottom = message_top - MANO_CHARACTER_MESSAGE_GAP;
    const float body_top = content.y + MANO_PRESETS_BODY_GAP;

    mano_presets_body_ctx_t ctx = {game, entry, view};

    const mano_presets_modal_callbacks_t callbacks = {
        .draw_names = draw_names,
        .draw_detail = draw_detail,
        .sync_preview = sync_preview,
        .user = &ctx,
    };

    mano_presets_modal_page_draw_body(
        frame, &entry->presets, &view->preset_index, content, body_top,
        body_bottom, alpha, ready, body_bottom - body_top >= metrics.detail_min,
        &callbacks);

    const mano_preset_footer_place_t place = {footer_top, message_top,
                                              metrics.line};

    const char *message = editor->presets_message;

    const mano_presets_modal_action_t action =
        mano_presets_modal_page_draw_footer(frame, message, strlen(message),
                                            content, &place, alpha, ready);

    if (action == MANO_PRESETS_MODAL_ACTION_CONFIRM) {
        mano_character_edit_confirm_presets_modal(game);
    } else if (action == MANO_PRESETS_MODAL_ACTION_CANCEL) {
        mano_character_edit_close_presets_modal(game);
    }

    mano_dialog_window_destroy(shell);
}
