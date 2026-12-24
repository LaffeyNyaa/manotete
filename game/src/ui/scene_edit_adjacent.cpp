#include "manotete/game/ui/scene_edit_adjacent.h"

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
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/drag_list.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/scene_adjacency.h"
#include "manotete/game/ui/scene_edit_form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
/// Pure measurements of the adjacent list panel and its control boxes.
struct adjacent_panel_layout {
    float add_top = 0.0F;
    float remove_width = 0.0F;
    float name_width = 0.0F;
    float rows_top = 0.0F;
    rect add_box;
};
struct adjacent_face;
struct adjacent_row_result;
struct adjacent_row_widths;

struct scene_edit_adjacent_local {
    static void confirm_adjacent_dialog(core::game &game, scene_state &view);

    static void
    commit_adjacent_changes(core::game &game, frame &frame, scene_state &view,
                            data::map &map_data, const data::scene &item,
                            std::optional<std::size_t> removed_index);

    static void draw_adjacent_faces(frame &frame, const rect &name_box,
                                    std::string_view name,
                                    const rect &remove_box,
                                    const adjacent_face &face);

    static adjacent_row_result
    draw_adjacent_row(frame &frame, const rect &row_box, std::string_view name,
                      std::size_t index, const adjacent_row_widths &widths);

    static float empty_rows_height(frame &frame, float width);

    static void hover_drag_slot(scene_state &view, const frame &frame,
                                const std::vector<rect> &cells);

    static adjacent_panel_layout measure_panel(frame &frame, const rect &area,
                                               float top);

    static void draw_add_controls(frame &frame, core::map_editor_state &editor,
                                  scene_state &view, const data::map &map_data,
                                  const adjacent_panel_layout &layout);

    static std::optional<std::size_t>
    draw_rows(frame &frame, scene_state &view, const data::map &map_data,
              const data::scene &item, const rect &area,
              const adjacent_panel_layout &layout);

    static void draw_empty(frame &frame, const rect &area, float rows_top);

    static void draw_held_row(frame &frame, scene_state &view,
                              const data::map &map_data,
                              const data::scene &item, const rect &area,
                              const adjacent_panel_layout &layout);
};
} // namespace
} // namespace manotete::game::ui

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

/// The margin the dialog keeps from every edge of the window, so a
/// window narrower than the dialog clamps its dropdown instead of pushing the
/// footer buttons off screen.
constexpr float dialog_margin = 12.0F;

/// The delete button idles dark and brightens on hover, the inverse of the
/// ordinary hover ladder, so the steps are named by role to keep the order
/// unmistakable at the call site.
const color remove_idle = engine::ui::theme::danger_press;

const color remove_hover_face = engine::ui::theme::danger;
const color remove_press_face = engine::ui::theme::danger_deep;

/// The eased hover and press shares every face of one adjacency row paints
/// with, so a state change interpolates instead of swapping colors.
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

void scene_edit_adjacent_local::confirm_adjacent_dialog(core::game &game,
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

void scene_edit_adjacent_local::draw_adjacent_faces(frame &frame,
                                                    const rect &name_box,
                                                    std::string_view name,
                                                    const rect &remove_box,
                                                    const adjacent_face &face) {
    const corners radius =
        engine::ui::uniform_corners(engine::ui::theme::control_radius);

    const color name_face = engine::ui::widget_detail::with_state(
        engine::ui::theme::control, engine::ui::theme::control_hover,
        engine::ui::theme::control_press, face.name_hover, face.name_press);

    const color name_line = engine::ui::widget_detail::with_state(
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

    const color remove_face = engine::ui::widget_detail::with_state(
        remove_idle, remove_hover_face, remove_press_face, face.remove_hover,
        face.remove_press);

    const color line_color = engine::ui::widget_detail::with_state(
        remove_press_face, remove_hover_face, remove_press_face,
        face.remove_hover, face.remove_press);

    frame.surfaces().draw().fill_rounded(remove_box, remove_face, radius);

    frame.surfaces().draw().stroke(remove_box, line_color, radius,
                                   engine::ui::theme::stroke);

    screen_helpers::label(frame, remove_box,
                          tr(engine::i18n::key::commonDelete), 18,
                          engine::ui::theme::on_danger, text_align::Center);
}

/// The column widths of one adjacency row; bundled because two adjacent floats
/// would pass silently in the wrong order.
struct adjacent_row_widths {
    float name = 0.0F;
    float remove = 0.0F;
};

adjacent_row_result scene_edit_adjacent_local::draw_adjacent_row(
    frame &frame, const rect &row_box, std::string_view name, std::size_t index,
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

    scene_edit_adjacent_local::draw_adjacent_faces(frame, name_box, name,
                                                   remove_box, face);

    return result;
}
} // namespace

void ui::editor_host::close_adjacent_dialog(scene_state &view) const {
    core::game &game = owner();
    core::map_editor_state &editor = game.map_editor();
    editor.adjacent_add_open = false;
    editor.adjacent_add_index = 0;
    view.adjacent_open = false;
    view.adjacent = {};
}

float scene_edit_adjacent_local::empty_rows_height(frame &frame, float width) {
    text_style style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::secondary);

    style.wrap = true;

    return frame.surfaces().text().measure_height(
        tr(engine::i18n::key::sceneNoAdjacent), style, width);
}

float scene_edit_adjacent_helpers::adjacent_panel_height(
    frame &frame, const data::scene &item, float width) {
    const std::size_t adjacent_count = item.adjacent.size();

    const float rows_height =
        adjacent_count > 0
            ? ((static_cast<float>(adjacent_count) - 1.0F) *
               (adjacent_height + adjacent_gap)) +
                  adjacent_height
            : scene_edit_adjacent_local::empty_rows_height(frame, width);

    return section_height + std::max(section_after, adjacent_gap) +
           adjacent_height + adjacent_gap + rows_height;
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
                                 (adjacent_height + adjacent_gap)),
                .w = area.w,
                .h = adjacent_height,
            };
        });

    return cells;
}

/// Marks the slot the dragged row is hovering over.
/// @param view View state read and updated for this frame.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param cells Read-only std::vector<rect> borrowed for the call.
/// @throws std::bad_alloc when allocating state or buffers.
void scene_edit_adjacent_local::hover_drag_slot(
    scene_state &view, const frame &frame, const std::vector<rect> &cells) {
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
void scene_edit_adjacent_local::commit_adjacent_changes(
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

adjacent_panel_layout scene_edit_adjacent_local::measure_panel(frame &frame,
                                                               const rect &area,
                                                               float top) {
    adjacent_panel_layout layout;

    layout.add_top =
        top + section_height + std::max(section_after, adjacent_gap);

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
        .h = adjacent_height,
    };

    layout.remove_width = frame.surfaces().text().measure(
                              tr(engine::i18n::key::commonDelete), body_style) +
                          ((remove_padding + engine::ui::theme::stroke) * 2.0F);

    layout.name_width = area.w - layout.remove_width - remove_gap;
    layout.rows_top = layout.add_top + adjacent_height + adjacent_gap;
    return layout;
}

void scene_edit_adjacent_local::draw_add_controls(
    frame &frame, core::map_editor_state &editor, scene_state &view,
    const data::map &map_data, const adjacent_panel_layout &layout) {
    engine::ui::button_style add_style;
    add_style.disabled = !scene_has_candidates(map_data, editor.scene_index);

    if (frame.buttons().button(widget_key("adjacent-add"), layout.add_box,
                               tr(engine::i18n::key::commonAdd), add_style)) {
        editor.adjacent_add_index = 0;
        editor.adjacent_add_open = true;
        view.adjacent_open = false;
    }
}

std::optional<std::size_t>
scene_edit_adjacent_local::draw_rows(frame &frame, scene_state &view,
                                     const data::map &map_data,
                                     const data::scene &item, const rect &area,
                                     const adjacent_panel_layout &layout) {
    std::optional<std::size_t> removed_index;
    const bool dragging = drag_list_active(view.adjacent);
    const std::size_t dragged = drag_list_dragged(view.adjacent);
    const std::size_t adjacent_count = item.adjacent.size();

    const auto slot_box = [&](std::size_t slot) {
        return rect{
            .x = area.x,
            .y = layout.rows_top +
                 (static_cast<float>(slot) * (adjacent_height + adjacent_gap)),
            .w = area.w,
            .h = adjacent_height,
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

        const adjacent_row_result result = draw_adjacent_row(
            frame, row_box, adjacent_name(map_data, item.adjacent.at(index)),
            index, {.name = layout.name_width, .remove = layout.remove_width});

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

void scene_edit_adjacent_local::draw_empty(frame &frame, const rect &area,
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

void scene_edit_adjacent_local::draw_held_row(
    frame &frame, scene_state &view, const data::map &map_data,
    const data::scene &item, const rect &area,
    const adjacent_panel_layout &layout) {
    const std::size_t dragged = drag_list_dragged(view.adjacent);

    const rect held_row =
        drag_list_box(view.adjacent, {.x = area.w, .y = adjacent_height},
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
            scene_edit_adjacent_local::draw_adjacent_faces(
                frame, held_name, held_label, held_remove, {});
        });
}

void ui::editor_host::draw_adjacent_panel(frame &frame, scene_state &view,
                                          data::map &map_data,
                                          data::scene &item, const rect &area,
                                          float top) const {
    core::game &game = owner();
    core::map_editor_state &editor = game.map_editor();

    form_helpers::section_title(frame, area, top,
                                tr(engine::i18n::key::sceneAdjacent));

    const adjacent_panel_layout layout =
        scene_edit_adjacent_local::measure_panel(frame, area, top);

    scene_edit_adjacent_local::draw_add_controls(frame, editor, view, map_data,
                                                 layout);

    const std::optional<std::size_t> removed_index =
        scene_edit_adjacent_local::draw_rows(frame, view, map_data, item, area,
                                             layout);

    if (item.adjacent.empty()) {
        scene_edit_adjacent_local::draw_empty(frame, area, layout.rows_top);
    }

    if (drag_list_active(view.adjacent) &&
        drag_list_dragged(view.adjacent) < item.adjacent.size()) {
        scene_edit_adjacent_local::draw_held_row(frame, view, map_data, item,
                                                 area, layout);
    }

    scene_edit_adjacent_local::commit_adjacent_changes(
        game, frame, view, map_data, item, removed_index);
}

void ui::editor_host::draw_adjacent_modal(frame &frame,
                                          scene_state &view) const {
    core::game &game = owner();
    core::map_editor_state &editor = game.map_editor();
    data::map *map_data = game.current_map();
    const float opacity = engine::ui::modal_alpha(view.adjacent_modal.current);

    if (map_data == nullptr || opacity <= 0.0F) {
        return;
    }

    const bool ready = editor.adjacent_add_open && opacity >= 1.0F;

    const float body = dialog_row_gap + engine::ui::row_height +
                       dialog_footer_gap +
                       engine::ui::theme::modal_footer_height;

    const float height =
        dialog_content_top + body + dialog_padding + engine::ui::theme::stroke;

    const dialog_window shell{
        frame,
        {.width = dialog_width, .height = height, .margin = dialog_margin},
        tr(engine::i18n::key::sceneAddAdjacent),
        opacity,
        ready};

    const rect content = shell.content();

    const float row_top = content.y + dialog_row_gap;
    const row_boxes row = split_row(content, row_top);

    screen_helpers::field_label(frame, row.label,
                                tr(engine::i18n::key::labelScene), opacity,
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

    const std::size_t selected =
        std::min(editor.adjacent_add_index, labels.size() - 1);

    dropdown_state state{.open = view.adjacent_open, .selected = selected};
    panel_block covered(frame);

    covered.cover(state.open, row.control, labels.size());

    form_helpers::dropdown_field(
        frame, widget_key("dd-adjacent"), row.control, labels, state,
        [&editor](int picked) {
            editor.adjacent_add_index = static_cast<std::size_t>(picked);
        },
        true, opacity);

    view.adjacent_open = state.open;

    const float footer_top =
        row_top + engine::ui::row_height + dialog_footer_gap;

    const dialog_action action = form_helpers::dialog_footer(
        frame,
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
        scene_edit_adjacent_local::confirm_adjacent_dialog(game, view);
    } else if (action == dialog_action::Cancel) {
        game.editors_ui().close_adjacent_dialog(view);
    }
}
} // namespace manotete::game::ui
