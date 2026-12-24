#include "manotete/game/ui/cards.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/drag_list.h"

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float hover_speed = 8.0F;

/// The widgets of one card that keep their own hover and press state.
enum class card_widget : std::uint8_t { Body, Delete, Plus, Count };

/// Keys one card widget by list family and index, so the grid does not build a
/// temporary name string for every visible card each frame.
/// @param family Card family name selecting the displayed collection.
/// @param index Zero-based index into the surrounding list.
/// @param part Borrowed card_widget supplied by the caller.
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

/// Paints one card through the shared card surface — face, image, feedback,
/// name bar and, for the add card, the plus mark — all from one geometry so
/// the parts can never land on different rects again.
struct cards_local {
    static void draw_card_frame(frame &frame, const card_geometry &geometry,
                                const card_view &card, widget_state &state,
                                float opacity, bool plus);

    static void sync_drag_slots(frame &frame,
                                const std::vector<card_view> &cards,
                                reorder_list_view *reorder, const rect &area,
                                const card_grid_style &style,
                                std::size_t columns, bool dragging,
                                std::optional<std::size_t> dragged);

    static void handle_delete_press(frame &frame, widget_id delete_id,
                                    bool over_delete, bool dragging,
                                    std::size_t index,
                                    card_grid_result &result);

    static void draw_grid_card(frame &frame, std::string_view family,
                               std::size_t index, const card_view &card,
                               const rect &box, reorder_list_view *reorder,
                               bool dragging, bool &touch_started,
                               card_grid_result &result, float opacity);

    static void draw_plus_card(frame &frame, std::string_view family,
                               const rect &area, std::size_t count,
                               std::size_t columns,
                               const card_grid_style &style,
                               std::string_view plus_label, bool dragging,
                               card_grid_result &result, float opacity);

    static void draw_dragged_card(frame &frame, std::string_view family,
                                  const card_view &card, std::size_t index,
                                  reorder_list_view &reorder,
                                  const card_grid_style &style, float opacity);

    static void apply_drop_result(reorder_list_view &reorder,
                                  const std::vector<card_view> &cards,
                                  card_grid_result &result);
};

void cards_local::draw_card_frame(frame &frame, const card_geometry &geometry,
                                  const card_view &card, widget_state &state,
                                  float opacity, bool plus) {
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

/// Tracks which slot the pointer is over while a card is dragged, then animates
/// the rows the remaining cards slide into.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param cards Laid-out link cards whose boxes are considered.
/// @param reorder Optional drag-reorder view, or nullptr when reordering is
/// off.
/// @param area Screen rectangle in logical pixels.
/// @param style Visual style constants applied to the drawn widget.
/// @param columns Count or index used by columns.
/// @param dragging True while a drag gesture is in progress.
/// @param dragged Borrowed std::optional<std::size_t> supplied by the caller.
/// @throws std::bad_alloc when allocating state or buffers.
void cards_local::sync_drag_slots(frame &frame,
                                  const std::vector<card_view> &cards,
                                  reorder_list_view *reorder, const rect &area,
                                  const card_grid_style &style,
                                  std::size_t columns, bool dragging,
                                  std::optional<std::size_t> dragged) {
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

/// The delete cross keeps its own press, so a release over it deletes the card
/// instead of opening it.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param delete_id Borrowed widget_id supplied by the caller.
/// @param over_delete True to enable over delete; false to leave it off.
/// @param dragging True while a drag gesture is in progress.
/// @param index Zero-based index into the surrounding list.
/// @param result Result value propagated to the caller.
void cards_local::handle_delete_press(frame &frame, widget_id delete_id,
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

/// Draws one card of the grid and routes its press, release and long press,
/// which either opens the card, starts a drag or deletes it.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param family Card family name selecting the displayed collection.
/// @param index Zero-based index into the surrounding list.
/// @param card Read-only card_view borrowed for the call.
/// @param box Rectangle the widget occupies in logical pixels.
/// @param reorder Optional drag-reorder view, or nullptr when reordering is
/// off.
/// @param dragging True while a drag gesture is in progress.
/// @param touch_started True to enable touch started; false to leave it off.
/// @param result Result value propagated to the caller.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void cards_local::draw_grid_card(frame &frame, std::string_view family,
                                 std::size_t index, const card_view &card,
                                 const rect &box, reorder_list_view *reorder,
                                 bool dragging, bool &touch_started,
                                 card_grid_result &result, float opacity) {
    const card_geometry geometry = card_geometry_for(box);

    const widget_id body_id = card_widget_key(family, index, card_widget::Body);

    const widget_id delete_id =
        card_widget_key(family, index, card_widget::Delete);

    widget_state &body = frame.state(body_id);
    widget_state &remove = frame.state(delete_id);

    const bool enabled = !card.disabled;

    // A card that is still fading in takes no input and shows no hover, the
    // same contract the toolkit card kept.
    const bool interactive = enabled && opacity >= 1.0F;

    const bool hot = interactive && frame.hot(box);

    const bool over_delete =
        card.deletable && interactive && frame.hot(card_cross_slot(geometry));

    cards_local::handle_delete_press(frame, delete_id, over_delete, dragging,
                                     index, result);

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

    cards_local::draw_card_frame(frame, geometry, card, body, opacity, false);

    if (card.deletable && enabled) {
        card_surface_helpers::draw_card_cross(frame, delete_id, remove,
                                              geometry, interactive, opacity);
    }
}

/// The add card always sits after the last card, so it never takes part in the
/// reorder.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param family Card family name selecting the displayed collection.
/// @param area Screen rectangle in logical pixels.
/// @param count Number of entries or repetitions requested; zero produces none.
/// @param columns Count or index used by columns.
/// @param style Visual style constants applied to the drawn widget.
/// @param plus_label Borrowed UTF-8 text; must outlive the call.
/// @param dragging True while a drag gesture is in progress.
/// @param result Result value propagated to the caller.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void cards_local::draw_plus_card(frame &frame, std::string_view family,
                                 const rect &area, std::size_t count,
                                 std::size_t columns,
                                 const card_grid_style &style,
                                 std::string_view plus_label, bool dragging,
                                 card_grid_result &result, float opacity) {
    const rect box = card_slot(area, count, columns, style);

    card_view plus;

    plus.name = plus_label;

    const widget_id id = card_widget_key(family, 0, card_widget::Plus);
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

    cards_local::draw_card_frame(frame, card_geometry_for(box), plus, state,
                                 opacity, true);
}

/// The held card floats above the remaining rows, drawn last at the pointer.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param family Card family name selecting the displayed collection.
/// @param card Read-only card_view borrowed for the call.
/// @param index Zero-based index into the surrounding list.
/// @param reorder Optional drag-reorder view, or nullptr when reordering is
/// off.
/// @param style Visual style constants applied to the drawn widget.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void cards_local::draw_dragged_card(frame &frame, std::string_view family,
                                    const card_view &card, std::size_t index,
                                    reorder_list_view &reorder,
                                    const card_grid_style &style,
                                    float opacity) {
    const widget_id body_id = card_widget_key(family, index, card_widget::Body);

    widget_state &state = frame.state(body_id);

    const rect box = drag_list_box(
        reorder, {.x = 0.0F, .y = 0.0F, .w = style.width, .h = style.height},
        frame.pointer().mouse());

    const card_geometry geometry = card_geometry_for(box);

    cards_local::draw_card_frame(frame, geometry, card, state, opacity, false);

    if (card.deletable && !card.disabled) {
        const widget_id delete_id =
            card_widget_key(family, index, card_widget::Delete);

        widget_state &remove = frame.state(delete_id);

        card_surface_helpers::draw_card_cross(frame, delete_id, remove,
                                              geometry, false, opacity);
    }
}

/// A drag that ended over a card reports the move, and one released without
/// moving reports the card it started on.
/// @param reorder Optional drag-reorder view, or nullptr when reordering is
/// off.
/// @param cards Laid-out link cards whose boxes are considered.
/// @param result Result value propagated to the caller.
void cards_local::apply_drop_result(reorder_list_view &reorder,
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
} // namespace

bool message_modal_closed(const fade &modal) { return modal.released(); }

card_grid_layout measure_card_grid(const rect &area, std::size_t count,
                                   bool plus, const card_grid_style &style) {
    card_grid_layout layout;
    const float stride = style.width + style.gap;

    if (stride > 0.0F) {
        layout.columns = static_cast<std::size_t>(std::max(
            1, static_cast<int>(std::floor((area.w + style.gap) / stride))));
    }

    const std::size_t total = count + (plus ? 1U : 0U);

    layout.rows =
        layout.columns > 0 ? (total + layout.columns - 1) / layout.columns : 0;

    layout.height =
        static_cast<float>(layout.rows) * (style.height + style.gap);

    return layout;
}

card_grid_result cards_helpers::draw_card_grid(
    frame &frame, std::string_view family, const rect &area,
    const std::vector<card_view> &cards, std::string_view plus_label,
    const card_grid_style &style, reorder_list_view *reorder, float opacity) {
    card_grid_result result;

    if (cards.empty() && plus_label.empty()) {
        return result;
    }

    const card_grid_layout layout =
        measure_card_grid(area, cards.size(), !plus_label.empty(), style);

    const bool dragging = reorder != nullptr && drag_list_active(*reorder);

    const std::optional<std::size_t> dragged =
        dragging ? std::optional<std::size_t>{drag_list_dragged(*reorder)}
                 : std::nullopt;

    cards_local::sync_drag_slots(frame, cards, reorder, area, style,
                                 layout.columns, dragging, dragged);

    bool touch_started = false;

    for (std::size_t index = 0; index < cards.size(); ++index) {
        if (index == dragged) {
            continue;
        }

        const card_view &card = cards.at(index);

        const rect box = dragging
                             ? reorder->slots.at(index)
                             : card_slot(area, index, layout.columns, style);

        cards_local::draw_grid_card(frame, family, index, card, box, reorder,
                                    dragging, touch_started, result, opacity);
    }

    if (!plus_label.empty()) {
        cards_local::draw_plus_card(frame, family, area, cards.size(),
                                    layout.columns, style, plus_label, dragging,
                                    result, opacity);
    }

    if (dragged.has_value() && *dragged < cards.size()) {
        cards_local::draw_dragged_card(frame, family, cards.at(*dragged),
                                       *dragged, *reorder, style, opacity);
    }

    if (reorder != nullptr && drag_list_active(*reorder) &&
        (frame.pointer().buttons().released ||
         frame.pointer().touch().finger_released)) {
        cards_local::apply_drop_result(*reorder, cards, result);
    }

    return result;
}
} // namespace manotete::game::ui
