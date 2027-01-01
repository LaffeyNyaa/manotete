#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/play_bots_view.h"
#include "manotete/game/ui/play_history_view.h"
#include "manotete/game/ui/play_items_admin.h"
#include "manotete/game/ui/play_menus.h"
#include "manotete/game/ui/play_notice_stack.h"
#include "manotete/game/ui/play_script_panel.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_stage.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

struct mano_play_view {
    mano_play_view_state_t state;
};

static void play_init_fade(mano_fade_t *fade, float speed) {
    fade->current = 0.0F;
    fade->target = 0.0F;
    fade->speed = speed;
}

mano_play_view_t *mano_play_view_create(void) {
    mano_play_view_t *view = calloc(1U, sizeof(*view));

    if (view == NULL) {
        return NULL;
    }

    mano_play_view_state_t *state = &view->state;
    play_init_fade(&state->characters, 8.0F);
    play_init_fade(&state->server, 8.0F);
    play_init_fade(&state->admin, 8.0F);
    play_init_fade(&state->admin_login, 8.0F);
    play_init_fade(&state->kick, 8.0F);
    play_init_fade(&state->bots, 8.0F);
    play_init_fade(&state->bots_add, 8.0F);
    play_init_fade(&state->broadcast, 8.0F);
    play_init_fade(&state->moderation_notice, 6.0F);
    play_init_fade(&state->history_view.fade, 8.0F);
    play_init_fade(&state->backpack.panel, 8.0F);
    play_init_fade(&state->backpack.give, 8.0F);
    play_init_fade(&state->backpack.detail, 8.0F);
    play_init_fade(&state->items_admin.items, 8.0F);
    play_init_fade(&state->items_admin.editor, 8.0F);
    play_init_fade(&state->items_admin.remove, 8.0F);
    play_init_fade(&state->menus.fade, 1.0F / MANO_PLAY_MENU_FADE_SECONDS);
    play_init_fade(&state->script_panel.fade, 8.0F);
    play_init_fade(&state->script_panel.add, 8.0F);
    play_init_fade(&state->script_panel.remove, 8.0F);
    play_init_fade(&state->script_panel.voice_status, 8.0F);
    state->tone = MANO_TTS_TONE_DEFAULT;
    return view;
}

void mano_play_view_destroy(mano_play_view_t *view) {
    if (view == NULL) {
        return;
    }

    mano_play_view_state_t *state = &view->state;
    mano_play_stage_state_release(&state->stage);
    mano_play_bots_view_state_release(&state->bots_view);
    mano_play_history_view_release(&state->history_view);
    mano_play_ui_notice_list_release(&state->notices_view.notices);
    mano_play_script_panel_state_release(&state->script_panel);
    mano_play_menus_release(&state->menus);
    mano_play_items_admin_state_release(&state->items_admin);
    mano_play_timeline_caption_release(&state->timeline_caption);
    mano_play_text_release(&state->chat);
    mano_play_text_release(&state->admin_password);
    mano_play_text_release(&state->broadcast_text);
    mano_play_text_release(&state->moderation_notice_text);
    mano_play_text_release(&state->expression_label);
    mano_play_text_release(&state->tone_label);
    mano_play_text_release(&state->send_label);
    mano_play_text_release(&state->elided_label);
    mano_play_text_release(&state->ping_text);
    free(view);
}

mano_play_view_state_t *mano_play_view_state(mano_play_view_t *view) {
    return view != NULL ? &view->state : NULL;
}

const mano_play_view_state_t *
mano_play_view_state_const(const mano_play_view_t *view) {
    return view != NULL ? &view->state : NULL;
}

void mano_play_view_update(mano_play_view_t *view, float dt) {
    if (view == NULL) {
        return;
    }

    mano_play_stage_advance_script_actors(&view->state.stage, dt);

    view->state.item_search_cooldown =
        fmaxf(0.0F, view->state.item_search_cooldown - dt);
}

bool mano_play_view_layer_open(const mano_play_view_t *view, size_t index) {
    if (view == NULL) {
        return false;
    }

    const mano_play_view_state_t *s = &view->state;

    switch (index) {
    case 0U:
        return s->history_view.open;
    case 1U:
        return s->characters_open;
    case 2U:
        return s->server_open;
    case 3U:
        return s->admin_open;
    case 4U:
        return s->admin_modal_open;
    case 5U:
        return s->kick_modal_open;
    case 6U:
        return s->bots_open;
    case 7U:
        return s->bots_add_open;
    case 8U:
        return s->broadcast_modal_open;
    case 9U:
        return s->script_panel.open;
    case 10U:
        return s->script_panel.add_open;
    case 11U:
        return s->script_panel.remove_open;
    case 12U:
        return s->items_admin.items_open;
    case 13U:
        return s->items_admin.editor_open;
    case 14U:
        return s->items_admin.remove_open;
    case 15U:
        return s->backpack.open;
    case 16U:
        return s->menus.move_open;
    case 17U:
        return s->menus.stand_open;
    case 18U:
        return s->menus.expression_open;
    case 19U:
        return s->menus.tone_open;
    case 20U:
        return s->menus.preset_open;
    case 21U:
        return s->menus.teleport_open;
    default:
        return false;
    }
}

void mano_play_view_layer_close(mano_play_view_t *view, size_t index) {
    if (view == NULL) {
        return;
    }

    mano_play_view_state_t *s = &view->state;

    switch (index) {
    case 0U:
        mano_play_history_view_hide(&s->history_view);
        break;
    case 1U:
        s->characters_open = false;
        break;
    case 2U:
        s->server_open = false;
        break;
    case 3U:
        s->admin_open = false;
        break;
    case 4U:
        s->admin_modal_open = false;
        mano_play_text_clear(&s->admin_password);
        break;
    case 5U:
        s->kick_modal_open = false;
        break;
    case 6U:
        s->bots_open = false;
        break;
    case 7U:
        s->bots_add_open = false;
        break;
    case 8U:
        s->broadcast_modal_open = false;
        mano_play_text_clear(&s->broadcast_text);
        break;
    case 9U:
        s->script_panel.open = false;
        s->script_panel.teleport_dropdown_open = false;
        break;
    case 10U:
        s->script_panel.add_open = false;
        s->script_panel.dropdown_open = false;
        mano_play_text_clear(&s->script_panel.add_choice);
        break;
    case 11U:
        s->script_panel.remove_open = false;
        break;
    case 12U:
        s->items_admin.items_open = false;
        break;
    case 13U:
        s->items_admin.editor_open = false;
        break;
    case 14U:
        s->items_admin.remove_open = false;
        break;
    case 15U:
        s->backpack.open = false;
        s->backpack.selected = 0U;
        s->backpack.strip_offset = 0.0F;
        s->backpack.strip_velocity = 0.0F;
        s->backpack.strip_target = 0.0F;
        break;
    case 16U:
        s->menus.move_open = false;
        break;
    case 17U:
        s->menus.stand_open = false;
        break;
    case 18U:
        s->menus.expression_open = false;
        break;
    case 19U:
        s->menus.tone_open = false;
        break;
    case 20U:
        s->menus.preset_open = false;
        break;
    case 21U:
        s->menus.teleport_open = false;
        break;
    default:
        break;
    }
}

void mano_play_view_close_return_menu_confirmation(const mano_game_t *game) {
    *mano_game_return_menu_confirm_open(game) = false;
    *mano_game_return_menu_confirm_alpha(game) = 0.0F;
}

void mano_play_view_draw_play_loading(const mano_frame_t *frame) {
    const mano_frame_metrics_t *metrics = mano_frame_metrics_of(frame);
    const float dp_height = (float)mano_frame_metrics_dp_height(metrics);
    const float dp_width = (float)mano_frame_metrics_dp_width(metrics);
    const mano_rect_t viewport = mano_frame_metrics_viewport(metrics);

    mano_draw_list_fill(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                        viewport, mano_theme_backdrop);

    const mano_rect_t box = {0.0F, (dp_height * 0.5F) - 20.0F, dp_width, 40.0F};
    const char *label = mano_play_tr("loadingTitle");

    (void)mano_screen_label(frame, box, label, strlen(label), 20,
                            mano_theme_secondary, MANO_TEXT_ALIGN_CENTER);

    mano_focus_state_set_blocked(mano_frame_focus(frame), true);
}
