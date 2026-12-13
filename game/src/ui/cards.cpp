#include "manotete/game/ui/cards.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/drag_list.h"

namespace manotete::game::ui {
namespace {
using engine::gpu::texture_id;
using engine::ui::color;
using engine::ui::corners;
using engine::ui::image_style;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float hover_speed = 8.0f;
constexpr float delete_margin = 6.0f;
constexpr float delete_size = 26.0f;
constexpr float name_bar_height = 28.0f;
constexpr float name_bar_inset = 4.0f;
constexpr float plus_mark_size = 56.0f;
constexpr int card_name_size = 18;

const color plus_mark_color = engine::ui::rgb(0xB23A46);
const color delete_background = engine::ui::theme::accent_press;
const color delete_active = engine::ui::rgb(0x5E0A10);
const color disabled_border = engine::ui::rgb(0x24242B);

color with_state(const color &base, const color &hover, const color &press,
                 float hover_amount, float press_amount) {
    const color value = engine::ui::mix(base, hover, hover_amount);
    return engine::ui::mix(value, press, press_amount);
}

/** The widgets of one card that keep their own hover and press state. */
enum class card_widget : std::uint8_t { Body, Delete, Plus, Count };

/** Keys one card widget by list family and index, so the grid does not build a
    temporary name string for every visible card each frame. */
widget_id card_widget_key(std::string_view family, std::size_t index,
                          card_widget part) {
    const auto stride = static_cast<std::size_t>(card_widget::Count);

    return widget_key(family,
                      (index * stride) + static_cast<std::size_t>(part));
}

rect card_slot(const rect &area, std::size_t index, std::size_t columns,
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

text_style name_style(const color &tint) {
    return engine::ui::make_text_style(card_name_size, tint, text_align::Center,
                                       name_bar_height);
}

rect contain_rect(const rect &content, float aspect) {
    if (aspect <= 0.0f) {
        return content;
    }

    float width = content.w;
    float height = content.w / aspect;

    if (height > content.h) {
        height = content.h;
        width = content.h * aspect;
    }

    width = std::max(1.0f, std::floor(width));
    height = std::max(1.0f, std::floor(height));

    return {
        .x = content.x + ((content.w - width) * 0.5f),
        .y = content.y + ((content.h - height) * 0.5f),
        .w = width,
        .h = height,
    };
}

void draw_image(frame_state &frame, const rect &content, const card_view &card,
                float opacity) {
    if (card.image == engine::gpu::texture_none) {
        return;
    }

    image_style style;

    style.radius = engine::ui::uniform_corners(engine::ui::theme::card_radius -
                                               engine::ui::theme::stroke);

    style.tint = color{
        .r = 255,
        .g = 255,
        .b = 255,
        .a = static_cast<std::uint8_t>(opacity * 255.0f),
    };

    if (card.fit == card_fit::Cover) {
        style.cover = true;
        frame.draw->image(card.image, content, style, card.image_aspect);

        return;
    }

    style.cover = false;

    const rect target =
        card.fit == card_fit::Contain
            ? contain_rect(content.inset(engine::ui::theme::stroke),
                           card.image_aspect)
            : content;

    frame.draw->image(card.image, target, style, card.image_aspect);
}

void draw_name_bar(frame_state &frame, const rect &box, const card_view &card,
                   float opacity) {
    if (card.name.empty()) {
        return;
    }

    const rect content = box.inset(engine::ui::theme::stroke);
    const float line_y = content.bottom() - name_bar_height - 1.0f;

    const rect bar{
        .x = content.x,
        .y = line_y + 1.0f,
        .w = content.w,
        .h = name_bar_height,
    };

    const corners radius{
        .top_left = 0.0f,
        .top_right = 0.0f,
        .bottom_right = engine::ui::theme::card_radius - 1.0f,
        .bottom_left = engine::ui::theme::card_radius - 1.0f,
    };

    frame.draw->fill_rounded(
        bar, engine::ui::theme::card_bar.scaled_alpha(opacity), radius);

    frame.draw->fill({.x = bar.x, .y = line_y, .w = bar.w, .h = 1.0f},
                     engine::ui::theme::card_bar_line.scaled_alpha(opacity));

    frame.text->draw(*frame.draw, card.name,
                     bar.inset(name_bar_inset, 0.0f, name_bar_inset, 0.0f),
                     name_style(card.name_tint.scaled_alpha(opacity)));
}

void draw_delete_button(frame_state &frame, widget_id id, const rect &content,
                        widget_state &state, bool enabled, float opacity) {
    const rect box{
        .x = content.right() - delete_margin - delete_size,
        .y = content.y + delete_margin,
        .w = delete_size,
        .h = delete_size,
    };

    const bool hot = enabled && frame.hot(box);

    frame.approach(state.hover, engine::ui::glide{
                                    .target = hot ? 1.0f : 0.0f,
                                    .speed = hover_speed,
                                });

    const bool held = frame.mouse_down && frame.pressed_id == id;

    frame.approach(state.press, engine::ui::glide{
                                    .target = held && enabled ? 1.0f : 0.0f,
                                    .speed = engine::ui::card_press_speed,
                                });

    const color face = with_state(delete_background, engine::ui::theme::accent,
                                  delete_active, state.hover, state.press);

    const color cross =
        with_state(engine::ui::theme::body_text, engine::ui::theme::on_accent,
                   engine::ui::theme::on_accent, state.hover, state.press);

    const corners radius =
        engine::ui::uniform_corners(engine::ui::theme::control_radius);

    frame.draw->fill_rounded(box, face.scaled_alpha(opacity), radius);

    frame.draw->stroke(box,
                       engine::ui::theme::accent_deep.scaled_alpha(opacity),
                       radius, engine::ui::theme::stroke);

    text_style style = engine::ui::make_text_style(
        19, cross.scaled_alpha(opacity), text_align::Center, box.h);

    frame.text->draw(*frame.draw, "\xC3\x97", box, style);
}

void draw_card_frame(frame_state &frame, const rect &box, const card_view &card,
                     widget_state &state, float opacity, bool plus) {
    const corners radius =
        engine::ui::uniform_corners(engine::ui::theme::card_radius);

    const rect content = box.inset(engine::ui::theme::stroke);

    const corners inner =
        engine::ui::uniform_corners(engine::ui::theme::card_radius - 1.0f);

    color line = engine::ui::theme::border;

    if (card.selected) {
        line = engine::ui::theme::accent;
    } else if (state.press > 0.0f) {
        line =
            engine::ui::mix(line, engine::ui::theme::accent_deep, state.press);
    } else {
        line =
            engine::ui::mix(line, engine::ui::theme::border_hover, state.hover);
    }

    if (card.disabled) {
        line = disabled_border;
    }

    frame.draw->fill_gradient(
        box, engine::ui::theme::card_top.scaled_alpha(opacity),
        engine::ui::theme::surface.scaled_alpha(opacity), radius);

    draw_image(frame, content, card, card.disabled ? opacity * 0.45f : opacity);

    if (state.hover > 0.0f) {
        frame.draw->fill_rounded(
            content,
            color{
                .r = 255,
                .g = 255,
                .b = 255,
                .a = static_cast<std::uint8_t>(state.hover * 0.16f * 255.0f *
                                               opacity),
            },
            inner);
    }

    if (state.press > 0.0f) {
        frame.draw->fill_rounded(
            content,
            color{
                .r = 0,
                .g = 0,
                .b = 0,
                .a = static_cast<std::uint8_t>(state.press * 0.24f * 255.0f *
                                               opacity),
            },
            inner);
    }

    draw_name_bar(frame, box, card, opacity);

    if (plus) {
        text_style style = engine::ui::make_text_style(
            static_cast<int>(plus_mark_size),
            plus_mark_color.scaled_alpha(opacity), text_align::Center, box.h);

        frame.text->draw(*frame.draw, "+", box, style);
    }

    frame.draw->stroke(box, line.scaled_alpha(opacity), radius,
                       engine::ui::theme::stroke);
}

/** Tracks which slot the pointer is over while a card is dragged, then animates
    the rows the remaining cards slide into. */
void sync_drag_slots(frame_state &frame, const std::vector<card_view> &cards,
                     reorder_list_view *reorder, const rect &area,
                     const card_grid_style &style, std::size_t columns,
                     bool dragging, std::size_t dragged) {
    std::vector<rect> cells;

    if (dragging) {
        cells.resize(cards.size());

        for (std::size_t slot = 0; slot < cards.size(); ++slot) {
            cells.at(slot) = card_slot(area, slot, columns, style);
        }

        for (std::size_t index = 0; index < cards.size(); ++index) {
            if (index == dragged) {
                continue;
            }

            const std::size_t slot = drag_list_slot(*reorder, index);

            if (cells.at(slot).contains(
                    {.x = frame.mouse.x, .y = frame.mouse.y})) {
                drag_list_hover(*reorder, slot);
                break;
            }
        }
    }

    if (reorder != nullptr) {
        drag_list_animate(*reorder, frame.dt, cells, cards.size());
    }
}

/** The delete cross keeps its own press, so a release over it deletes the card
    instead of opening it. */
void handle_delete_press(frame_state &frame, widget_id delete_id,
                         bool over_delete, bool dragging, std::size_t index,
                         card_grid_result &result) {
    if (over_delete && frame.mouse_pressed && frame.pressed_id == 0 &&
        !dragging) {
        frame.pressed_id = delete_id;
    }

    if (frame.mouse_released && frame.pressed_id == delete_id) {
        frame.pressed_id = 0;

        if (over_delete) {
            result.deleted = index;
        }
    }
}

/** Draws one card of the grid and routes its press, release and long press,
    which either opens the card, starts a drag or deletes it. */
void draw_grid_card(frame_state &frame, std::string_view family,
                    std::size_t index, const card_view &card, const rect &box,
                    reorder_list_view *reorder, bool dragging,
                    bool &touch_started, card_grid_result &result,
                    float opacity) {
    const rect content = box.inset(engine::ui::theme::stroke);

    const widget_id body_id = card_widget_key(family, index, card_widget::Body);

    const widget_id delete_id =
        card_widget_key(family, index, card_widget::Delete);

    widget_state &body = frame.state(body_id);
    widget_state &remove = frame.state(delete_id);

    const bool enabled = !card.disabled;
    const bool hot = enabled && frame.hot(box);

    const bool over_delete =
        card.deletable && enabled &&
        frame.hot(rect{
            .x = content.right() - delete_margin - delete_size,
            .y = content.y + delete_margin,
            .w = delete_size,
            .h = delete_size,
        });

    handle_delete_press(frame, delete_id, over_delete, dragging, index, result);

    frame.approach(body.hover, engine::ui::glide{
                                   .target = hot && !over_delete ? 1.0f : 0.0f,
                                   .speed = hover_speed,
                               });

    const bool held = frame.mouse_down && frame.pressed_id == body_id;

    frame.approach(body.press, engine::ui::glide{
                                   .target = held ? 1.0f : 0.0f,
                                   .speed = engine::ui::card_press_speed,
                               });

    if (hot && !over_delete && frame.mouse_pressed && frame.pressed_id == 0 &&
        !dragging) {
        frame.pressed_id = body_id;

        if (reorder != nullptr && !frame.touch.finger_down) {
            drag_list_begin(*reorder, index, frame.mouse, box);
        }
    }

    if (frame.mouse_released && frame.pressed_id == body_id) {
        frame.pressed_id = 0;

        if ((reorder == nullptr || frame.touch.finger_released) &&
            frame.hot(box)) {
            result.pressed = index;
        }
    }

    if (reorder != nullptr && !dragging && !touch_started &&
        frame.touch.long_pressed && hot && !over_delete) {
        drag_list_begin_touch(*reorder, index, box);
        touch_started = true;
    }

    draw_card_frame(frame, box, card, body, opacity, false);

    if (card.deletable && enabled) {
        draw_delete_button(frame, delete_id, content, remove, enabled, opacity);
    }
}

/** The add card always sits after the last card, so it never takes part in the
    reorder. */
void draw_plus_card(frame_state &frame, std::string_view family,
                    const rect &area, std::size_t count, std::size_t columns,
                    const card_grid_style &style, std::string_view plus_label,
                    bool dragging, card_grid_result &result, float opacity) {
    const rect box = card_slot(area, count, columns, style);

    card_view plus;

    plus.name = plus_label;

    const widget_id id = card_widget_key(family, 0, card_widget::Plus);
    widget_state &state = frame.state(id);
    const bool hot = frame.hot(box);

    frame.approach(state.hover, engine::ui::glide{
                                    .target = hot ? 1.0f : 0.0f,
                                    .speed = hover_speed,
                                });

    const bool held = frame.mouse_down && frame.pressed_id == id;

    frame.approach(state.press, engine::ui::glide{
                                    .target = held ? 1.0f : 0.0f,
                                    .speed = engine::ui::card_press_speed,
                                });

    if (hot && frame.mouse_pressed && frame.pressed_id == 0 && !dragging) {
        frame.pressed_id = id;
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;

        if (frame.hot(box)) {
            result.plus_pressed = true;
        }
    }

    draw_card_frame(frame, box, plus, state, opacity, true);
}

/** The held card floats above the remaining rows, drawn last at the pointer. */
void draw_dragged_card(frame_state &frame, std::string_view family,
                       const card_view &card, std::size_t index,
                       reorder_list_view &reorder, const card_grid_style &style,
                       float opacity) {
    const widget_id body_id = card_widget_key(family, index, card_widget::Body);

    widget_state &state = frame.state(body_id);

    const rect box = drag_list_box(
        reorder, {.x = 0.0f, .y = 0.0f, .w = style.width, .h = style.height},
        frame.mouse);

    draw_card_frame(frame, box, card, state, opacity, false);

    if (card.deletable && !card.disabled) {
        const widget_id delete_id =
            card_widget_key(family, index, card_widget::Delete);

        widget_state &remove = frame.state(delete_id);

        draw_delete_button(frame, delete_id,
                           box.inset(engine::ui::theme::stroke), remove, false,
                           opacity);
    }
}

/** A drag that ended over a card reports the move, and one released without
    moving reports the card it started on. */
void apply_drop_result(reorder_list_view &reorder,
                       const std::vector<card_view> &cards,
                       card_grid_result &result) {
    const std::size_t from = drag_list_dragged(reorder);
    const std::size_t to = reorder.drop;
    const bool moved = reorder.moved;

    const std::size_t pressed = drag_list_end(reorder);

    if (pressed != no_slot) {
        result.pressed = pressed;
    } else if (moved && from != to && from < cards.size() &&
               to < cards.size()) {
        result.moved_from = from;
        result.moved_to = to;
    }
}
} // namespace

bool message_modal_closed(const fade &modal) {
    return modal.target <= 0.0f && modal.settled();
}

card_grid_layout measure_card_grid(const rect &area, std::size_t count,
                                   bool plus, const card_grid_style &style) {
    card_grid_layout layout;
    const float stride = style.width + style.gap;

    if (stride > 0.0f) {
        layout.columns = static_cast<std::size_t>(std::max(
            1, static_cast<int>(std::floor((area.w + style.gap) / stride))));
    }

    const std::size_t total = count + (plus ? 1u : 0u);

    layout.rows =
        layout.columns > 0 ? (total + layout.columns - 1) / layout.columns : 0;

    layout.height =
        static_cast<float>(layout.rows) * (style.height + style.gap);

    return layout;
}

card_grid_result draw_card_grid(frame_state &frame, std::string_view family,
                                const rect &area,
                                const std::vector<card_view> &cards,
                                std::string_view plus_label,
                                const card_grid_style &style,
                                reorder_list_view *reorder, float opacity) {
    card_grid_result result;

    if (cards.empty() && plus_label.empty()) {
        return result;
    }

    const card_grid_layout layout =
        measure_card_grid(area, cards.size(), !plus_label.empty(), style);

    const bool dragging = reorder != nullptr && drag_list_active(*reorder);

    const std::size_t dragged =
        dragging ? drag_list_dragged(*reorder) : no_card;

    sync_drag_slots(frame, cards, reorder, area, style, layout.columns,
                    dragging, dragged);

    bool touch_started = false;

    for (std::size_t index = 0; index < cards.size(); ++index) {
        if (index == dragged) {
            continue;
        }

        const card_view &card = cards.at(index);

        const rect box = dragging
                             ? reorder->slots.at(index)
                             : card_slot(area, index, layout.columns, style);

        draw_grid_card(frame, family, index, card, box, reorder, dragging,
                       touch_started, result, opacity);
    }

    if (!plus_label.empty()) {
        draw_plus_card(frame, family, area, cards.size(), layout.columns, style,
                       plus_label, dragging, result, opacity);
    }

    if (dragging && dragged < cards.size()) {
        draw_dragged_card(frame, family, cards.at(dragged), dragged, *reorder,
                          style, opacity);
    }

    if (reorder != nullptr && drag_list_active(*reorder) &&
        (frame.mouse_released || frame.touch.finger_released)) {
        apply_drop_result(*reorder, cards, result);
    }

    return result;
}
} // namespace manotete::game::ui
