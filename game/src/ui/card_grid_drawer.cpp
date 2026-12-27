#include "manotete/game/ui/card_grid_drawer.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/card_surface_types.h"
#include "manotete/game/ui/cards_types.h"
#include "manotete/game/ui/drag_list.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::widget_id;
using engine::ui::widget_state;

constexpr float hover_speed = 8.0F;
} // namespace

widget_id card_grid_drawer::card_widget_key(std::string_view family,
                                            std::size_t index,
                                            card_widget part) {
    const auto stride = static_cast<std::size_t>(card_widget::Count);

    return engine::ui::widget_key(family, (index * stride) +
                                              static_cast<std::size_t>(part));
}

engine::ui::rect card_grid_drawer::card_slot(const engine::ui::rect &area,
                                             std::size_t index,
                                             std::size_t columns,
                                             const card_grid_style &style) {
    const std::size_t column = columns > 0 ? index % columns : 0;
    const std::size_t row = columns > 0 ? index / columns : index;

    return {
        .x = area.x + (static_cast<float>(column) * (style.width + style.gap)),
        .y = area.y + (static_cast<float>(row) * (style.height + style.gap)),
        .w = style.width,
        .h = style.height,
    };
}

void card_grid_drawer::draw_card_frame(engine::ui::frame &frame,
                                       const card_geometry &geometry,
                                       const card_view &card,
                                       widget_state &state, float opacity,
                                       bool plus) {
    card_surface_helpers::draw_card_face(
        frame, geometry,
        {
            .image = card.image,
            .image_aspect = card.image_aspect,
            .fit = card.fit,
            .image_dim = card.disabled ? 0.45F : 1.0F,
            .opacity = opacity,
        });

    const float blend = frame.buttons().approach_select(state, card.selected);

    card_surface_helpers::draw_card_feedback(frame, geometry,
                                             {
                                                 .hover = state.hover,
                                                 .press = state.press,
                                                 .selected = blend,
                                                 .opacity = opacity,
                                             });

    const color name_tint = engine::ui::mix(
        card.name_tint, engine::ui::theme::body_text_hover, blend);

    card_surface_helpers::draw_card_bar(
        frame, geometry,
        {.name = card.name, .tint = name_tint, .opacity = opacity});

    if (plus) {
        card_surface_helpers::draw_card_plus_mark(frame, geometry, opacity);
    }
}

void card_grid_drawer::sync_drag_slots(engine::ui::frame &frame,
                                       const std::vector<card_view> &cards,
                                       reorder_list_view *reorder,
                                       const engine::ui::rect &area,
                                       const card_grid_style &style,
                                       std::size_t columns, bool dragging,
                                       std::optional<std::size_t> dragged) {
    std::vector<engine::ui::rect> cells;

    if (dragging) {
        cells.resize(cards.size());

        for (std::size_t slot = 0; slot < cards.size(); ++slot) {
            cells.at(slot) =
                card_grid_drawer::card_slot(area, slot, columns, style);
        }

        for (std::size_t index = 0; index < cards.size(); ++index) {
            if (index == dragged) {
                continue;
            }

            const std::size_t slot = drag_list_slot(*reorder, index);

            if (cells.at(slot).contains({
                    .x = frame.pointer().mouse().x,
                    .y = frame.pointer().mouse().y,
                })) {
                drag_list_helpers::drag_list_hover(*reorder, slot);
                break;
            }
        }
    }

    if (reorder != nullptr) {
        drag_list_helpers::drag_list_animate(*reorder, frame.metrics().dt(),
                                             cells, cards.size());
    }
}

void card_grid_drawer::handle_delete_press(engine::ui::frame &frame,
                                           widget_id delete_id,
                                           bool over_delete, bool dragging,
                                           std::size_t index,
                                           card_grid_result &result) {
    if (over_delete && frame.pointer().buttons().pressed &&
        frame.focus().pressed_id() == 0 && !dragging) {
        frame.focus().set_pressed_id(delete_id);
    }

    if (frame.pointer().buttons().released &&
        frame.focus().pressed_id() == delete_id) {
        frame.focus().set_pressed_id(0);

        if (over_delete) {
            result.deleted = index;
        }
    }
}

void card_grid_drawer::draw_grid_card(engine::ui::frame &frame,
                                      std::string_view family,
                                      std::size_t index, const card_view &card,
                                      const engine::ui::rect &box,
                                      reorder_list_view *reorder, bool dragging,
                                      bool &touch_started,
                                      card_grid_result &result, float opacity) {
    const card_geometry geometry = card_geometry_for(box);

    const widget_id body_id =
        card_grid_drawer::card_widget_key(family, index, card_widget::Body);

    const widget_id delete_id =
        card_grid_drawer::card_widget_key(family, index, card_widget::Delete);

    widget_state &body = frame.state(body_id);
    widget_state &remove = frame.state(delete_id);

    const bool enabled = !card.disabled;

    // A card that is still fading in takes no input and shows no hover, the
    // same contract the toolkit card kept.
    const bool interactive = enabled && opacity >= 1.0F;

    const bool hot = interactive && frame.hot(box);

    const bool over_delete =
        card.deletable && interactive && frame.hot(card_cross_slot(geometry));

    card_grid_drawer::handle_delete_press(frame, delete_id, over_delete,
                                          dragging, index, result);

    frame.approach(body.hover, engine::ui::glide{
                                   .target = hot && !over_delete ? 1.0F : 0.0F,
                                   .speed = hover_speed,
                               });

    const bool held =
        frame.pointer().buttons().down && frame.focus().pressed_id() == body_id;

    frame.approach(body.press, engine::ui::glide{
                                   .target = held ? 1.0F : 0.0F,
                                   .speed = engine::ui::card_press_speed,
                               });

    if (hot && !over_delete && frame.pointer().buttons().pressed &&
        frame.focus().pressed_id() == 0 && !dragging) {
        frame.focus().set_pressed_id(body_id);

        if (reorder != nullptr && !frame.pointer().touch().finger_down) {
            drag_list_helpers::drag_list_begin(*reorder, index,
                                               frame.pointer().mouse(), box);
        }
    }

    if (frame.pointer().buttons().released &&
        frame.focus().pressed_id() == body_id) {
        frame.focus().set_pressed_id(0);

        if ((reorder == nullptr || frame.pointer().touch().finger_released) &&
            frame.hot(box)) {
            result.pressed = index;
        }
    }

    if (reorder != nullptr && !dragging && !touch_started &&
        frame.pointer().touch().long_pressed && hot && !over_delete) {
        drag_list_helpers::drag_list_begin_touch(*reorder, index, box);
        touch_started = true;
    }

    card_grid_drawer::draw_card_frame(frame, geometry, card, body, opacity,
                                      false);

    if (card.deletable && enabled) {
        card_surface_helpers::draw_card_cross(frame, delete_id, remove,
                                              geometry, interactive, opacity);
    }
}

void card_grid_drawer::draw_plus_card(
    engine::ui::frame &frame, std::string_view family,
    const engine::ui::rect &area, std::size_t count, std::size_t columns,
    const card_grid_style &style, std::string_view plus_label, bool dragging,
    card_grid_result &result, float opacity) {
    const engine::ui::rect box =
        card_grid_drawer::card_slot(area, count, columns, style);

    card_view plus;

    plus.name = plus_label;

    const widget_id id =
        card_grid_drawer::card_widget_key(family, 0, card_widget::Plus);

    widget_state &state = frame.state(id);
    const bool hot = opacity >= 1.0F && frame.hot(box);

    frame.approach(state.hover, engine::ui::glide{
                                    .target = hot ? 1.0F : 0.0F,
                                    .speed = hover_speed,
                                });

    const bool held =
        frame.pointer().buttons().down && frame.focus().pressed_id() == id;

    frame.approach(state.press, engine::ui::glide{
                                    .target = held ? 1.0F : 0.0F,
                                    .speed = engine::ui::card_press_speed,
                                });

    if (hot && frame.pointer().buttons().pressed &&
        frame.focus().pressed_id() == 0 && !dragging) {
        frame.focus().set_pressed_id(id);
    }

    if (frame.pointer().buttons().released &&
        frame.focus().pressed_id() == id) {
        frame.focus().set_pressed_id(0);

        if (frame.hot(box)) {
            result.plus_pressed = true;
        }
    }

    card_grid_drawer::draw_card_frame(frame, card_geometry_for(box), plus,
                                      state, opacity, true);
}

void card_grid_drawer::draw_dragged_card(
    engine::ui::frame &frame, std::string_view family, const card_view &card,
    std::size_t index, reorder_list_view &reorder, const card_grid_style &style,
    float opacity) {
    const widget_id body_id =
        card_grid_drawer::card_widget_key(family, index, card_widget::Body);

    widget_state &state = frame.state(body_id);

    const engine::ui::rect box = drag_list_box(
        reorder, {.x = 0.0F, .y = 0.0F, .w = style.width, .h = style.height},
        frame.pointer().mouse());

    const card_geometry geometry = card_geometry_for(box);

    card_grid_drawer::draw_card_frame(frame, geometry, card, state, opacity,
                                      false);

    if (card.deletable && !card.disabled) {
        const widget_id delete_id = card_grid_drawer::card_widget_key(
            family, index, card_widget::Delete);

        widget_state &remove = frame.state(delete_id);

        card_surface_helpers::draw_card_cross(frame, delete_id, remove,
                                              geometry, false, opacity);
    }
}

void card_grid_drawer::apply_drop_result(reorder_list_view &reorder,
                                         const std::vector<card_view> &cards,
                                         card_grid_result &result) {
    const std::size_t from = drag_list_dragged(reorder);
    const std::size_t to = reorder.drop;
    const bool moved = reorder.moved;

    const std::optional<std::size_t> pressed =
        drag_list_helpers::drag_list_end(reorder);

    if (pressed.has_value()) {
        result.pressed = pressed;
    } else if (moved && from != to && from < cards.size() &&
               to < cards.size()) {
        result.moved_from = from;
        result.moved_to = to;
    }
}
} // namespace manotete::game::ui
