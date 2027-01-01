#include "manotete/game/ui/play_items_backpack.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/item/item.h"
#include "manotete/game/item/item_identity.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/play_items_backpack_helpers.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"

#define MANO_PLAY_BACKPACK_STRIP_HEIGHT 84.0F
#define MANO_PLAY_BACKPACK_STRIP_THUMB 64.0F
#define MANO_PLAY_BACKPACK_STRIP_GAP 10.0F
#define MANO_PLAY_BACKPACK_SPLIT_GAP 16.0F
#define MANO_PLAY_BACKPACK_ACTION_GAP 10.0F
#define MANO_PLAY_BACKPACK_ACTION_HEIGHT 36.0F
#define MANO_PLAY_BACKPACK_GIVE_ROW_HEIGHT 40.0F
#define MANO_PLAY_BACKPACK_GIVE_WIDTH 520.0F
#define MANO_PLAY_BACKPACK_GIVE_GAP 16.0F
#define MANO_PLAY_BACKPACK_GIVE_MIN_HEIGHT 180.0F
#define MANO_PLAY_BACKPACK_DETAIL_FADE_OUT_SPEED (1.0F / 0.3F)
#define MANO_PLAY_BACKPACK_DETAIL_FADE_IN_SPEED (1.0F / 0.25F)

typedef struct mano_play_backpack_actions {
    mano_rect_t show;
    mano_rect_t give;
    mano_rect_t drop;
} mano_play_backpack_actions_t;

static mano_play_backpack_actions_t
play_backpack_layout_actions(mano_rect_t row) {
    const float width =
        fmaxf(1.0F, (row.w - (MANO_PLAY_BACKPACK_ACTION_GAP * 2.0F)) / 3.0F);

    const mano_rect_t show = {
        row.x,
        row.y,
        width,
        MANO_PLAY_BACKPACK_ACTION_HEIGHT,
    };

    const mano_rect_t give = {
        mano_rect_right(show) + MANO_PLAY_BACKPACK_ACTION_GAP,
        row.y,
        width,
        MANO_PLAY_BACKPACK_ACTION_HEIGHT,
    };

    const mano_rect_t drop = {
        mano_rect_right(give) + MANO_PLAY_BACKPACK_ACTION_GAP,
        row.y,
        width,
        MANO_PLAY_BACKPACK_ACTION_HEIGHT,
    };

    return (mano_play_backpack_actions_t){show, give, drop};
}

size_t mano_play_items_backpack_resolve_selected(
    mano_play_items_backpack_state_t *state,
    const mano_item_definition_t *items, size_t item_count, const size_t *held,
    size_t held_count) {
    if (held_count == 0U) {
        state->selected = 0U;
        return 0U;
    }

    for (size_t slot = 0U; slot < held_count; ++slot) {
        if (held[slot] < item_count &&
            items[held[slot]].id == state->selected) {
            return slot;
        }
    }

    state->selected = items[held[0]].id;
    return 0U;
}

size_t
mano_play_items_backpack_shown_slot(mano_play_items_backpack_state_t *state,
                                    const size_t *held, size_t held_count,
                                    size_t target) {
    for (size_t slot = 0U; slot < held_count; ++slot) {
        if (state->shown == held[slot]) {
            return slot;
        }
    }

    state->shown = held[target];
    return target;
}

void mano_play_items_backpack_advance_detail(
    mano_play_items_backpack_state_t *state,
    mano_play_items_detail_step_t step) {
    if (state->shown == step.target) {
        state->detail.speed = MANO_PLAY_BACKPACK_DETAIL_FADE_IN_SPEED;
        state->detail.target = 1.0F;
        (void)mano_fade_advance(&state->detail, step.delta);
        return;
    }

    state->detail.speed = MANO_PLAY_BACKPACK_DETAIL_FADE_OUT_SPEED;
    state->detail.target = 0.0F;
    (void)mano_fade_advance(&state->detail, step.delta);

    if (mano_fade_alpha(&state->detail) > 0.0F) {
        return;
    }

    state->shown = step.target;
    state->detail.speed = MANO_PLAY_BACKPACK_DETAIL_FADE_IN_SPEED;
    state->detail.target = 1.0F;
}

void mano_play_items_backpack_advance_strip(
    mano_play_items_backpack_state_t *state, const mano_frame_t *frame,
    mano_rect_t strip, float content_width) {
    const float maximum = fmaxf(0.0F, content_width - strip.w);

    const mano_widget_id_t strip_id = mano_widget_key(
        "play-backpack-strip", sizeof("play-backpack-strip") - 1U);

    const mano_focus_state_t *focus = mano_frame_focus_const(frame);
    mano_pointer_input_t *pointer = mano_frame_pointer(frame);

    if (mano_focus_state_interactive(focus) &&
        !mano_focus_state_blocked(focus) && mano_frame_hot(frame, strip)) {
        const mano_wheel_state_t wheel = mano_pointer_input_wheel(pointer);

        if (wheel.step != 0.0F && !wheel.used) {
            state->strip_target += wheel.step * MANO_WHEEL_STEP;
            mano_pointer_input_set_wheel_used(pointer, true);
        }

        const mano_touch_gesture_t touch = mano_pointer_input_touch(pointer);

        if (touch.panning && !mano_widget_finger_taken(frame, strip_id)) {
            state->strip_target -= touch.pan_delta.x;

            mano_focus_state_set_touch_capture(mano_frame_focus(frame),
                                               strip_id);
        }
    }

    state->strip_target = fminf(fmaxf(state->strip_target, 0.0F), maximum);

    state->strip_offset = mano_anim_spring_step(
        state->strip_offset, &state->strip_velocity, state->strip_target,
        (mano_anim_spring_timing_t){
            .delta_time = mano_frame_metrics_dt(mano_frame_metrics_of(frame)),
            .omega = MANO_BOTS_SPRING_OMEGA,
        });

    state->strip_offset = fminf(fmaxf(state->strip_offset, 0.0F), maximum);
}

void mano_play_items_backpack_draw_detail(
    mano_play_items_backpack_state_t *state, const mano_frame_t *frame,
    const mano_play_room_driver_t *driver, const mano_item_definition_t *item,
    mano_play_items_picture_t picture, mano_rect_t pane, bool ready,
    float opacity) {
    const float side =
        fmaxf(1.0F, fminf(pane.w, pane.h - MANO_PLAY_BACKPACK_ACTION_HEIGHT -
                                      MANO_PLAY_BACKPACK_SPLIT_GAP));

    const float block =
        side + MANO_PLAY_BACKPACK_SPLIT_GAP + MANO_PLAY_BACKPACK_ACTION_HEIGHT;

    const float left = pane.x + ((pane.w - side) * 0.5F);
    const float top = pane.y + fmaxf(0.0F, (pane.h - block) * 0.5F);

    mano_play_items_backpack_draw_picture(
        frame, picture, (mano_rect_t){left, top, side, side}, opacity);

    const mano_rect_t row = {
        left,
        top + side + MANO_PLAY_BACKPACK_SPLIT_GAP,
        side,
        MANO_PLAY_BACKPACK_ACTION_HEIGHT,
    };

    const mano_play_backpack_actions_t actions =
        play_backpack_layout_actions(row);

    const mano_button_style_t style = {
        .alpha = opacity,
        .disabled = !ready,
        .font_size = MANO_THEME_BODY_SIZE,
    };

    const char *show_label = mano_play_tr("itemShow");

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-backpack-show",
                            sizeof("play-backpack-show") - 1U),
            actions.show, show_label, strlen(show_label), &style) &&
        ready) {
        mano_play_room_driver_submit_item_action(driver, MANO_ITEM_ACTION_SHOW,
                                                 item->id, 0U);
    }

    const char *give_label = mano_play_tr("itemGive");

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-backpack-give",
                            sizeof("play-backpack-give") - 1U),
            actions.give, give_label, strlen(give_label), &style) &&
        ready) {
        state->give_open = true;
    }

    const char *drop_label = mano_play_tr("itemDrop");

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-backpack-drop",
                            sizeof("play-backpack-drop") - 1U),
            actions.drop, drop_label, strlen(drop_label), &style) &&
        ready) {
        mano_play_room_driver_submit_item_action(driver, MANO_ITEM_ACTION_DROP,
                                                 item->id, 0U);
    }
}

void mano_play_items_backpack_draw_give_targets(
    const mano_play_items_backpack_state_t *state, const mano_frame_t *frame,
    const mano_play_room_driver_t *driver, mano_rect_t list,
    const mano_play_player_t *const *targets, size_t target_count,
    float rows_height, bool ready, float alpha) {
    if (target_count == 0U) {
        const char *empty = mano_play_tr("giveTargetEmpty");
        mano_play_empty_state(frame, list, empty, strlen(empty), alpha);
        return;
    }

    const mano_widget_id_t scroll_id = mano_widget_key(
        "play-backpack-give-scroll", sizeof("play-backpack-give-scroll") - 1U);

    const float offset = mano_scroll_widget_area(mano_frame_scrolling(frame),
                                                 scroll_id, list, rows_height);

    float y = list.y - offset;

    for (size_t index = 0U; index < target_count; ++index) {
        const mano_rect_t row = {
            list.x,
            y,
            list.w,
            MANO_PLAY_BACKPACK_GIVE_ROW_HEIGHT,
        };

        if (mano_rect_bottom(row) > list.y && row.y < mano_rect_bottom(list) &&
            mano_play_items_backpack_draw_give_row(frame, targets[index], row,
                                                   ready, alpha) &&
            ready) {
            mano_play_room_driver_submit_item_action(
                driver, MANO_ITEM_ACTION_GIVE, state->shown,
                targets[index]->info.id);

            mano_play_items_backpack_close_give(state);
        }

        y += MANO_PLAY_BACKPACK_GIVE_ROW_HEIGHT;
    }

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, list,
                                (mano_scroll_view_t){
                                    .content_height = rows_height,
                                    .offset = offset,
                                },
                                alpha);
}

void mano_play_view_draw_items_backpack(mano_play_view_t *view,
                                        mano_game_t *game, mano_frame_t *frame,
                                        float opacity) {
    mano_play_view_state_t *play_state = mano_play_view_state(view);
    mano_play_items_backpack_state_t *backpack = &play_state->backpack;
    const mano_play_room_t *room = mano_game_active_play_room_const(game);
    const mano_play_driver_t *active = mano_game_active_play_driver_const(game);
    mano_play_room_driver_t *driver = mano_play_driver_as_room_driver(active);

    if (room == NULL || driver == NULL) {
        return;
    }

    const mano_rect_t body = mano_play_overlay_body(frame);
    const char *uuid = mano_item_identity_uuid(mano_item_identity_instance());
    mano_item_index_list_t held = {0};

    const mano_status_t status = mano_play_room_held_items(
        room, room->self_id, uuid, uuid != NULL ? strlen(uuid) : 0U, &held);

    if (status != MANO_OK) {
        return;
    }

    const bool can_use = mano_play_room_driver_can_use_items(driver);

    if (held.count == 0U) {
        backpack->selected = 0U;
        mano_play_items_backpack_close_give(backpack);
        const char *empty = mano_play_tr("backpackEmpty");
        mano_play_empty_state(frame, body, empty, strlen(empty), opacity);
        free(held.items);
        return;
    }

    const size_t slot = mano_play_items_backpack_resolve_selected(
        backpack, room->items.items, room->items.count, held.items, held.count);

    const uint32_t target_id = room->items.items[held.items[slot]].id;

    mano_play_items_backpack_advance_detail(
        backpack,
        (mano_play_items_detail_step_t){
            .delta = mano_frame_metrics_dt(mano_frame_metrics_of(frame)),
            .target = target_id,
        });

    const size_t detail_slot = mano_play_items_backpack_shown_slot(
        backpack, held.items, held.count, slot);

    const mano_item_definition_t *item =
        &room->items.items[held.items[detail_slot]];

    const float content_height =
        fmaxf(1.0F, body.h - MANO_PLAY_BACKPACK_STRIP_HEIGHT -
                        MANO_PLAY_BACKPACK_SPLIT_GAP);

    const float half_width =
        fmaxf(1.0F, (body.w - MANO_PLAY_BACKPACK_SPLIT_GAP) * 0.5F);

    const mano_rect_t left = {
        body.x,
        body.y,
        half_width,
        content_height,
    };

    const mano_rect_t right = {
        mano_rect_right(left) + MANO_PLAY_BACKPACK_SPLIT_GAP,
        body.y,
        fmaxf(1.0F, body.w - half_width - MANO_PLAY_BACKPACK_SPLIT_GAP),
        content_height,
    };

    const mano_rect_t strip = {
        body.x,
        mano_rect_bottom(body) - MANO_PLAY_BACKPACK_STRIP_HEIGHT,
        body.w,
        MANO_PLAY_BACKPACK_STRIP_HEIGHT,
    };

    const float detail_alpha = mano_fade_alpha(&backpack->detail) * opacity;

    mano_play_items_backpack_draw_detail(
        backpack, frame, driver, item,
        mano_play_items_backpack_resolve_picture(game, active, item), left,
        can_use && mano_fade_revealed(&backpack->detail), detail_alpha);

    mano_play_items_backpack_draw_text(frame, item, right, detail_alpha);

    const float pitch =
        MANO_PLAY_BACKPACK_STRIP_THUMB + MANO_PLAY_BACKPACK_STRIP_GAP;

    const float strip_content =
        (pitch * (float)held.count) - MANO_PLAY_BACKPACK_STRIP_GAP;

    mano_play_items_backpack_advance_strip(backpack, frame, strip,
                                           strip_content);

    const float strip_y =
        strip.y + ((strip.h - MANO_PLAY_BACKPACK_STRIP_THUMB) * 0.5F);

    mano_draw_list_push_clip(
        mano_surface_painter_draw(mano_frame_surfaces(frame)), strip);

    for (size_t index = 0U; index < held.count; ++index) {
        const mano_item_definition_t *entry =
            &room->items.items[held.items[index]];

        const float x =
            strip.x + (pitch * (float)index) - backpack->strip_offset;

        const mano_rect_t box = {
            x,
            strip_y,
            MANO_PLAY_BACKPACK_STRIP_THUMB,
            MANO_PLAY_BACKPACK_STRIP_THUMB,
        };

        if (mano_rect_right(box) < strip.x || box.x > mano_rect_right(strip)) {
            continue;
        }

        if (mano_play_items_backpack_draw_thumb(
                frame, entry,
                mano_play_items_backpack_resolve_picture(game, active, entry),
                box,
                (mano_play_items_thumb_look_t){
                    .selected = entry->id == backpack->selected,
                    .enabled = can_use,
                    .opacity = opacity,
                })) {
            backpack->selected = entry->id;
        }
    }

    mano_draw_list_pop_clip(
        mano_surface_painter_draw(mano_frame_surfaces(frame)));

    free(held.items);
}

void mano_play_view_draw_items_give_window(mano_play_view_t *view,
                                           const mano_game_t *game,
                                           const mano_frame_t *frame,
                                           bool open) {
    (void)open;

    mano_play_items_backpack_state_t *backpack =
        &mano_play_view_state(view)->backpack;

    const mano_play_room_t *room = mano_game_active_play_room_const(game);
    const mano_play_driver_t *active = mano_game_active_play_driver_const(game);
    mano_play_room_driver_t *driver = mano_play_driver_as_room_driver(active);

    if (room == NULL || driver == NULL) {
        return;
    }

    const float opacity = mano_fade_alpha(&backpack->give);

    if (opacity <= 0.0F) {
        return;
    }

    const bool ready = open && mano_fade_revealed(&backpack->give);
    int32_t current_scene = 0;
    const bool has_scene = mano_play_room_current_scene(room, &current_scene);

    size_t capacity = room->players.count;

    const mano_play_player_t **targets =
        capacity > 0U ? malloc(capacity * sizeof(*targets)) : NULL;

    size_t target_count = 0U;

    for (size_t index = 0U; index < room->players.count; ++index) {
        const mano_play_player_t *player = &room->players.items[index];

        if (player->info.id == room->self_id ||
            mano_play_observer_role(player) || player->info.in_game == 0U) {
            continue;
        }

        if (!mano_play_room_role(player) && !mano_play_listed_player(player)) {
            continue;
        }

        if (has_scene && player->info.scene == current_scene) {
            targets[target_count++] = player;
        }
    }

    const float rows_height =
        MANO_PLAY_BACKPACK_GIVE_ROW_HEIGHT * (float)target_count;

    const float want_height =
        fmaxf(MANO_PLAY_BACKPACK_GIVE_MIN_HEIGHT,
              rows_height + (MANO_PLAY_BACKPACK_GIVE_ROW_HEIGHT * 2.0F) +
                  (MANO_PLAY_BACKPACK_GIVE_GAP * 2.0F));

    const float maximum_height = fmaxf(
        MANO_PLAY_BACKPACK_GIVE_MIN_HEIGHT,
        (float)mano_frame_metrics_dp_height(mano_frame_metrics_of(frame)) -
            (MANO_PLAY_MODAL_MARGIN * 2.0F));

    const char *title = mano_play_tr("giveTargetTitle");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){
            .width = MANO_PLAY_BACKPACK_GIVE_WIDTH,
            .height = fminf(want_height, maximum_height),
            .margin = MANO_PLAY_MODAL_MARGIN,
        },
        title, strlen(title), opacity, ready);

    if (shell != NULL) {
        const float alpha = mano_dialog_window_alpha(shell);
        const mano_rect_t area = mano_dialog_window_content(shell);
        const mano_rect_t footer = mano_dialog_window_footer_box(shell);

        const mano_rect_t list = {
            area.x,
            area.y,
            area.w,
            fmaxf(1.0F, footer.y - MANO_PLAY_BACKPACK_GIVE_GAP - area.y),
        };

        mano_play_items_backpack_draw_give_targets(backpack, frame, driver,
                                                   list, targets, target_count,
                                                   rows_height, ready, alpha);

        if (mano_play_items_backpack_draw_give_cancel(frame, footer, ready,
                                                      alpha)) {
            mano_play_items_backpack_close_give(backpack);
        }

        mano_dialog_window_destroy(shell);
    }

    free(targets);
}
