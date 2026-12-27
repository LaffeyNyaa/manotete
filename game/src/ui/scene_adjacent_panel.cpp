#include "manotete/game/ui/scene_adjacent_panel.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/drag_list.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/scene_adjacency.h"
#include "manotete/game/ui/scene_edit_adjacent.h"
#include "manotete/game/ui/scene_edit_form.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::i18n::tr;
using engine::ui::color;
using engine::ui::corners;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float adjacent_padding = 12.0F;
constexpr float remove_padding = 16.0F;
constexpr float remove_gap = 8.0F;

/// The delete button idles dark and brightens on hover, the inverse of the
/// ordinary hover ladder, so the steps are named by role to keep the order
/// unmistakable at the call site.
const color remove_idle = engine::ui::theme::danger_press;

const color remove_hover_face = engine::ui::theme::danger;
const color remove_press_face = engine::ui::theme::danger_deep;

std::string_view adjacent_name(const data::map &map_data, int target) {
    return map_data.scenes.at(static_cast<std::size_t>(target)).name;
}

/// One box per row slot, or empty when nothing is being dragged.
/// @param view Read-only view state consulted for this frame.
/// @param area Screen rectangle in logical pixels.
/// @param rows_top Scalar value in rows top, in the units of the surrounding
/// layout.
/// @param adjacent_count Count or index used by adjacent count.
/// @return The resulting collection, empty when there is nothing to report.
/// @throws std::bad_alloc when allocating state or buffers.
std::vector<rect> drag_slot_boxes(const scene_state &view, const rect &area,
                                  float rows_top, std::size_t adjacent_count) {
    if (!drag_list_active(view.adjacent)) {
        return {};
    }

    std::vector<rect> cells;
    cells.reserve(adjacent_count);

    std::ranges::transform(
        std::views::iota(std::size_t{0}, adjacent_count),
        std::back_inserter(cells), [rows_top, area](std::size_t slot) {
            return rect{
                .x = area.x,
                .y = rows_top + (static_cast<float>(slot) *
                                 (scene_adjacent_panel::adjacent_height +
                                  scene_adjacent_panel::adjacent_gap)),
                .w = area.w,
                .h = scene_adjacent_panel::adjacent_height,
            };
        });

    return cells;
}
} // namespace

void scene_adjacent_panel::confirm_adjacent_dialog(core::game &game,
                                                   scene_state &view) {
    core::map_editor_state &editor = game.map_editor();
    data::map *map_data = game.current_map();
    const std::size_t choice = editor.adjacent_add_index;

    if (map_data != nullptr && choice > 0) {
        const std::vector<std::size_t> candidates =
            scene_candidate_indices(*map_data, editor.scene_index);

        if (choice <= candidates.size()) {
            map_data->scene_add_adjacent(editor.scene_index,
                                         candidates.at(choice - 1));

            std::ignore = game.data()->map_save(*map_data);
        }
    }

    game.editors_ui().close_adjacent_dialog(view);
}

void scene_adjacent_panel::draw_adjacent_faces(
    frame &frame, const rect &name_box, std::string_view name,
    const rect &remove_box, const scene_adjacent_panel::adjacent_face &face) {
    const corners radius =
        engine::ui::uniform_corners(engine::ui::theme::control_radius);

    const color name_face = engine::ui::with_state(
        engine::ui::theme::control, engine::ui::theme::control_hover,
        engine::ui::theme::control_press, face.name_hover, face.name_press);

    const color name_line = engine::ui::with_state(
        engine::ui::theme::border, engine::ui::theme::border_hover,
        engine::ui::theme::border_press, face.name_hover, face.name_press);

    frame.surfaces().draw().fill_rounded(name_box, name_face, radius);

    frame.surfaces().draw().stroke(name_box, name_line, radius,
                                   engine::ui::theme::stroke);

    const rect name_text{
        .x = name_box.x + adjacent_padding + engine::ui::theme::stroke,
        .y = name_box.y,
        .w = name_box.w - (adjacent_padding * 2.0F),
        .h = name_box.h,
    };

    form_helpers::elided_label(frame, name_text, name,
                               engine::ui::theme::body_size,
                               engine::ui::theme::body_text, text_align::Left);

    const color remove_face = engine::ui::with_state(
        remove_idle, remove_hover_face, remove_press_face, face.remove_hover,
        face.remove_press);

    const color line_color = engine::ui::with_state(
        remove_press_face, remove_hover_face, remove_press_face,
        face.remove_hover, face.remove_press);

    frame.surfaces().draw().fill_rounded(remove_box, remove_face, radius);

    frame.surfaces().draw().stroke(remove_box, line_color, radius,
                                   engine::ui::theme::stroke);

    screen_helpers::label(frame, remove_box,
                          tr(engine::i18n::key::commonDelete), 18,
                          engine::ui::theme::on_danger, text_align::Center);
}

scene_adjacent_panel::adjacent_row_result
scene_adjacent_panel::draw_adjacent_row(
    frame &frame, const rect &row_box, std::string_view name, std::size_t index,
    const scene_adjacent_panel::adjacent_row_widths &widths) {
    const float name_width = widths.name;
    const float remove_width = widths.remove;

    const rect name_box{
        .x = row_box.x,
        .y = row_box.y,
        .w = name_width,
        .h = row_box.h,
    };

    const rect remove_box{
        .x = row_box.x + name_width + remove_gap,
        .y = row_box.y,
        .w = remove_width,
        .h = row_box.h,
    };

    const widget_id name_id = widget_key("adjacent-name", index);

    const widget_id remove_id = widget_key("adjacent-remove", index);

    scene_adjacent_panel::adjacent_row_result result;

    result.pressed = frame.pointer().buttons().pressed &&
                     frame.focus().pressed_id() == 0 && frame.hot(row_box) &&
                     !remove_box.contains(frame.pointer().mouse());

    widget_state &name_state = frame.state(name_id);
    frame.buttons().pressable(name_id, name_box, name_state, true);

    widget_state &remove_state = frame.state(remove_id);

    result.removed =
        frame.buttons().pressable(remove_id, remove_box, remove_state, true);

    const bool row_hover = frame.hot(row_box);

    // The name card lights for the whole row band, wider than its own box, so
    // that share eases on a row-level slot; the name widget's own hover only
    // ever tracks the box pressable gave it.
    widget_state &row_state = frame.state(widget_key("adjacent-row", index));

    frame.approach(row_state.hover, engine::ui::glide{
                                        .target = row_hover ? 1.0F : 0.0F,
                                        .speed = engine::ui::hover_speed,
                                    });

    const scene_adjacent_panel::adjacent_face face{
        .name_hover = row_state.hover,
        .name_press = name_state.press,
        .remove_hover = remove_state.hover,
        .remove_press = remove_state.press,
    };

    scene_adjacent_panel::draw_adjacent_faces(frame, name_box, name, remove_box,
                                              face);

    return result;
}

float scene_adjacent_panel::empty_rows_height(frame &frame, float width) {
    text_style style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::secondary);

    style.wrap = true;

    return frame.surfaces().text().measure_height(
        tr(engine::i18n::key::sceneNoAdjacent), style, width);
}

/// Marks the slot the dragged row is hovering over.
/// @param view View state read and updated for this frame.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param cells Read-only std::vector<rect> borrowed for the call.
/// @throws std::bad_alloc when allocating state or buffers.
void scene_adjacent_panel::hover_drag_slot(scene_state &view,
                                           const frame &frame,
                                           const std::vector<rect> &cells) {
    const std::size_t dragged = drag_list_dragged(view.adjacent);

    for (std::size_t index = 0; index < cells.size(); ++index) {
        if (index == dragged) {
            continue;
        }

        const std::size_t slot = drag_list_slot(view.adjacent, index);

        if (cells.at(slot).contains({
                .x = frame.pointer().mouse().x,
                .y = frame.pointer().mouse().y,
            })) {
            drag_list_helpers::drag_list_hover(view.adjacent, slot);
            break;
        }
    }
}

/// Applies a delete or a finished reorder once the interaction settles.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param view View state read and updated for this frame.
/// @param map_data Mutable map entity whose fields and files are updated.
/// @param item Single element of the caller's collection, borrowed for the
/// call.
/// @param removed_index Borrowed std::optional<std::size_t> supplied by the
/// caller.
void scene_adjacent_panel::commit_adjacent_changes(
    core::game &game, frame &frame, scene_state &view, data::map &map_data,
    const data::scene &item, std::optional<std::size_t> removed_index) {
    core::map_editor_state &editor = game.map_editor();

    if (removed_index.has_value() && *removed_index < item.adjacent.size()) {
        const auto target =
            static_cast<std::size_t>(item.adjacent.at(*removed_index));

        map_data.scene_remove_adjacent(editor.scene_index, target);
        std::ignore = game.data()->map_save(map_data);
        view.adjacent = {};

        return;
    }

    const bool released =
        frame.pointer().buttons().released ||
        (view.adjacent.touch_drag && frame.pointer().touch().finger_released);

    if (!drag_list_active(view.adjacent) || !released) {
        return;
    }

    const std::size_t from = drag_list_dragged(view.adjacent);
    const std::size_t to = view.adjacent.drop;
    const bool moved = view.adjacent.moved;

    drag_list_helpers::drag_list_end(view.adjacent);

    if (moved && from != to && from < item.adjacent.size() &&
        to < item.adjacent.size()) {
        map_data.scene_move_adjacent(editor.scene_index, from, to);
        std::ignore = game.data()->map_save(map_data);
    }
}

scene_adjacent_panel::adjacent_panel_layout
scene_adjacent_panel::measure_panel(frame &frame, const rect &area, float top) {
    scene_adjacent_panel::adjacent_panel_layout layout;

    layout.add_top =
        top + section_height +
        std::max(section_after, scene_adjacent_panel::adjacent_gap);

    const text_style body_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text);

    const float add_width =
        frame.surfaces().text().measure(tr(engine::i18n::key::commonAdd),
                                        body_style) +
        ((remove_padding + engine::ui::theme::stroke) * 2.0F);

    layout.add_box = {
        .x = area.x,
        .y = layout.add_top,
        .w = add_width,
        .h = scene_adjacent_panel::adjacent_height,
    };

    layout.remove_width = frame.surfaces().text().measure(
                              tr(engine::i18n::key::commonDelete), body_style) +
                          ((remove_padding + engine::ui::theme::stroke) * 2.0F);

    layout.name_width = area.w - layout.remove_width - remove_gap;

    layout.rows_top = layout.add_top + scene_adjacent_panel::adjacent_height +
                      scene_adjacent_panel::adjacent_gap;

    return layout;
}

void scene_adjacent_panel::draw_add_controls(
    frame &frame, core::map_editor_state &editor, scene_state &view,
    const data::map &map_data,
    const scene_adjacent_panel::adjacent_panel_layout &layout) {
    engine::ui::button_style add_style;
    add_style.disabled = !scene_has_candidates(map_data, editor.scene_index);

    if (frame.buttons().button(widget_key("adjacent-add"), layout.add_box,
                               tr(engine::i18n::key::commonAdd), add_style)) {
        editor.adjacent_add_index = 0;
        editor.adjacent_add_open = true;
        view.adjacent_open = false;
    }
}

std::optional<std::size_t> scene_adjacent_panel::draw_rows(
    frame &frame, scene_state &view, const data::map &map_data,
    const data::scene &item, const rect &area,
    const scene_adjacent_panel::adjacent_panel_layout &layout) {
    std::optional<std::size_t> removed_index;
    const bool dragging = drag_list_active(view.adjacent);
    const std::size_t dragged = drag_list_dragged(view.adjacent);
    const std::size_t adjacent_count = item.adjacent.size();

    const auto slot_box = [&](std::size_t slot) {
        return rect{
            .x = area.x,
            .y = layout.rows_top + (static_cast<float>(slot) *
                                    (scene_adjacent_panel::adjacent_height +
                                     scene_adjacent_panel::adjacent_gap)),
            .w = area.w,
            .h = scene_adjacent_panel::adjacent_height,
        };
    };

    const std::vector<rect> cells =
        drag_slot_boxes(view, area, layout.rows_top, adjacent_count);

    if (!cells.empty()) {
        hover_drag_slot(view, frame, cells);

        drag_list_helpers::drag_list_animate(
            view.adjacent, frame.metrics().dt(), cells, adjacent_count);
    }

    for (std::size_t index = 0; index < adjacent_count; ++index) {
        if (dragging && index == dragged) {
            continue;
        }

        const rect row_box =
            dragging ? view.adjacent.slots.at(index) : slot_box(index);

        const scene_adjacent_panel::adjacent_row_result result =
            draw_adjacent_row(
                frame, row_box,
                adjacent_name(map_data, item.adjacent.at(index)), index,
                {.name = layout.name_width, .remove = layout.remove_width});

        if (frame.pointer().touch().long_pressed &&
            !drag_list_active(view.adjacent) &&
            frame.hot({
                .x = row_box.x,
                .y = row_box.y,
                .w = layout.name_width,
                .h = row_box.h,
            })) {
            drag_list_helpers::drag_list_begin_touch(view.adjacent, index,
                                                     row_box);
        } else if (result.pressed && !frame.pointer().touch().finger_down) {
            drag_list_helpers::drag_list_begin(
                view.adjacent, index, frame.pointer().mouse(), row_box);
        }

        if (result.removed && !drag_list_active(view.adjacent)) {
            removed_index = index;
            break;
        }
    }

    return removed_index;
}

void scene_adjacent_panel::draw_empty(frame &frame, const rect &area,
                                      float rows_top) {
    text_style empty_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::secondary);

    empty_style.wrap = true;
    const std::string_view empty_label = tr(engine::i18n::key::sceneNoAdjacent);

    const float empty_height = frame.surfaces().text().measure_height(
        empty_label, empty_style, area.w);

    frame.surfaces().text().draw(
        frame.surfaces().draw(), empty_label,
        {.x = area.x, .y = rows_top, .w = area.w, .h = empty_height},
        empty_style);
}

void scene_adjacent_panel::draw_held_row(
    frame &frame, scene_state &view, const data::map &map_data,
    const data::scene &item, const rect &area,
    const scene_adjacent_panel::adjacent_panel_layout &layout) {
    const std::size_t dragged = drag_list_dragged(view.adjacent);

    const rect held_row =
        drag_list_box(view.adjacent,
                      {.x = area.w, .y = scene_adjacent_panel::adjacent_height},
                      frame.pointer().mouse());

    const rect held_name{
        .x = held_row.x,
        .y = held_row.y,
        .w = layout.name_width,
        .h = held_row.h,
    };

    const rect held_remove{
        .x = held_row.x + layout.name_width + remove_gap,
        .y = held_row.y,
        .w = layout.remove_width,
        .h = held_row.h,
    };

    frame.deferred().queue_popup(
        [&frame, held_name, held_remove,
         held_label = adjacent_name(map_data, item.adjacent.at(dragged))] {
            scene_adjacent_panel::draw_adjacent_faces(
                frame, held_name, held_label, held_remove, {});
        });
}
} // namespace manotete::game::ui
