#include "manotete/game/ui/scene_edit_adjacent.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/drag_list.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/scene_adjacency.h"
#include "manotete/game/ui/scene_edit_form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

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

constexpr float adjacent_gap = 8.0F;
constexpr float adjacent_height = 36.0F;
constexpr float adjacent_padding = 12.0F;
constexpr float remove_padding = 16.0F;
constexpr float remove_gap = 8.0F;

constexpr float dialog_width = 460.0F;
constexpr float dialog_row_gap = 8.0F;
constexpr float dialog_footer_gap = 16.0F;

/** The margin the dialog keeps from every edge of the safe viewport, so a
    window narrower than the dialog clamps its dropdown instead of pushing the
    footer buttons off screen. */
constexpr float dialog_margin = 12.0F;

/** The delete button idles dark and brightens on hover, the inverse of the
    ordinary hover ladder, so the steps are named by role to keep the order
    unmistakable at the call site. */
const color remove_idle = engine::ui::theme::danger_press;

const color remove_hover_face = engine::ui::theme::danger;
const color remove_press_face = engine::ui::theme::danger_deep;

/** The eased hover and press shares every face of one adjacency row paints
    with, so a state change interpolates instead of swapping colors. */
struct adjacent_face {
    float name_hover = 0.0F;
    float name_press = 0.0F;
    float remove_hover = 0.0F;
    float remove_press = 0.0F;
};

struct adjacent_row_result {
    bool pressed = false;
    bool removed = false;
};

std::string_view adjacent_name(const data::map &map_data, int target) {
    return map_data.scenes.at(static_cast<std::size_t>(target)).name;
}

void confirm_adjacent_dialog(core::state &game, scene_state &view) {
    core::map_editor_state &editor = game.map_editor;
    data::map *map_data = editor::current_map(game);
    const std::size_t choice = editor.adjacent_add_index;

    if (map_data != nullptr && choice > 0) {
        const std::vector<std::size_t> candidates =
            scene_candidate_indices(*map_data, editor.scene_index);

        if (choice <= candidates.size()) {
            map_data->scene_add_adjacent(editor.scene_index,
                                         candidates.at(choice - 1));

            std::ignore = game.data->map_save(*map_data);
        }
    }

    close_adjacent_dialog(game, view);
}

void draw_adjacent_faces(frame_state &frame, const rect &name_box,
                         std::string_view name, const rect &remove_box,
                         const adjacent_face &face) {
    const corners radius =
        engine::ui::uniform_corners(engine::ui::theme::control_radius);

    const color name_face = engine::ui::widget_detail::with_state(
        engine::ui::theme::control, engine::ui::theme::control_hover,
        engine::ui::theme::control_press, face.name_hover, face.name_press);

    const color name_line = engine::ui::widget_detail::with_state(
        engine::ui::theme::border, engine::ui::theme::border_hover,
        engine::ui::theme::border_press, face.name_hover, face.name_press);

    frame.draw->fill_rounded(name_box, name_face, radius);
    frame.draw->stroke(name_box, name_line, radius, engine::ui::theme::stroke);

    const rect name_text{
        .x = name_box.x + adjacent_padding + engine::ui::theme::stroke,
        .y = name_box.y,
        .w = name_box.w - (adjacent_padding * 2.0F),
        .h = name_box.h,
    };

    elided_label(frame, name_text, name, engine::ui::theme::body_size,
                 engine::ui::theme::body_text, text_align::Left);

    const color remove_face = engine::ui::widget_detail::with_state(
        remove_idle, remove_hover_face, remove_press_face, face.remove_hover,
        face.remove_press);

    const color line_color = engine::ui::widget_detail::with_state(
        remove_press_face, remove_hover_face, remove_press_face,
        face.remove_hover, face.remove_press);

    frame.draw->fill_rounded(remove_box, remove_face, radius);

    frame.draw->stroke(remove_box, line_color, radius,
                       engine::ui::theme::stroke);

    label(frame, remove_box, tr(engine::i18n::key::commonDelete), 18,
          engine::ui::theme::on_danger, text_align::Center);
}

/** The column widths of one adjacency row; bundled because two adjacent floats
    would pass silently in the wrong order. */
struct adjacent_row_widths {
    float name = 0.0F;
    float remove = 0.0F;
};

adjacent_row_result draw_adjacent_row(frame_state &frame, const rect &row_box,
                                      std::string_view name, std::size_t index,
                                      const adjacent_row_widths &widths) {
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

    adjacent_row_result result;

    result.pressed = frame.mouse_pressed && frame.pressed_id == 0 &&
                     frame.hot(row_box) && !remove_box.contains(frame.mouse);

    widget_state &name_state = frame.state(name_id);
    engine::ui::pressable(frame, name_id, name_box, name_state, true);

    widget_state &remove_state = frame.state(remove_id);

    result.removed =
        engine::ui::pressable(frame, remove_id, remove_box, remove_state, true);

    const bool row_hover = frame.hot(row_box);

    // The name card lights for the whole row band, wider than its own box, so
    // that share eases on a row-level slot; the name widget's own hover only
    // ever tracks the box pressable gave it.
    widget_state &row_state = frame.state(widget_key("adjacent-row", index));

    frame.approach(row_state.hover,
                   engine::ui::glide{
                       .target = row_hover ? 1.0F : 0.0F,
                       .speed = engine::ui::widget_detail::hover_speed,
                   });

    const adjacent_face face{
        .name_hover = row_state.hover,
        .name_press = name_state.press,
        .remove_hover = remove_state.hover,
        .remove_press = remove_state.press,
    };

    draw_adjacent_faces(frame, name_box, name, remove_box, face);

    return result;
}
} // namespace

void close_adjacent_dialog(core::state &game, scene_state &view) {
    core::map_editor_state &editor = game.map_editor;
    editor.adjacent_add_open = false;
    editor.adjacent_add_index = 0;
    view.adjacent_open = false;
    view.adjacent = {};
}

float empty_rows_height(frame_state &frame, float width) {
    text_style style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::secondary);

    style.wrap = true;

    return frame.text->measure_height(tr(engine::i18n::key::sceneNoAdjacent),
                                      style, width);
}

float adjacent_panel_height(frame_state &frame, const data::scene &item,
                            float width) {
    const std::size_t adjacent_count = item.adjacent.size();

    const float rows_height =
        adjacent_count > 0 ? ((static_cast<float>(adjacent_count) - 1.0F) *
                              (adjacent_height + adjacent_gap)) +
                                 adjacent_height
                           : empty_rows_height(frame, width);

    return section_height + std::max(section_after, adjacent_gap) +
           adjacent_height + adjacent_gap + rows_height;
}

/** One box per row slot, or empty when nothing is being dragged. */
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
                                 (adjacent_height + adjacent_gap)),
                .w = area.w,
                .h = adjacent_height,
            };
        });

    return cells;
}

/** Marks the slot the dragged row is hovering over. */
void hover_drag_slot(scene_state &view, const frame_state &frame,
                     const std::vector<rect> &cells) {
    const std::size_t dragged = drag_list_dragged(view.adjacent);

    for (std::size_t index = 0; index < cells.size(); ++index) {
        if (index == dragged) {
            continue;
        }

        const std::size_t slot = drag_list_slot(view.adjacent, index);

        if (cells.at(slot).contains({.x = frame.mouse.x, .y = frame.mouse.y})) {
            drag_list_hover(view.adjacent, slot);
            break;
        }
    }
}

/** Applies a delete or a finished reorder once the interaction settles. */
void commit_adjacent_changes(core::state &game, frame_state &frame,
                             scene_state &view, data::map &map_data,
                             const data::scene &item,
                             std::size_t removed_index) {
    core::map_editor_state &editor = game.map_editor;

    if (removed_index != SIZE_MAX && removed_index < item.adjacent.size()) {
        const auto target =
            static_cast<std::size_t>(item.adjacent.at(removed_index));

        map_data.scene_remove_adjacent(editor.scene_index, target);
        std::ignore = game.data->map_save(map_data);
        view.adjacent = {};

        return;
    }

    const bool released = frame.mouse_released || (view.adjacent.touch_drag &&
                                                   frame.touch.finger_released);

    if (!drag_list_active(view.adjacent) || !released) {
        return;
    }

    const std::size_t from = drag_list_dragged(view.adjacent);
    const std::size_t to = view.adjacent.drop;
    const bool moved = view.adjacent.moved;

    drag_list_end(view.adjacent);

    if (moved && from != to && from < item.adjacent.size() &&
        to < item.adjacent.size()) {
        map_data.scene_move_adjacent(editor.scene_index, from, to);
        std::ignore = game.data->map_save(map_data);
    }
}

void draw_adjacent_panel(core::state &game, frame_state &frame,
                         scene_state &view, data::map &map_data,
                         data::scene &item, const rect &area, float top) {
    core::map_editor_state &editor = game.map_editor;

    section_title(frame, area, top, tr(engine::i18n::key::sceneAdjacent));

    const float add_top =
        top + section_height + std::max(section_after, adjacent_gap);

    const std::string_view add_label = tr(engine::i18n::key::commonAdd);

    const text_style body_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text);

    const float add_width =
        frame.text->measure(add_label, body_style) +
        ((remove_padding + engine::ui::theme::stroke) * 2.0F);

    const rect add_box{
        .x = area.x,
        .y = add_top,
        .w = add_width,
        .h = adjacent_height,
    };

    engine::ui::button_style add_style;
    add_style.disabled = !scene_has_candidates(map_data, editor.scene_index);

    if (engine::ui::button(frame, widget_key("adjacent-add"), add_box,
                           add_label, add_style)) {
        editor.adjacent_add_index = 0;
        editor.adjacent_add_open = true;
        view.adjacent_open = false;
    }

    const std::string_view remove_label = tr(engine::i18n::key::commonDelete);

    const float remove_width =
        frame.text->measure(remove_label, body_style) +
        ((remove_padding + engine::ui::theme::stroke) * 2.0F);

    const float name_width = area.w - remove_width - remove_gap;

    const bool dragging = drag_list_active(view.adjacent);
    const std::size_t dragged = drag_list_dragged(view.adjacent);
    const std::size_t adjacent_count = item.adjacent.size();

    const float rows_top = add_top + adjacent_height + adjacent_gap;

    const auto slot_box = [&](std::size_t slot) {
        return rect{
            .x = area.x,
            .y = rows_top +
                 (static_cast<float>(slot) * (adjacent_height + adjacent_gap)),
            .w = area.w,
            .h = adjacent_height,
        };
    };

    const std::vector<rect> cells =
        drag_slot_boxes(view, area, rows_top, adjacent_count);

    if (!cells.empty()) {
        hover_drag_slot(view, frame, cells);
        drag_list_animate(view.adjacent, frame.dt, cells, adjacent_count);
    }

    std::size_t removed_index = SIZE_MAX;

    for (std::size_t index = 0; index < adjacent_count; ++index) {
        if (dragging && index == dragged) {
            continue;
        }

        const rect row_box =
            dragging ? view.adjacent.slots.at(index) : slot_box(index);

        const adjacent_row_result result = draw_adjacent_row(
            frame, row_box, adjacent_name(map_data, item.adjacent.at(index)),
            index, {.name = name_width, .remove = remove_width});

        if (frame.touch.long_pressed && !drag_list_active(view.adjacent) &&
            frame.hot({
                .x = row_box.x,
                .y = row_box.y,
                .w = name_width,
                .h = row_box.h,
            })) {
            drag_list_begin_touch(view.adjacent, index, row_box);
        } else if (result.pressed && !frame.touch.finger_down) {
            drag_list_begin(view.adjacent, index, frame.mouse, row_box);
        }

        if (result.removed && !drag_list_active(view.adjacent)) {
            removed_index = index;
            break;
        }
    }

    if (adjacent_count == 0) {
        text_style empty_style = engine::ui::make_text_style(
            engine::ui::theme::body_size, engine::ui::theme::secondary);

        empty_style.wrap = true;

        const std::string_view empty_label =
            tr(engine::i18n::key::sceneNoAdjacent);

        const float empty_height =
            frame.text->measure_height(empty_label, empty_style, area.w);

        frame.text->draw(
            *frame.draw, empty_label,
            {.x = area.x, .y = rows_top, .w = area.w, .h = empty_height},
            empty_style);
    }

    if (dragging && dragged < adjacent_count) {
        const rect held_row = drag_list_box(
            view.adjacent, {.x = area.w, .y = adjacent_height}, frame.mouse);

        const rect held_name{
            .x = held_row.x,
            .y = held_row.y,
            .w = name_width,
            .h = held_row.h,
        };

        const rect held_remove{
            .x = held_row.x + name_width + remove_gap,
            .y = held_row.y,
            .w = remove_width,
            .h = held_row.h,
        };

        frame.popups.emplace_back([&frame, held_name, held_remove,
                                   held_label = adjacent_name(
                                       map_data, item.adjacent.at(dragged))] {
            draw_adjacent_faces(frame, held_name, held_label, held_remove, {});
        });
    }

    commit_adjacent_changes(game, frame, view, map_data, item, removed_index);
}

void draw_adjacent_modal(core::state &game, frame_state &frame,
                         scene_state &view) {
    core::map_editor_state &editor = game.map_editor;
    data::map *map_data = editor::current_map(game);
    const float opacity = engine::ui::modal_alpha(view.adjacent_modal.current);

    if (map_data == nullptr || opacity <= 0.0F) {
        return;
    }

    const bool ready = editor.adjacent_add_open && opacity >= 1.0F;

    const engine::ui::modal_scope guard{frame, opacity, !ready};

    const float body = dialog_row_gap + engine::ui::row_height +
                       dialog_footer_gap +
                       engine::ui::theme::modal_footer_height;

    const float height =
        dialog_content_top + body + dialog_padding + engine::ui::theme::stroke;

    const rect box = engine::ui::panel_box(
        frame,
        {.width = dialog_width, .height = height, .margin = dialog_margin});

    const rect content = dialog_panel(
        frame, box, tr(engine::i18n::key::sceneAddAdjacent), opacity);

    const float row_top = content.y + dialog_row_gap;
    const row_boxes row = split_row(content, row_top);

    field_label(frame, row.label, tr(engine::i18n::key::labelScene), opacity,
                field_caption_shift);

    std::vector<std::string> labels;
    labels.emplace_back(tr(engine::i18n::key::pickScene));

    const std::vector<std::size_t> candidates =
        scene_candidate_indices(*map_data, editor.scene_index);

    labels.reserve(labels.size() + candidates.size());

    std::ranges::transform(candidates, std::back_inserter(labels),
                           [map_data](std::size_t index) {
                               return map_data->scenes.at(index).name;
                           });

    const int maximum = static_cast<int>(labels.size()) - 1;

    const int selected =
        std::clamp(static_cast<int>(editor.adjacent_add_index), 0, maximum);

    dropdown_state state{.open = view.adjacent_open, .selected = selected};
    panel_block covered(frame);

    covered.cover(state.open, row.control, labels.size());

    dropdown_field(
        frame, widget_key("dd-adjacent"), row.control, labels, state,
        [&editor](int picked) {
            editor.adjacent_add_index = static_cast<std::size_t>(picked);
        },
        true, opacity);

    view.adjacent_open = state.open;

    const float footer_top =
        row_top + engine::ui::row_height + dialog_footer_gap;

    const dialog_action action =
        dialog_footer(frame,
                      {
                          .x = content.x,
                          .y = footer_top,
                          .w = content.w,
                          .h = engine::ui::theme::modal_footer_height,
                      },
                      {
                          .confirm = tr(engine::i18n::key::commonOk),
                          .cancel = tr(engine::i18n::key::commonCancel),
                      },
                      {
                          .confirm_primary = true,
                          .confirm_enabled = editor.adjacent_add_index > 0,
                          .opacity = opacity,
                      },
                      widget_key("adjacent-dialog-confirm"),
                      widget_key("adjacent-dialog-cancel"));

    if (!ready) {
        return;
    }

    if (action == dialog_action::Confirm ||
        (editor.adjacent_add_index > 0 && enter_pressed(frame))) {
        confirm_adjacent_dialog(game, view);
    } else if (action == dialog_action::Cancel) {
        close_adjacent_dialog(game, view);
    }
}
} // namespace manotete::game::ui
