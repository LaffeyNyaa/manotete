#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/lobby_loading_panel.h"
#include "manotete/game/ui/screen.h"

void mano_lobby_host_draw_loading(const mano_lobby_host_t *host) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    mano_session_t *current = mano_game_session(game);
    bool leaving = false;

    mano_draw_list_fill(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame)),
        mano_theme_backdrop);

    if (current == NULL) {
        mano_game_set_screen(game, MANO_SCREEN_MENU);
        return;
    }

    const mano_session_context_t *context = mano_session_context(current);

    if (mano_session_stage(current) == MANO_SESSION_STAGE_PLAYING) {
        mano_game_set_screen(game, MANO_SCREEN_PLAY_STATE);
        leaving = true;
    } else if (mano_session_stage(current) == MANO_SESSION_STAGE_PREVIEW &&
               !context->claim_requested &&
               !mano_screen_router_transition_pending(
                   mano_game_screens(game))) {
        mano_game_set_screen(game, MANO_SCREEN_ROLE_SELECT);
        leaving = true;
    }

    if (leaving) {
        mano_focus_state_set_interactive(mano_frame_focus(frame), false);
    }

    const char *title =
        mano_locale_tr(mano_locale_instance(), "loadingTitle", 13);

    if (mano_screen_page_header(frame, title, strlen(title), true, 1.0F) &&
        !leaving) {
        mano_game_set_screen(game, MANO_SCREEN_MENU);
    }

    if (!leaving && mano_screen_escape_pressed(frame)) {
        mano_game_set_screen(game, MANO_SCREEN_MENU);
    }

    if (mano_session_stage(current) == MANO_SESSION_STAGE_CLOSED) {
        mano_lobby_loading_panel_draw_closed(frame, current);
        return;
    }

    mano_lobby_loading_panel_draw_progress(frame, current);
}
