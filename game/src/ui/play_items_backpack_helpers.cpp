#include "manotete/game/ui/play_items_backpack_helpers.h"

#include <algorithm>
#include <string>
#include <utility>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
namespace i18n_key = engine::i18n::key;

constexpr float backpack_split_gap = 16.0F;
constexpr float backpack_name_height = 38.0F;
constexpr float backpack_give_gap = 16.0F;

constexpr float backpack_thumb_idle_alpha = 0.55F;
constexpr float backpack_thumb_hover_lift = 0.25F;
constexpr float backpack_thumb_press_drop = 0.25F;

constexpr engine::ui::color item_picture_tint{
    .r = 255,
    .g = 255,
    .b = 255,
    .a = 255,
};
} // namespace

engine::gpu::texture_id
play_items_backpack_helpers::backpack_texture(core::game &game,
                                              play::room_driver &driver,
                                              const item::definition &entry) {
    if (!entry.has_image) {
        return engine::gpu::texture_none;
    }

    const std::string path = driver.item_image_path(entry.image_hash);

    return path.empty() ? engine::gpu::texture_none
                        : game.assets()->texture(path);
}

float play_items_backpack_helpers::texture_aspect(
    core::game &game, engine::gpu::texture_id texture) {
    if (texture == engine::gpu::texture_none) {
        return 0.0F;
    }

    const std::pair<int, int> size = game.gpu()->texture_size(texture);

    if (size.first <= 0 || size.second <= 0) {
        return 0.0F;
    }

    return static_cast<float>(size.first) / static_cast<float>(size.second);
}

play_items_backpack_helpers::item_picture
play_items_backpack_helpers::resolve_item_picture(
    core::game &game, play::room_driver &driver,
    const item::definition &entry) {
    const engine::gpu::texture_id texture =
        backpack_texture(game, driver, entry);

    return {.texture = texture, .aspect = texture_aspect(game, texture)};
}

void play_items_backpack_helpers::draw_item_picture(engine::ui::frame &frame,
                                                    const item_picture &picture,
                                                    const rect &box,
                                                    float opacity) {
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

bool play_items_backpack_helpers::draw_backpack_thumb(
    engine::ui::frame &frame, const item::definition &item,
    const item_picture &picture, const rect &box, const thumb_look &look) {
    const widget_id id = widget_key("play-backpack-item", item.id);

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

void play_items_backpack_helpers::draw_backpack_text(
    engine::ui::frame &frame, const item::definition &item, const rect &pane,
    float opacity) {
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

bool play_items_backpack_helpers::draw_give_row(engine::ui::frame &frame,
                                                const play::player &player,
                                                const rect &row, bool enabled,
                                                float opacity) {
    const widget_id id = widget_key("play-backpack-give-row", player.info.id);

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

bool play_items_backpack_helpers::draw_give_cancel(engine::ui::frame &frame,
                                                   const rect &footer,
                                                   bool ready, float alpha) {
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
} // namespace manotete::game::ui
