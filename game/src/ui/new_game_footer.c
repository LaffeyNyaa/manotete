#include "manotete/game/ui/new_game_footer.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/ui/new_game_metrics.h"
#include "manotete/game/ui/new_game_online.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state_join.h"

static void draw_start_hint(mano_frame_t *frame,
                            const mano_lobby_state_t *lobby, bool map_selected,
                            bool map_has_scenes, mano_rect_t message_box) {
    const char *hint = NULL;
    size_t hint_size = 0U;

    if (lobby->message[0] == '\0') {
        if (!map_selected) {
            hint = mano_locale_tr(mano_locale_instance(), "hintSelectMap", 13);
            hint_size = strlen(hint);
        } else if (!map_has_scenes) {
            hint =
                mano_locale_tr(mano_locale_instance(), "hintMapNoScenes", 15);

            hint_size = strlen(hint);
        }
    }

    if (hint != NULL) {
        mano_screen_label_elided(frame, message_box, hint, hint_size,
                                 MANO_THEME_BODY_SIZE, mano_theme_secondary,
                                 MANO_TEXT_ALIGN_LEFT);
    }
}

void mano_new_game_footer_drop_role_modals(const mano_game_t *game,
                                           mano_new_game_state_t *state) {
    state->role_add_open = false;
    state->role_add_choice = (mano_dropdown_state_t){0};
    state->role_list_cancelled = false;
    mano_lobby_state_t *lobby = mano_lobby_form_state(mano_game_lobby(game));

    if (lobby != NULL) {
        lobby->role_list_open = false;
    }
}

void mano_new_game_footer_draw(const mano_frame_t *frame,
                               const mano_game_t *game, mano_rect_t footer,
                               bool map_selected, bool map_has_scenes,
                               bool ready) {
    const mano_lobby_state_t *lobby =
        mano_lobby_form_state_const(mano_game_lobby(game));

    const char *message = lobby != NULL ? lobby->message : "";
    const size_t message_size = strlen(message);

    const mano_rect_t hint_box = {
        .x = footer.x,
        .y = footer.y,
        .w = footer.w - MANO_NEW_GAME_START_WIDTH - MANO_NEW_GAME_CONTENT_GAP >
                     0.0F
                 ? footer.w - MANO_NEW_GAME_START_WIDTH -
                       MANO_NEW_GAME_CONTENT_GAP
                 : 1.0F,
        .h = footer.h,
    };

    if (message_size > 0U) {
        mano_screen_label_elided(frame, hint_box, message, message_size,
                                 MANO_THEME_BODY_SIZE, mano_theme_error,
                                 MANO_TEXT_ALIGN_LEFT);
    } else {
        draw_start_hint(frame, lobby, map_selected, map_has_scenes, hint_box);
    }

    const mano_button_style_t style = {
        .primary = true,
        .disabled = !ready,
        .font_size = MANO_THEME_BODY_SIZE,
        .alpha = 1.0F,
    };

    const mano_rect_t start = {
        .x = mano_rect_right(footer) - MANO_NEW_GAME_START_WIDTH,
        .y = footer.y,
        .w = MANO_NEW_GAME_START_WIDTH,
        .h = MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    const char *label =
        mano_locale_tr(mano_locale_instance(), "commonStart", 11);

    if (mano_button_widget_button(mano_frame_buttons(frame),
                                  mano_widget_key("new-start", 9), start, label,
                                  strlen(label), &style) &&
        ready) {
        mano_new_game_state_t *state = mano_game_new_view(game);

        if (state != NULL) {
            mano_new_game_footer_drop_role_modals(game, state);
            mano_new_game_online_close_voices(mano_game_lobby_ui(game), state);
        }

        mano_game_start_host(game);
    }
}
