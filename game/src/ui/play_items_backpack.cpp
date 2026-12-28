#include "manotete/game/ui/play_items_backpack.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/item/item.h"
#include "manotete/game/item/item_identity.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/play_items_backpack_helpers.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
using detail_step = play_items_backpack::detail_step;
using item_picture = play_items_backpack_helpers::item_picture;
using thumb_look = play_items_backpack_helpers::thumb_look;

namespace {
using engine::ui::button_style;
using engine::ui::text_align;
using engine::ui::text_style;
namespace i18n_key = engine::i18n::key;

struct backpack_actions {
    engine::ui::rect show;
    engine::ui::rect give;
    engine::ui::rect drop;
};

constexpr float backpack_strip_height = 84.0F;
constexpr float backpack_strip_thumb = 64.0F;
constexpr float backpack_strip_gap = 10.0F;
constexpr float backpack_split_gap = 16.0F;
constexpr float backpack_action_gap = 10.0F;
constexpr float backpack_action_height = 36.0F;
constexpr float backpack_give_row_height = 40.0F;
constexpr float backpack_give_width = 520.0F;
constexpr float backpack_give_gap = 16.0F;
constexpr float backpack_give_min_height = 180.0F;

constexpr float backpack_detail_fade_out_speed = 1.0F / 0.3F;

constexpr float backpack_detail_fade_in_speed = 1.0F / 0.25F;
} // namespace

std::size_t play_items_backpack::resolve_selected(
    const std::vector<item::definition> &items,
    const std::vector<std::size_t> &held) {
    play_items_backpack &backpack = *this;

    if (held.empty()) {
        backpack.selected() = 0;
        return 0;
    }

    for (std::size_t slot = 0; slot < held.size(); ++slot) {
        if (items.at(held.at(slot)).id == backpack.selected()) {
            return slot;
        }
    }

    backpack.selected() = items.at(held.front()).id;
    return 0;
}

std::size_t
play_items_backpack::shown_slot(const std::vector<item::definition> &items,
                                const std::vector<std::size_t> &held,
                                std::size_t target) {
    play_items_backpack &state = *this;

    for (std::size_t slot = 0; slot < held.size(); ++slot) {
        if (items.at(held.at(slot)).id == state.shown()) {
            return slot;
        }
    }

    state.shown() = items.at(held.at(target)).id;

    return target;
}

void play_items_backpack::advance_detail(const detail_step &step) {
    play_items_backpack &state = *this;
    fade &detail = state.detail();

    if (state.shown() == step.target) {
        detail.speed = backpack_detail_fade_in_speed;
        detail.target = 1.0F;
        detail.advance(step.delta);

        return;
    }

    detail.speed = backpack_detail_fade_out_speed;
    detail.target = 0.0F;
    detail.advance(step.delta);

    if (detail.alpha() > 0.0F) {
        return;
    }

    state.shown() = step.target;
    detail.speed = backpack_detail_fade_in_speed;
    detail.target = 1.0F;
}

void play_items_backpack::advance_strip(frame &frame, const rect &strip,
                                        float content_width) {
    play_items_backpack &state = *this;
    const float maximum = std::max(0.0F, content_width - strip.w);

    const widget_id strip_id = widget_key("play-backpack-strip");

    if (frame.focus().interactive() && !frame.focus().blocked() &&
        frame.hot(strip)) {
        if (frame.pointer().wheel().step != 0.0F &&
            !frame.pointer().wheel().used) {
            state.strip_target() +=
                frame.pointer().wheel().step * engine::ui::wheel_step;

            frame.pointer().set_wheel_used(true);
        }

        if (frame.pointer().touch().panning &&
            !frame.buttons().finger_taken(strip_id)) {
            state.strip_target() -= frame.pointer().touch().pan_delta.x;
            frame.focus().set_touch_capture(strip_id);
        }
    }

    state.strip_target() = std::clamp(state.strip_target(), 0.0F, maximum);

    state.strip_offset() = engine::core::anim::spring_step(
        state.strip_offset(), state.strip_velocity(), state.strip_target(),
        {.delta_time = frame.metrics().dt(), .omega = bots_spring_omega});

    state.strip_offset() = std::clamp(state.strip_offset(), 0.0F, maximum);
}

namespace {
backpack_actions layout_backpack_actions(const rect &row) {
    const float width =
        std::max(1.0F, (row.w - (backpack_action_gap * 2.0F)) / 3.0F);

    const rect show{
        .x = row.x,
        .y = row.y,
        .w = width,
        .h = backpack_action_height,
    };

    const rect give{
        .x = show.right() + backpack_action_gap,
        .y = row.y,
        .w = width,
        .h = backpack_action_height,
    };

    const rect drop{
        .x = give.right() + backpack_action_gap,
        .y = row.y,
        .w = width,
        .h = backpack_action_height,
    };

    return {.show = show, .give = give, .drop = drop};
}
} // namespace

void play_items_backpack::draw_backpack_detail(
    frame &frame, play::room_driver &driver, const item::definition &item,
    const item_picture &picture, const rect &pane, bool ready, float opacity) {
    play_items_backpack &state = *this;

    const float side =
        std::max(1.0F, std::min(pane.w, pane.h - backpack_action_height -
                                            backpack_split_gap));

    const float block = side + backpack_split_gap + backpack_action_height;

    const float left = pane.x + ((pane.w - side) * 0.5F);

    const float top = pane.y + std::max(0.0F, (pane.h - block) * 0.5F);

    play_items_backpack_helpers::draw_item_picture(frame, picture,
                                                   {
                                                       .x = left,
                                                       .y = top,
                                                       .w = side,
                                                       .h = side,
                                                   },
                                                   opacity);

    const rect row{
        .x = left,
        .y = top + side + backpack_split_gap,
        .w = side,
        .h = backpack_action_height,
    };

    const backpack_actions actions = layout_backpack_actions(row);

    button_style style;
    style.alpha = opacity;
    style.disabled = !ready;
    style.font_size = engine::ui::theme::body_size;

    if (frame.buttons().button(widget_key("play-backpack-show"), actions.show,
                               engine::i18n::tr(i18n_key::itemShow), style) &&
        ready) {
        driver.submit_item_action(item::action_kind::Show, item.id, 0);
    }

    if (frame.buttons().button(widget_key("play-backpack-give"), actions.give,
                               engine::i18n::tr(i18n_key::itemGive), style) &&
        ready) {
        state.give_open() = true;
    }

    if (frame.buttons().button(widget_key("play-backpack-drop"), actions.drop,
                               engine::i18n::tr(i18n_key::itemDrop), style) &&
        ready) {
        driver.submit_item_action(item::action_kind::Drop, item.id, 0);
    }
}

namespace {
std::vector<const play::player *>
give_targets(const play::room &room, const std::optional<std::int32_t> &scene) {
    std::vector<const play::player *> targets;

    for (const play::player &player : room.players) {
        if (player.info.id == room.self_id || play_observer_role(player) ||
            player.info.in_game == 0) {
            continue;
        }

        if (!play_room_role(player) && !play_listed_player(player)) {
            continue;
        }

        if (scene.has_value() && player.info.scene == *scene) {
            targets.push_back(&player);
        }
    }

    return targets;
}
} // namespace

void play_items_backpack::draw_give_targets(
    frame &frame, play::room_driver &driver, const rect &list,
    const std::vector<const play::player *> &targets, float rows_height,
    bool ready, float alpha) {
    play_items_backpack &backpack = *this;

    if (targets.empty()) {
        play_shared_helpers::draw_empty(
            frame, list, engine::i18n::tr(i18n_key::giveTargetEmpty), alpha);

        return;
    }

    const widget_id scroll_id = widget_key("play-backpack-give-scroll");

    const float offset =
        frame.scrolling().scroll_area(scroll_id, list, rows_height);

    float y = list.y - offset;

    for (const play::player *player : targets) {
        const rect row{
            .x = list.x,
            .y = y,
            .w = list.w,
            .h = backpack_give_row_height,
        };

        if (row.bottom() > list.y && row.y < list.bottom() &&
            play_items_backpack_helpers::draw_give_row(frame, *player, row,
                                                       ready, alpha) &&
            ready) {
            driver.submit_item_action(item::action_kind::Give, backpack.shown(),
                                      player->info.id);

            backpack.close_give();
        }

        y += backpack_give_row_height;
    }

    frame.scrolling().scroll_area_end(
        scroll_id, list, {.content_height = rows_height, .offset = offset},
        alpha);
}

void play_view::draw_items_backpack(core::game &game, frame &frame,
                                    float opacity) {
    play_view &state = *this;
    play_items_backpack &backpack = state.backpack();

    play::room *room_ptr = game.active_play_room();
    play::driver *active = game.active_play_driver();

    play::room_driver *driver =
        active != nullptr ? active->as_room_driver() : nullptr;

    if (room_ptr == nullptr || driver == nullptr) {
        return;
    }

    const play::room &room = *room_ptr;
    const rect body = overlay_body(frame);

    const std::string_view uuid = item::item_identity::instance().uuid();

    const std::vector<std::size_t> held = room.held_items(room.self_id, uuid);

    const bool can_use = driver->can_use_items();

    if (held.empty()) {
        backpack.selected() = 0;
        backpack.close_give();

        play_shared_helpers::draw_empty(
            frame, body, engine::i18n::tr(i18n_key::backpackEmpty), opacity);

        return;
    }

    const std::size_t slot = backpack.resolve_selected(room.items, held);

    backpack.advance_detail({
        .delta = frame.metrics().dt(),
        .target = room.items.at(held.at(slot)).id,
    });

    const std::size_t detail_slot = backpack.shown_slot(room.items, held, slot);

    const item::definition &item = room.items.at(held.at(detail_slot));

    const float content_height =
        std::max(1.0F, body.h - backpack_strip_height - backpack_split_gap);

    const float half_width =
        std::max(1.0F, (body.w - backpack_split_gap) * 0.5F);

    const rect left{
        .x = body.x,
        .y = body.y,
        .w = half_width,
        .h = content_height,
    };

    const rect right{
        .x = left.right() + backpack_split_gap,
        .y = body.y,
        .w = std::max(1.0F, body.w - half_width - backpack_split_gap),
        .h = content_height,
    };

    const rect strip{
        .x = body.x,
        .y = body.bottom() - backpack_strip_height,
        .w = body.w,
        .h = backpack_strip_height,
    };

    const fade &detail_fade = backpack.detail();

    const float detail_alpha = detail_fade.alpha() * opacity;

    backpack.draw_backpack_detail(
        frame, *driver, item,
        play_items_backpack_helpers::resolve_item_picture(game, *driver, item),
        left, can_use && detail_fade.revealed(), detail_alpha);

    play_items_backpack_helpers::draw_backpack_text(frame, item, right,
                                                    detail_alpha);

    const float pitch = backpack_strip_thumb + backpack_strip_gap;

    const float strip_content =
        (pitch * static_cast<float>(held.size())) - backpack_strip_gap;

    backpack.advance_strip(frame, strip, strip_content);

    const float strip_y = strip.y + ((strip.h - backpack_strip_thumb) * 0.5F);

    frame.surfaces().draw().push_clip(strip);

    for (std::size_t index = 0; index < held.size(); ++index) {
        const item::definition &entry = room.items.at(held.at(index));

        const float x = strip.x + (pitch * static_cast<float>(index)) -
                        backpack.strip_offset();

        const rect box{
            .x = x,
            .y = strip_y,
            .w = backpack_strip_thumb,
            .h = backpack_strip_thumb,
        };

        if (box.right() < strip.x || box.x > strip.right()) {
            continue;
        }

        const bool selected = entry.id == backpack.selected();

        if (play_items_backpack_helpers::draw_backpack_thumb(
                frame, entry,
                play_items_backpack_helpers::resolve_item_picture(game, *driver,
                                                                  entry),
                box,
                {
                    .selected = selected,
                    .enabled = can_use,
                    .opacity = opacity,
                })) {
            backpack.selected() = entry.id;
        }
    }

    frame.surfaces().draw().pop_clip();
}

void play_view::draw_items_give_window(core::game &game, frame &frame,
                                       bool open) {
    play_view &state = *this;
    play_items_backpack &backpack = state.backpack();

    play::room *room_ptr = game.active_play_room();
    play::driver *active = game.active_play_driver();

    play::room_driver *driver =
        active != nullptr ? active->as_room_driver() : nullptr;

    if (room_ptr == nullptr || driver == nullptr) {
        return;
    }

    const play::room &room = *room_ptr;

    const float opacity = backpack.give().alpha();

    if (opacity <= 0.0F) {
        return;
    }

    const bool ready = open && backpack.give().revealed();

    const std::vector<const play::player *> targets =
        give_targets(room, room.current_scene());

    const float rows_height =
        backpack_give_row_height * static_cast<float>(targets.size());

    const float want_height =
        std::max(backpack_give_min_height,
                 rows_height + (backpack_give_row_height * 2.0F) +
                     (backpack_give_gap * 2.0F));

    const float maximum_height =
        std::max(backpack_give_min_height,
                 static_cast<float>(frame.metrics().dp_height()) -
                     (play_modal_margin * 2.0F));

    const dialog_window shell(
        frame,
        {
            .width = backpack_give_width,
            .height = std::min(want_height, maximum_height),
            .margin = play_modal_margin,
        },
        engine::i18n::tr(i18n_key::giveTargetTitle), opacity, ready);

    const float alpha = shell.alpha();
    const rect area = shell.content();
    const rect footer = shell.footer_box();

    const float list_height =
        std::max(1.0F, footer.y - backpack_give_gap - area.y);

    const rect list{
        .x = area.x,
        .y = area.y,
        .w = area.w,
        .h = list_height,
    };

    backpack.draw_give_targets(frame, *driver, list, targets, rows_height,
                               ready, alpha);

    if (play_items_backpack_helpers::draw_give_cancel(frame, footer, ready,
                                                      alpha)) {
        backpack.close_give();
    }
}
} // namespace manotete::game::ui
