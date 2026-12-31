#include "manotete/game/ui/settings.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/screen_router_types.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/settings_page.h"

void mano_screen_host_draw_settings(const mano_screen_host_t *host) {
    mano_game_t *game = mano_screen_host_owner(host);
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));

    mano_draw_list_fill(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_surface_painter_viewport(mano_frame_surfaces(frame)),
        mano_theme_backdrop);

    mano_settings_state_t **slot = mano_game_settings_view_slot(game);

    if (*slot == NULL) {
        *slot = calloc(1U, sizeof(**slot));

        if (*slot == NULL) {
            return;
        }

        (*slot)->tab_fade = 1.0F;
    }

    mano_settings_state_t *state = *slot;
    const bool settled = mano_settings_page_settled(state);

    if (settled && mano_screen_escape_pressed(frame)) {
        if (mano_focus_state_focus_id(mano_frame_focus(frame)) != 0U) {
            (void)mano_screen_consume_escape(frame);
            mano_focus_state_set_focus_id(mano_frame_focus(frame), 0U);
        } else if (state->display_dropdown.open ||
                   state->language_dropdown.open) {
            (void)mano_screen_consume_escape(frame);
            state->display_dropdown.open = false;
            state->language_dropdown.open = false;
        }
    }

    const char *title = mano_locale_tr(mano_locale_instance(), "menuSettings",
                                       sizeof("menuSettings") - 1U);

    const bool back = mano_screen_page_header(
        frame, title, title == NULL ? 0U : strlen(title), true, 1.0F);

    if (settled && back) {
        mano_game_save_settings(game);
        mano_game_set_screen(game, MANO_SCREEN_MENU);
    }

    mano_settings_page_draw(game, state, settled);
}
