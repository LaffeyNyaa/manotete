#include "manotete/game/ui/new_game_view.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/new_game_footer.h"
#include "manotete/game/ui/new_game_host_form.h"
#include "manotete/game/ui/new_game_map_panel.h"
#include "manotete/game/ui/new_game_metrics.h"
#include "manotete/game/ui/new_game_online.h"
#include "manotete/game/ui/new_game_roles.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/state_join.h"

bool mano_new_game_view_handle_escape(const mano_frame_t *frame,
                                      const mano_game_t *game,
                                      mano_new_game_state_t *state) {
    if (!mano_screen_consume_escape(frame)) {
        return false;
    }

    const mano_focus_state_t *focus = mano_frame_focus(frame);

    if (mano_focus_state_text_focus_id(focus) != 0U) {
        mano_focus_state_clear_text_focus(mano_frame_focus(frame));
        return true;
    }

    if (mano_focus_state_focus_id(focus) != 0U) {
        mano_focus_state_set_focus_id(mano_frame_focus(frame), 0U);
        return true;
    }

    if (state->role_add_open && state->role_add_choice.open) {
        state->role_add_choice.open = false;
        return true;
    }

    if (mano_online_api_dropdown_open(&state->online,
                                      MANO_ONLINE_CONFIG_DIALOG_TTS) ||
        mano_online_api_dropdown_open(&state->online,
                                      MANO_ONLINE_CONFIG_DIALOG_MT) ||
        mano_online_api_dropdown_open(&state->online,
                                      MANO_ONLINE_CONFIG_DIALOG_BOTS)) {
        for (int index = 0; index < 3; ++index) {
            mano_online_api_close_dropdowns(&state->online,
                                            (mano_online_config_dialog_t)index);
        }

        return true;
    }

    if (state->floor_open) {
        state->floor_open = false;
        return true;
    }

    if (state->role_add_open) {
        mano_new_game_roles_close_role_add_modal(state);
        return true;
    }

    const mano_lobby_state_t *lobby =
        mano_lobby_form_state_const(mano_game_lobby(game));

    if (lobby != NULL && lobby->role_list_open) {
        mano_lobby_host_cancel_role_modal(mano_game_lobby_ui(game));
        return true;
    }

    if (mano_online_api_is_open(&state->online)) {
        mano_online_api_close(&state->online);
        return true;
    }

    mano_game_set_screen(game, MANO_SCREEN_MENU);
    return true;
}

void mano_new_game_view_draw_page(const mano_frame_t *frame,
                                  const mano_game_t *game,
                                  const mano_new_game_state_t *state,
                                  const mano_voice_row_state_t *rows,
                                  mano_new_game_page_flags_t flags) {
    (void)state;

    mano_input_block_t *block =
        mano_input_block_create_interactive(frame, !flags.modal_open);

    const char *title =
        mano_locale_tr(mano_locale_instance(), "menuNewGame", 11);

    if (mano_screen_page_header(frame, title, strlen(title), true, 1.0F)) {
        mano_new_game_footer_drop_role_modals(game, state);
        mano_new_game_online_close_voices(mano_game_lobby_ui(game), state);
        mano_game_set_screen(game, MANO_SCREEN_MENU);
    }

    const mano_rect_t body = mano_screen_page_area(frame);

    const float panels_top =
        body.y + MANO_SCREEN_HEADER_HEIGHT + MANO_NEW_GAME_CONTENT_GAP;

    const float footer_top = body.y + body.h - MANO_THEME_MODAL_FOOTER_HEIGHT;

    const float panels_height =
        footer_top - MANO_NEW_GAME_CONTENT_GAP - panels_top;

    const float left_width = body.w * MANO_NEW_GAME_LEFT_SHARE;

    const mano_rect_t left_panel = {
        .x = body.x,
        .y = panels_top,
        .w = left_width,
        .h = panels_height,
    };

    const mano_rect_t right_panel = {
        .x = body.x + left_width + MANO_NEW_GAME_PANEL_GAP,
        .y = panels_top,
        .w = body.w - left_width - MANO_NEW_GAME_PANEL_GAP,
        .h = panels_height,
    };

    const mano_panel_look_t left_look = {
        .face = mano_theme_surface,
        .line = mano_theme_border,
    };

    const mano_panel_look_t right_look = {
        .face = mano_theme_panel,
        .line = mano_theme_border,
    };

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), left_panel,
                                       left_look, 1.0F);

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), right_panel,
                                       right_look, 1.0F);

    mano_new_game_host_form_draw(frame, game, state, left_panel, rows);
    mano_new_game_host_form_store_form(game, state);

    mano_new_game_map_panel_draw(frame, game, right_panel, flags.assets_ready,
                                 flags.reveal);

    const mano_lobby_state_t *lobby =
        mano_lobby_form_state_const(mano_game_lobby(game));
    const mano_map_list_t *maps = mano_store_maps(mano_game_data(game));
    const bool map_selected = lobby != NULL && lobby->map_selected &&
                              maps != NULL && lobby->map_index < maps->count;
    const bool map_has_scenes =
        map_selected && maps->items[lobby->map_index].scenes.count > 0U;
    const bool fields_filled = lobby != NULL && lobby->room_name[0] != '\0' &&
                               lobby->admin_password[0] != '\0';

    flags.map_selected = map_selected;
    flags.map_has_scenes = map_has_scenes;
    flags.ready =
        flags.assets_ready && map_selected && map_has_scenes && fields_filled;

    mano_new_game_footer_draw(
        frame, game,
        (mano_rect_t){.x = body.x,
                      .y = footer_top,
                      .w = body.w,
                      .h = MANO_THEME_MODAL_FOOTER_HEIGHT},
        flags.map_selected, flags.map_has_scenes, flags.ready);

    mano_input_block_destroy(block);
}

void mano_new_game_view_draw(const mano_game_t *game) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));

    mano_draw_list_fill(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame)),
        mano_theme_backdrop);

    mano_new_game_state_t **slot = mano_game_new_view_slot(game);

    if (*slot == NULL) {
        *slot = calloc(1U, sizeof(**slot));

        if (*slot != NULL) {
            mano_new_game_state_init(*slot);
        }
    }

    mano_new_game_state_t *state = *slot;

    if (state == NULL) {
        return;
    }

    if (!state->synced) {
        mano_new_game_host_form_sync_form(game, state);
        state->synced = true;
    }

    mano_lobby_host_prune_missing_roles(mano_game_lobby_ui(game));
    mano_new_game_host_form_store_form(game, state);
    mano_new_game_view_handle_escape(frame, game, state);

    mano_voice_row_state_t rows;
    memset(&rows, 0, sizeof(rows));

    if (mano_lobby_host_sync_voice_options(mano_game_lobby_ui(game), &rows)) {
        mano_game_save_settings(game);
    }

    bool assets_ready = state->maps_ready;

    if (!assets_ready) {
        assets_ready = mano_screen_host_screen_assets_ready(
            mano_game_screens_ui(game), MANO_SCREEN_NEW_GAME);

        state->maps_ready = assets_ready;
    }

    mano_fade_sync(&state->maps_fade, true);
    mano_screen_advance_fade(frame, &state->maps_fade);

    const float reveal =
        assets_ready ? mano_fade_alpha(&state->maps_fade) : 0.0F;

    const mano_lobby_state_t *lobby =
        mano_lobby_form_state_const(mano_game_lobby(game));

    const mano_map_list_t *maps = mano_store_maps(mano_game_data(game));

    const bool map_selected =
        lobby->map_selected && maps != NULL && lobby->map_index < maps->count;

    const bool map_has_scenes =
        map_selected && maps->items[lobby->map_index].scenes.count > 0U;

    const bool ready = assets_ready && map_selected && map_has_scenes &&
                       lobby->room_name[0] != '\0' &&
                       lobby->admin_password[0] != '\0';

    const mano_new_game_page_flags_t flags = {
        .modal_open =
            lobby->role_list_open || mano_online_api_is_open(&state->online),
        .assets_ready = assets_ready,
        .map_selected = map_selected,
        .map_has_scenes = map_has_scenes,
        .ready = ready,
        .reveal = reveal,
    };

    mano_new_game_view_draw_page(frame, game, state, &rows, flags);

    if (lobby->role_list_open) {
        mano_lobby_host_draw_role_modal(mano_game_lobby_ui(game), frame, state);
        mano_new_game_roles_draw_role_add_modal(frame, game, state);
    }

    mano_lobby_host_draw_online_modals(mano_game_lobby_ui(game), state);
}
