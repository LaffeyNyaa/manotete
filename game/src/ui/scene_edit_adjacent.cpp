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
#include "manotete/game/ui/scene_adjacent_panel.h"
#include "manotete/game/ui/scene_edit_form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
using engine::i18n::tr;
using engine::ui::color;
using engine::ui::text_style;
using engine::ui::widget_key;

void ui::editor_host::close_adjacent_dialog(scene_state &view) const {
    core::game &game = owner();
    core::map_editor_state &editor = game.map_editor();
    editor.adjacent_add_open = false;
    editor.adjacent_add_index = 0;
    view.adjacent_open = false;
    view.adjacent = {};
}

float scene_edit_adjacent_helpers::adjacent_panel_height(
    frame &frame, const data::scene &item, float width) {
    const std::size_t adjacent_count = item.adjacent.size();

    const float rows_height =
        adjacent_count > 0
            ? ((static_cast<float>(adjacent_count) - 1.0F) *
               (scene_adjacent_panel::adjacent_height +
                scene_adjacent_panel::adjacent_gap)) +
                  scene_adjacent_panel::adjacent_height
            : scene_adjacent_panel::empty_rows_height(frame, width);

    return section_height +
           std::max(section_after, scene_adjacent_panel::adjacent_gap) +
           scene_adjacent_panel::adjacent_height +
           scene_adjacent_panel::adjacent_gap + rows_height;
}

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

void ui::editor_host::draw_adjacent_panel(frame &frame, scene_state &view,
                                          data::map &map_data,
                                          data::scene &item, const rect &area,
                                          float top) const {
    core::game &game = owner();
    core::map_editor_state &editor = game.map_editor();

    form_helpers::section_title(frame, area, top,
                                tr(engine::i18n::key::sceneAdjacent));

    const scene_adjacent_panel::adjacent_panel_layout layout =
        scene_adjacent_panel::measure_panel(frame, area, top);

    scene_adjacent_panel::draw_add_controls(frame, editor, view, map_data,
                                            layout);

    const std::optional<std::size_t> removed_index =
        scene_adjacent_panel::draw_rows(frame, view, map_data, item, area,
                                        layout);

    if (item.adjacent.empty()) {
        scene_adjacent_panel::draw_empty(frame, area, layout.rows_top);
    }

    if (drag_list_active(view.adjacent) &&
        drag_list_dragged(view.adjacent) < item.adjacent.size()) {
        scene_adjacent_panel::draw_held_row(frame, view, map_data, item, area,
                                            layout);
    }

    scene_adjacent_panel::commit_adjacent_changes(game, frame, view, map_data,
                                                  item, removed_index);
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

    const float body = scene_adjacent_panel::dialog_row_gap +
                       engine::ui::row_height +
                       scene_adjacent_panel::dialog_footer_gap +
                       engine::ui::theme::modal_footer_height;

    const float height =
        dialog_content_top + body + dialog_padding + engine::ui::theme::stroke;

    const dialog_window shell{frame,
                              {
                                  .width = scene_adjacent_panel::dialog_width,
                                  .height = height,
                                  .margin = scene_adjacent_panel::dialog_margin,
                              },
                              tr(engine::i18n::key::sceneAddAdjacent),
                              opacity,
                              ready};

    const rect content = shell.content();

    const float row_top = content.y + scene_adjacent_panel::dialog_row_gap;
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

    const float footer_top = row_top + engine::ui::row_height +
                             scene_adjacent_panel::dialog_footer_gap;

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
        scene_adjacent_panel::confirm_adjacent_dialog(game, view);
    } else if (action == dialog_action::Cancel) {
        game.editors_ui().close_adjacent_dialog(view);
    }
}
} // namespace manotete::game::ui
