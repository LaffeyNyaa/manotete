#include "manotete/game/ui/about.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/about_page.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/ui_text.h"

#define MANO_ABOUT_LEFT_SHARE 0.3F
#define MANO_ABOUT_BODY_GAP 16.0F
#define MANO_ABOUT_COLUMN_GAP 16.0F
#define MANO_ABOUT_PANEL_PADDING 16.0F

void mano_about_state_init(mano_about_state_t *state) {
    memset(state, 0, sizeof(*state));
    state->document_phase = MANO_ABOUT_DOCUMENT_PHASE_NONE;

    state->document_fade = (mano_fade_t){
        .current = 1.0F,
        .target = 1.0F,
        .speed = 1.0F / MANO_ABOUT_DOCUMENT_FADE_IN_SECONDS,
    };
}

void mano_about_state_destroy(mano_about_state_t *state) {
    if (state == NULL) {
        return;
    }

    free(state->document_text);
    state->document_text = NULL;
}

void mano_about_state_set_document_text(mano_about_state_t *state,
                                        const char *text, size_t size) {
    if (mano_ui_text_replace(&state->document_text, text, size) != MANO_OK) {
        return;
    }

    state->document_text_width = 0.0F;
}

void mano_screen_host_draw_about(const mano_screen_host_t *host) {
    mano_game_t *game = mano_screen_host_owner(host);
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    mano_surface_painter_t *painter = mano_frame_surfaces(frame);

    mano_draw_list_fill(
        mano_surface_painter_draw(painter),
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame)),
        mano_theme_backdrop);

    const char *title = mano_locale_tr(mano_locale_instance(), "menuAbout", 9);

    if (mano_screen_page_header(frame, title, strlen(title), true, 1.0F) ==
        MANO_OK) {
        mano_game_set_screen(game, MANO_SCREEN_MENU);
    }

    const mano_rect_t body = mano_screen_page_body(frame, MANO_ABOUT_BODY_GAP);
    const float height = body.h > 0.0F ? body.h : 0.0F;
    const float left_width = roundf(body.w * MANO_ABOUT_LEFT_SHARE);

    const mano_rect_t left_panel = {
        .x = body.x, .y = body.y, .w = left_width, .h = height};

    const mano_rect_t right_panel = {
        .x = mano_rect_right(left_panel) + MANO_ABOUT_COLUMN_GAP,
        .y = body.y,
        .w = mano_rect_right(body) - mano_rect_right(left_panel) -
             MANO_ABOUT_COLUMN_GAP,
        .h = height,
    };

    mano_screen_page_panel(frame, left_panel);
    mano_screen_page_panel(frame, right_panel);

    const mano_edge_insets_t padding = {
        .left = MANO_ABOUT_PANEL_PADDING,
        .top = MANO_ABOUT_PANEL_PADDING,
        .right = MANO_ABOUT_PANEL_PADDING,
        .bottom = MANO_ABOUT_PANEL_PADDING,
    };

    const char *version = mano_game_version(game);

    mano_about_page_draw_license_list(frame, mano_game_about(game),
                                      mano_rect_inset(left_panel, padding),
                                      version, strlen(version));

    mano_about_page_draw_document(frame, mano_game_about(game),
                                  mano_rect_inset(right_panel, padding));
}
