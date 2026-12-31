#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/lobby_dialogs.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/lobby_join_panel.h"
#include "manotete/game/ui/lobby_list.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/server_list_page.h"
#include "manotete/game/ui/state_join.h"

static int desired_variant(const mano_game_t *game) {
    const mano_session_t *current = mano_game_session(game);

    if (current == NULL) {
        return MANO_LOBBY_JOIN_VARIANT_FORM;
    }

    switch (mano_session_stage(current)) {
    case MANO_SESSION_STAGE_PREVIEW:
        return MANO_LOBBY_JOIN_VARIANT_PREVIEW;
    case MANO_SESSION_STAGE_CLOSED:
        return MANO_LOBBY_JOIN_VARIANT_FAILED;
    default:
        return MANO_LOBBY_JOIN_VARIANT_CONNECTING;
    }
}

void mano_lobby_host_draw_join(const mano_lobby_host_t *host) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));

    mano_draw_list_fill(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame)),
        mano_theme_backdrop);

    mano_join_state_t **slot = mano_game_join_view_slot(game);

    if (*slot == NULL) {
        *slot = calloc(1U, sizeof(**slot));

        if (*slot != NULL) {
            mano_join_state_init(*slot);
        }
    }

    mano_join_state_t *view = *slot;

    if (view == NULL) {
        return;
    }

    const bool dialog_open = mano_server_dialogs_open(view);
    const bool interactive = !dialog_open && !view->leave_pending;

    const char *title =
        mano_locale_tr(mano_locale_instance(), "menuJoinGame", 12);

    if (interactive && mano_screen_escape_pressed(frame)) {
        mano_game_set_screen(game, MANO_SCREEN_MENU);
    }

    mano_input_block_t *header_guard =
        mano_input_block_create_interactive(frame, !dialog_open);

    const bool back = mano_screen_page_header(frame, title, strlen(title),
                                              !view->leave_pending, 1.0F);

    mano_input_block_destroy(header_guard);

    if (back) {
        mano_game_set_screen(game, MANO_SCREEN_MENU);
    }

    const int wanted = desired_variant(game);

    const float delta = mano_frame_metrics_dt(mano_frame_metrics_of(frame));

    mano_lobby_join_panel_advance_view(game, view, wanted, delta);

    const float opacity = mano_fade_alpha(&view->fade);

    const bool ready =
        interactive && view->variant == wanted && view->fade.current >= 1.0F;

    if (view->variant == MANO_LOBBY_JOIN_VARIANT_FORM && !view->refreshed) {
        view->refreshed = true;
        mano_server_list_page_refresh(game);
    }

    mano_input_block_t *guard =
        mano_input_block_create_interactive(frame, ready);

    if (view->variant == MANO_LOBBY_JOIN_VARIANT_FORM) {
        mano_lobby_host_draw_server_list(host, opacity, ready);
    } else {
        mano_lobby_join_panel_draw_joined_panel(
            game, view, frame, (mano_lobby_join_variant_t)view->variant,
            opacity);
    }

    mano_input_block_destroy(guard);

    mano_lobby_join_panel_draw_server_dialogs(game, frame, view);
    mano_screen_advance_fade(frame, &view->add_modal);
    mano_screen_advance_fade(frame, &view->delete_modal);
}
