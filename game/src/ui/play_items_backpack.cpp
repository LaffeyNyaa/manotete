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
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::text_align;
using engine::ui::text_style;
namespace i18n_key = engine::i18n::key;

/// One item image ready to paint: its uploaded texture and the width over
/// height ratio the GPU reports, which stays zero while the picture is not
/// local on this machine.
struct item_picture {
    engine::gpu::texture_id texture = engine::gpu::texture_none;
    float aspect = 0.0F;
};

/// One frame of the detail cross-fade: the elapsed seconds and the id the strip
/// has selected, bundled so the two numbers cannot trade places.
struct detail_step {
    float delta = 0.0F;
    std::uint32_t target = 0;
};

/// How one thumbnail paints this frame: whether it reads as the selection,
/// whether the strip takes a press and the panel's own opacity.
struct thumb_look {
    bool selected = false;
    bool enabled = true;
    float opacity = 1.0F;
};

/// The Hold action buttons under the square picture: Show, Give and Drop split
/// the picture's width evenly, so the row reads as one band under it.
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
constexpr float backpack_name_height = 38.0F;
constexpr float backpack_give_row_height = 40.0F;
constexpr float backpack_give_width = 520.0F;
constexpr float backpack_give_gap = 16.0F;
constexpr float backpack_give_min_height = 180.0F;

/// The detail cross-fade runs at the About screen's document rhythm: it fades
/// the outgoing item out over `0.3` s and the incoming one in over `0.25` s.
constexpr float backpack_detail_fade_out_speed = 1.0F / 0.3F;

constexpr float backpack_detail_fade_in_speed = 1.0F / 0.25F;

/// A thumbnail carries no card and no border, so the selection shows only in
/// its opacity: unselected stays translucent, the selected one is solid, and
/// hover lifts and a press dims that reading.
constexpr float backpack_thumb_idle_alpha = 0.55F;

constexpr float backpack_thumb_hover_lift = 0.25F;

constexpr float backpack_thumb_press_drop = 0.25F;

/// Item pictures paint only their own pixels, so the tint stays white and
/// carries nothing but the fade's alpha.
constexpr engine::ui::color item_picture_tint{
    .r = 255,
    .g = 255,
    .b = 255,
    .a = 255,
};

/// The texture of an item's image, or `texture_none` until it is local.
/// @param game Game services supplying state, settings and engine handles.
/// @param driver Room driver resolving the cached image path.
/// @param entry Item whose image is resolved.
/// @return The uploaded texture, or `texture_none` while unavailable.
/// @throws std::bad_alloc when resolving the path allocates.
engine::gpu::texture_id backpack_texture(core::game &game,
                                         play::room_driver &driver,
                                         const item::definition &entry) {
    if (!entry.has_image) {
        return engine::gpu::texture_none;
    }

    const std::string path = driver.item_image_path(entry.image_hash);

    return path.empty() ? engine::gpu::texture_none
                        : game.assets()->texture(path);
}

/// The width over height ratio of an uploaded texture, so an item image keeps
/// its own proportions instead of stretching to its box.
/// @param game Game services supplying the engine handles.
/// @param texture The uploaded texture.
/// @return The ratio, or zero for a missing or empty texture.
float texture_aspect(core::game &game, engine::gpu::texture_id texture) {
    if (texture == engine::gpu::texture_none) {
        return 0.0F;
    }

    const std::pair<int, int> size = game.gpu()->texture_size(texture);

    if (size.first <= 0 || size.second <= 0) {
        return 0.0F;
    }

    return static_cast<float>(size.first) / static_cast<float>(size.second);
}

/// Resolves one item's picture and its proportions.
/// @param game Game services supplying state and engine handles.
/// @param driver Room driver resolving the cached image path.
/// @param entry Item whose image is resolved.
/// @return The ready picture, or one whose aspect is zero.
/// @throws std::bad_alloc when resolving the path allocates.
item_picture resolve_item_picture(core::game &game, play::room_driver &driver,
                                  const item::definition &entry) {
    const engine::gpu::texture_id texture =
        backpack_texture(game, driver, entry);

    return {.texture = texture, .aspect = texture_aspect(game, texture)};
}

/// Paints one item picture contained inside a box with nothing behind it: no
/// card face, no border, no radius and no placeholder, so an item without an
/// image draws nothing at all.
/// @param frame Current UI frame whose surface draws the image.
/// @param picture The item's texture and proportions.
/// @param box Box the picture is contained inside.
/// @param opacity Clamped fade opacity in 0 to 1.
void draw_item_picture(frame &frame, const item_picture &picture,
                       const rect &box, float opacity) {
    if (picture.texture == engine::gpu::texture_none ||
        picture.aspect <= 0.0F) {
        return;
    }

    engine::ui::image_style style;
    style.cover = false;
    style.tint = item_picture_tint.scaled_alpha(opacity);

    frame.surfaces().draw().image(picture.texture,
                                  engine::ui::contain_rect(box, picture.aspect),
                                  style, picture.aspect);
}

/// The item the panel shows large, kept valid across the server replacing the
/// held list: a still-held id stays, and a dropped one falls back to the first
/// item the backpack still holds.
/// @param backpack Panel state carrying the selected id.
/// @param items The room's item list.
/// @param held Indices of the items the player holds.
/// @return Index of the selected item in `held`, or `held.size()` when empty.
/// @throws std::bad_alloc when the panel state allocates.
std::size_t resolve_selected(play_items_backpack &backpack,
                             const std::vector<item::definition> &items,
                             const std::vector<std::size_t> &held) {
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

/// The slot of the item the detail pane paints, snapped to the newly selected
/// one while the player no longer holds the item it showed.
/// @param state Panel state carrying the shown id.
/// @param items The room's item list.
/// @param held Indices of the items the player holds.
/// @param target Slot `resolve_selected` reported.
/// @return Index of the shown item in `held`.
/// @throws std::bad_alloc when the panel state allocates.
std::size_t shown_slot(play_items_backpack &state,
                       const std::vector<item::definition> &items,
                       const std::vector<std::size_t> &held,
                       std::size_t target) {
    for (std::size_t slot = 0; slot < held.size(); ++slot) {
        if (items.at(held.at(slot)).id == state.shown()) {
            return slot;
        }
    }

    state.shown() = items.at(held.at(target)).id;

    return target;
}

/// Advances the detail cross-fade toward the selected item and swaps the shown
/// item over only while the pane is fully transparent, so the picture, name,
/// description and actions never change in view.
/// @param state Panel state carrying the cross-fade and the shown id.
/// @param step Elapsed time and the selected item id this frame.
void advance_detail(play_items_backpack &state, const detail_step &step) {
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

/// One horizontal strip's offset, eased toward a clamped target driven by the
/// wheel and a one-finger pan.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Panel state carrying the strip's offset and target.
/// @param strip Box the strip occupies.
/// @param content_width Full width of the thumbnails laid in one row.
/// @throws std::bad_alloc when drawing or measuring allocates.
void advance_strip(frame &frame, play_items_backpack &state, const rect &strip,
                   float content_width) {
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

/// Draws one held item's square thumbnail as the bare picture and reports
/// whether it was pressed; the selection shows only in its opacity.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param item Item whose image the square shows.
/// @param picture Image texture and proportions.
/// @param box Square the thumbnail occupies.
/// @param look Selection, input and fade state of this frame.
/// @return True when the thumbnail was clicked this frame.
bool draw_backpack_thumb(frame &frame, const item::definition &item,
                         const item_picture &picture, const rect &box,
                         const thumb_look &look) {
    const engine::ui::widget_id id = widget_key("play-backpack-item", item.id);

    engine::ui::widget_state &widget = frame.state(id);

    const bool pressed =
        frame.buttons().pressable(id, box, widget, look.enabled);

    const float blend =
        frame.buttons().approach_select(widget, look.selected && look.enabled);

    frame.buttons().approach_hover(widget, frame.hot(box));

    float alpha = backpack_thumb_idle_alpha +
                  ((1.0F - backpack_thumb_idle_alpha) * blend);

    alpha += widget.hover * backpack_thumb_hover_lift;
    alpha -= widget.press * backpack_thumb_press_drop;

    draw_item_picture(frame, picture, box,
                      std::clamp(alpha, 0.0F, 1.0F) * look.opacity);

    return pressed;
}

/// Lays the three action buttons out across the picture's width.
/// @param row Box the action row occupies.
/// @return The three equal-width buttons.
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

/// Draws the large square picture of the item the detail pane shows and its
/// three action buttons, with the picture and the button band centred in the
/// left half.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Panel state carrying the selection.
/// @param driver Room driver submitting the player's item actions.
/// @param item The shown item.
/// @param picture Image texture and proportions.
/// @param pane Left half of the panel.
/// @param ready True when the actions are enabled.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing or measuring allocates.
void draw_backpack_detail(frame &frame, play_items_backpack &state,
                          play::room_driver &driver,
                          const item::definition &item,
                          const item_picture &picture, const rect &pane,
                          bool ready, float opacity) {
    const float side =
        std::max(1.0F, std::min(pane.w, pane.h - backpack_action_height -
                                            backpack_split_gap));

    const float block = side + backpack_split_gap + backpack_action_height;

    const float left = pane.x + ((pane.w - side) * 0.5F);

    const float top = pane.y + std::max(0.0F, (pane.h - block) * 0.5F);

    draw_item_picture(frame, picture,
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

/// Draws the selected item's name and wrapped description, scrolling the body
/// inside the pane when the text runs past it.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param item The selected item.
/// @param pane Right half of the panel.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing or measuring allocates.
void draw_backpack_text(frame &frame, const item::definition &item,
                        const rect &pane, float opacity) {
    text_style name_style = engine::ui::make_text_style(
        engine::ui::theme::title_size,
        engine::ui::theme::body_text.scaled_alpha(opacity), text_align::Left,
        backpack_name_height);

    name_style.face = engine::ui::font_face::Title;
    name_style.ellipsis = true;

    frame.surfaces().text().draw(frame.surfaces().draw(), item.name,
                                 {
                                     .x = pane.x,
                                     .y = pane.y,
                                     .w = pane.w,
                                     .h = backpack_name_height,
                                 },
                                 name_style);

    const rect body{
        .x = pane.x,
        .y = pane.y + backpack_name_height + backpack_split_gap,
        .w = pane.w,
        .h = std::max(1.0F, pane.h - backpack_name_height - backpack_split_gap),
    };

    text_style body_style = engine::ui::make_text_style(
        engine::ui::theme::body_size,
        engine::ui::theme::body_text.scaled_alpha(opacity), text_align::Left,
        26.0F);

    body_style.wrap = true;

    const float content_height = frame.surfaces().text().measure_height(
        item.description, body_style, body.w);

    const widget_id scroll_id = widget_key("play-backpack-text-scroll");

    const float offset =
        frame.scrolling().scroll_area(scroll_id, body, content_height);

    frame.surfaces().text().draw(frame.surfaces().draw(), item.description,
                                 {
                                     .x = body.x,
                                     .y = body.y - offset,
                                     .w = body.w,
                                     .h = content_height,
                                 },
                                 body_style);

    frame.scrolling().scroll_area_end(
        scroll_id, body, {.content_height = content_height, .offset = offset},
        opacity);
}

/// Draws one player row of the Give target window and reports whether it was
/// chosen.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param player Candidate the row stands for.
/// @param row Box the row occupies.
/// @param enabled True when the target window accepts a choice this frame.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @return True when the row was clicked this frame.
bool draw_give_row(frame &frame, const play::player &player, const rect &row,
                   bool enabled, float opacity) {
    const engine::ui::widget_id id =
        widget_key("play-backpack-give-row", player.info.id);

    const bool pressed = play_shared_helpers::draw_row_face(
        frame, id, row, enabled, false, opacity);

    const rect name_box{
        .x = row.x + backpack_give_gap,
        .y = row.y,
        .w = std::max(1.0F, row.w * 0.5F - backpack_give_gap),
        .h = row.h,
    };

    const rect character_box{
        .x = name_box.right() + backpack_give_gap,
        .y = row.y,
        .w = std::max(1.0F, row.right() - name_box.right() -
                                (backpack_give_gap * 2.0F)),
        .h = row.h,
    };

    text_style name_style = engine::ui::make_text_style(
        engine::ui::theme::body_size,
        engine::ui::theme::body_text.scaled_alpha(opacity), text_align::Left,
        row.h);

    name_style.ellipsis = true;

    frame.surfaces().text().draw(frame.surfaces().draw(),
                                 display_player_name(player), name_box,
                                 name_style);

    text_style character_style = engine::ui::make_text_style(
        engine::ui::theme::small_size,
        engine::ui::theme::secondary.scaled_alpha(opacity), text_align::Right,
        row.h);

    character_style.ellipsis = true;

    frame.surfaces().text().draw(frame.surfaces().draw(),
                                 display_character_name(player), character_box,
                                 character_style);

    return pressed;
}

/// The players the Give window may target: everyone but the local player and
/// the observers, restricted to the local scene.
/// @param room Room whose player list is scanned.
/// @param scene Scene the local player stands in, if any.
/// @return Borrowed pointers into `room.players`.
/// @throws std::bad_alloc when the vector grows.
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

/// Draws the target rows inside their scrolling list and submits the choice the
/// player took.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param backpack Panel state carrying the handed item's id.
/// @param driver Room driver submitting the chosen target.
/// @param list Box the rows scroll inside.
/// @param targets Candidates the rows stand for.
/// @param rows_height Height the whole row list occupies.
/// @param ready True when the target window accepts a choice.
/// @param alpha Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing or measuring allocates.
void draw_give_targets(frame &frame, play_items_backpack &backpack,
                       play::room_driver &driver, const rect &list,
                       const std::vector<const play::player *> &targets,
                       float rows_height, bool ready, float alpha) {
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
            draw_give_row(frame, *player, row, ready, alpha) && ready) {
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

/// Draws the Give window's footer holding the Cancel button.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param footer Box the footer row occupies.
/// @param ready True when the target window accepts a press.
/// @param alpha Clamped fade opacity in 0 to 1.
/// @return True when Cancel was pressed this frame.
/// @throws std::bad_alloc when drawing or measuring allocates.
bool draw_give_cancel(frame &frame, const rect &footer, bool ready,
                      float alpha) {
    const std::string_view cancel_label =
        engine::i18n::tr(i18n_key::commonCancel);

    const float cancel_width =
        button_width(frame, cancel_label,
                     {
                         .size = engine::ui::theme::body_size,
                         .height = engine::ui::theme::modal_footer_height,
                     });

    const rect cancel_box{
        .x = footer.right() - cancel_width,
        .y = footer.y,
        .w = cancel_width,
        .h = engine::ui::theme::modal_footer_height,
    };

    button_style cancel_style;
    cancel_style.alpha = alpha;
    cancel_style.disabled = !ready;

    return frame.buttons().button(widget_key("play-backpack-give-cancel"),
                                  cancel_box, cancel_label, cancel_style) &&
           ready;
}
} // namespace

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

    const std::size_t slot = resolve_selected(backpack, room.items, held);

    advance_detail(backpack, {
                                 .delta = frame.metrics().dt(),
                                 .target = room.items.at(held.at(slot)).id,
                             });

    const std::size_t detail_slot =
        shown_slot(backpack, room.items, held, slot);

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

    draw_backpack_detail(frame, backpack, *driver, item,
                         resolve_item_picture(game, *driver, item), left,
                         can_use && detail_fade.revealed(), detail_alpha);

    draw_backpack_text(frame, item, right, detail_alpha);

    const float pitch = backpack_strip_thumb + backpack_strip_gap;

    const float strip_content =
        (pitch * static_cast<float>(held.size())) - backpack_strip_gap;

    advance_strip(frame, backpack, strip, strip_content);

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

        if (draw_backpack_thumb(frame, entry,
                                resolve_item_picture(game, *driver, entry), box,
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

    draw_give_targets(frame, backpack, *driver, list, targets, rows_height,
                      ready, alpha);

    if (draw_give_cancel(frame, footer, ready, alpha)) {
        backpack.close_give();
    }
}
} // namespace manotete::game::ui
