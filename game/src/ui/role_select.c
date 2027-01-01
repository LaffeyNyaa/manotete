#include "manotete/game/ui/role_select.h"

#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_net.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/role_grid_cache.h"
#include "manotete/game/ui/role_select_page.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state_join.h"

mano_role_select_boxes_t
mano_role_select_measure_boxes(const mano_frame_t *frame) {
    const mano_rect_t area = mano_screen_page_area(frame);

    const mano_rect_t header =
        mano_rect_take_top(&(mano_rect_t){area.x, area.y, area.w, area.h},
                           MANO_SCREEN_HEADER_HEIGHT);

    const float summary_height = MANO_ROLE_SUMMARY_GAP + MANO_ROLE_SUMMARY_LINE;

    const mano_rect_t body = mano_rect_take_top(
        &(mano_rect_t){area.x, header.y + header.h, area.w,
                       mano_rect_bottom(area) - (header.y + header.h)},
        summary_height);

    const mano_rect_t scroll = {
        body.x,
        body.y + MANO_ROLE_SCROLL_GAP,
        body.w,
        mano_rect_bottom(body) - MANO_ROLE_OBSERVER_BUTTON_HEIGHT -
            MANO_ROLE_OBSERVER_BUTTON_GAP - MANO_ROLE_SCROLL_GAP,
    };

    const mano_role_select_boxes_t boxes = {scroll, body};
    return boxes;
}

void mano_role_select_draw(const mano_game_t *game,
                           const mano_role_select_room_info_t *info,
                           const mano_role_grid_cache_t *cache,
                           const mano_playable_role_list_t *roles,
                           const mano_role_select_actions_t *actions) {
    if (game == NULL || info == NULL) {
        return;
    }

    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));

    const char *title =
        mano_locale_tr(mano_locale_instance(), "roleSelectTitle", 15);

    mano_draw_list_fill(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame)),
        mano_theme_backdrop);

    mano_input_block_t *guard =
        mano_input_block_create_interactive(frame, !info->leaving);

    const mano_role_select_boxes_t boxes =
        mano_role_select_measure_boxes(frame);

    if (mano_screen_page_header(frame, title, title != NULL ? strlen(title) : 0,
                                true, 1.0F) &&
        !info->leaving) {
        mano_game_set_screen(game, MANO_SCREEN_MENU);
    }

    const mano_point_t at = {boxes.body.x, boxes.body.y};

    mano_role_select_page_draw_summary(frame, info->room_name, info->map_name,
                                       info->present, info->limit, at);

    const mano_panel_look_t look = {mano_theme_panel, mano_theme_border,
                                    MANO_ROLE_SCROLL_RADIUS};

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), boxes.scroll,
                                       look, 1.0F);

    if (roles != NULL) {
        mano_role_select_page_draw_cards(game, frame, cache, roles, &boxes,
                                         actions, info->leaving);
    }

    mano_input_block_destroy(guard);
}

void mano_role_select_state_destroy(mano_role_select_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_role_grid_cache_destroy(state->cache);
    state->cache = NULL;
}

static void role_claim_action(void *user, const mano_playable_role_t *role) {
    mano_session_request_role(user, role);
}

static bool role_observe_action(void *user) {
    return mano_session_request_observer(user);
}

void mano_lobby_host_draw_role_select(const mano_lobby_host_t *host) {
    mano_game_t *game = host != NULL ? mano_lobby_host_owner(host) : NULL;

    if (game == NULL) {
        return;
    }

    mano_session_t *session = mano_game_session(game);

    if (session == NULL) {
        mano_game_set_screen(game, MANO_SCREEN_MENU);
        return;
    }

    const mano_session_stage_t stage = mano_session_stage(session);
    bool leaving = false;

    if (stage == MANO_SESSION_STAGE_PLAYING) {
        const mano_game_hooks_t *hooks = mano_game_hooks(game);

        if (hooks != NULL && hooks->reset_play != NULL) {
            hooks->reset_play(hooks->user);
        }

        mano_game_set_screen(game, MANO_SCREEN_PLAY_STATE);
        leaving = true;
    } else {
        const mano_session_context_t *ctx = mano_session_context(session);

        if (ctx != NULL && ctx->claim_requested &&
            stage != MANO_SESSION_STAGE_PREVIEW) {
            mano_game_set_screen(game, MANO_SCREEN_LOADING);
            leaving = true;
        }
    }

    mano_role_select_state_t **slot = mano_game_role_view_slot(game);

    if (slot == NULL) {
        return;
    }

    if (*slot == NULL) {
        *slot = calloc(1U, sizeof(**slot));

        if (*slot != NULL) {
            (*slot)->cache = mano_role_grid_cache_create();
        }
    }

    mano_role_select_state_t *state = *slot;

    if (state == NULL) {
        return;
    }

    const mano_play_room_t *room = mano_session_room_const(session);

    const mano_role_select_room_info_t info = {
        room != NULL ? room->room_name : "",
        room != NULL ? room->map_name : "",
        room != NULL ? (unsigned)room->players.count : 0U,
        room != NULL ? room->capacity : 0U,
        leaving,
    };

    const mano_role_select_actions_t actions = {
        role_claim_action,
        role_observe_action,
        session,
    };

    const mano_playable_role_list_t *roles =
        mano_role_grid_cache_synced_roles(state->cache, NULL, game);

    mano_role_select_draw(game, &info, state->cache, roles, &actions);
}
