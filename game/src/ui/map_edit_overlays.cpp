#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/map_edit_actions.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::i18n::tr;
using engine::ui::color;
using engine::ui::corners;
using engine::ui::rect;
using engine::ui::rgb;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float floor_arrow_top = 9.0F;
constexpr float floor_arrow_right = 14.0F;
constexpr float floor_arrow_size = 18.0F;

constexpr float menu_width = 192.0F;
constexpr float menu_padding = 6.0F;
constexpr float menu_item_height = 38.0F;
constexpr float menu_item_gap = 6.0F;
constexpr float menu_border = 1.0F;
constexpr float menu_body = (menu_padding * 2.0F) + (menu_border * 2.0F);

const color floor_face = rgb(0x0B0B10);
const color floor_face_press = rgb(0x0D0D12);

constexpr std::string_view glyph_down = "\xE2\x96\xBC";

/// Draws one context menu row and returns whether it was activated.
bool menu_item(frame_state &frame, widget_id id, const rect &area,
               std::string_view text, float opacity) {
    widget_state &state = frame.state(id);

    const bool activated = engine::ui::pressable(frame, id, area, state, true);

    const color face =
        engine::ui::widget_detail::with_state(
            engine::ui::theme::control, engine::ui::theme::control_hover,
            engine::ui::theme::control_press, state.hover, state.press)
            .scaled_alpha(opacity);

    const color line =
        engine::ui::widget_detail::with_state(
            engine::ui::theme::border, engine::ui::theme::border_hover,
            engine::ui::theme::border_press, state.hover, state.press)
            .scaled_alpha(opacity);

    const color tint = engine::ui::theme::body_text.scaled_alpha(opacity);

    frame.draw->fill_rounded(
        area, face,
        engine::ui::uniform_corners(engine::ui::theme::control_radius));

    frame.draw->stroke(
        area, line,
        engine::ui::uniform_corners(engine::ui::theme::control_radius),
        engine::ui::theme::stroke);

    frame.text->draw(*frame.draw, text, area,
                     engine::ui::make_text_style(engine::ui::theme::body_size,
                                                 tint, text_align::Center,
                                                 area.h));

    return activated;
}

/// Appends a scene at the spot the menu was opened on, adopting it as the
/// spawn while the map still has none.
void add_scene_from_menu(core::state &game, data::map &target,
                         core::map_editor_state &editor) {
    const int index =
        target.scene_add(std::string{tr(engine::i18n::key::sceneNew)},
                         {
                             .position =
                                 {
                                     editor.context_world_x,
                                     editor.floor_y.value_or(0.0F),
                                     editor.context_world_z,
                                 },
                             .yaw = 0.0F,
                         });

    if (index >= 0) {
        std::ignore = game.data->map_save(target);

        if (!target.spawn_scene.has_value()) {
            target.spawn_scene = index;
            std::ignore = game.data->map_save(target);
        }
    }

    editor.context_menu_open = false;
}

/// Hands the scene deletion over to the shared confirmation dialog.
void open_scene_delete(core::state &game, core::map_editor_state &editor) {
    if (!editor.context_scene_index) {
        return;
    }

    game.delete_confirm_open = true;
    game.delete_type = core::delete_kind::Scene;

    game.delete_index = static_cast<std::size_t>(*editor.context_scene_index);

    editor.context_menu_open = false;
}
} // namespace

void draw_floor_dropdown(frame_state &frame, core::map_editor_state &editor,
                         map_state &view, const map_layout &layout,
                         bool assets_ready, const std::vector<float> &floors) {
    if (!assets_ready) {
        view.floor_open = false;
        return;
    }

    const rect box = floor_overlay_box(layout.canvas_inner);

    const widget_id id = widget_key("dd-floor");
    widget_state &state = frame.state(id);

    if (engine::ui::pressable(frame, id, box, state, true)) {
        view.floor_open = !view.floor_open;
    }

    // The pressed stroke joins the toolkit's border_press step: the old copy
    // kept the hover line under a press, which left the trigger with no press
    // rung at all once both shares reached their ends.
    const color face = engine::ui::widget_detail::with_state(
        floor_face, engine::ui::theme::control_hover, floor_face_press,
        state.hover, state.press);

    const color line = engine::ui::widget_detail::with_state(
        engine::ui::theme::border_strong, engine::ui::theme::border_hover,
        engine::ui::theme::border_press, state.hover, state.press);

    frame.draw->fill_rounded(
        box, face,
        engine::ui::uniform_corners(engine::ui::theme::control_radius));

    frame.draw->stroke(
        box, line,
        engine::ui::uniform_corners(engine::ui::theme::control_radius),
        engine::ui::theme::stroke);

    int selected = 0;

    for (std::size_t index = 0; index < floors.size(); ++index) {
        if (editor.floor_y &&
            std::fabs(floors.at(index) - *editor.floor_y) < 0.01F) {
            selected = static_cast<int>(index);
        }
    }

    if (!floors.empty()) {
        const std::string shown =
            data::floor_label(floors.at(static_cast<std::size_t>(selected)));

        label(frame, box, shown, engine::ui::theme::body_size,
              engine::ui::theme::body_text, text_align::Center);
    }

    frame.text->draw(
        *frame.draw, glyph_down,
        {
            .x = box.right() - floor_arrow_right - floor_arrow_size,
            .y = box.y + floor_arrow_top,
            .w = floor_arrow_size,
            .h = floor_arrow_size,
        },
        engine::ui::make_text_style(engine::ui::theme::body_size,
                                    engine::ui::theme::secondary,
                                    text_align::Center, floor_arrow_size));

    if (floors.empty()) {
        view.floor_open = false;
        return;
    }

    if (!view.floor_open && state.reveal <= 0.0F) {
        return;
    }

    std::vector<std::string> options;
    options.reserve(floors.size());

    std::ranges::transform(
        floors, std::back_inserter(options),
        [](float value) { return data::floor_label(value); });

    dropdown_state floor_choice{
        .open = view.floor_open,
        .selected = static_cast<std::size_t>(selected),
    };

    const auto picked =
        dropdown_animated(frame, id, box, options, floor_choice);

    view.floor_open = floor_choice.open;

    if (picked.has_value() && *picked < floors.size()) {
        editor.floor_y = floors.at(*picked);
    }
}

void draw_coordinates(frame_state &frame, const map_layout &layout,
                      const core::map_editor_state &editor, float unit,
                      bool assets_ready) {
    if (!assets_ready) {
        return;
    }

    const std::string text{
        engine::i18n::format(
            engine::i18n::key::mapCoordinates,
            data::fixed_text({
                .value = static_cast<double>(
                    (frame.mouse.x - layout.canvas_inner.x - editor.pan_x) /
                    unit),
                .digits = 2,
            }),
            data::fixed_text({
                .value = static_cast<double>(-(frame.mouse.y -
                                               layout.canvas_inner.y -
                                               editor.pan_y - editor::map_top) /
                                             unit),
                .digits = 2,
            })),
    };

    const rect readout = coordinates_overlay_box(layout.canvas_inner);

    frame.text->draw(*frame.draw, text, readout,
                     engine::ui::make_text_style(engine::ui::theme::small_size,
                                                 engine::ui::theme::secondary,
                                                 text_align::Right,
                                                 coordinates_height));
}

void draw_context_menu(core::state &game, frame_state &frame,
                       core::map_editor_state &editor, map_state &view,
                       data::map &map_data, const map_layout &layout) {
    if (!editor.context_menu_open && !view.context_menu.visible()) {
        return;
    }

    const bool has_delete = editor.context_scene_index.has_value();

    const float menu_height =
        menu_body + menu_item_height +
        (has_delete ? menu_item_gap + menu_item_height : 0.0F);

    const float menu_left =
        std::clamp(editor.context_menu_x, 0.0F,
                   std::max(layout.canvas_inner.w - menu_width, 0.0F));

    const float menu_top =
        std::clamp(editor.context_menu_y, 0.0F,
                   std::max(layout.canvas_inner.h - menu_height, 0.0F));

    const rect box{
        .x = layout.canvas_inner.x + menu_left,
        .y = layout.canvas_inner.y + menu_top,
        .w = menu_width,
        .h = menu_height,
    };

    if (editor.context_menu_open && frame.mouse_pressed &&
        !box.contains(frame.mouse)) {
        editor.context_menu_open = false;
    }

    if (!editor.context_menu_open && !view.context_menu.visible()) {
        return;
    }

    const bool open = editor.context_menu_open;
    const float opacity = view.context_menu.current;

    const rect new_item{
        .x = box.x + menu_padding + menu_border,
        .y = box.y + menu_padding + menu_border,
        .w = menu_width - ((menu_padding + menu_border) * 2.0F),
        .h = menu_item_height,
    };

    const rect delete_item{
        .x = new_item.x,
        .y = new_item.y + menu_item_height + menu_item_gap,
        .w = new_item.w,
        .h = menu_item_height,
    };

    data::map *target = &map_data;

    frame.popups.emplace_back([&frame, &game, &editor, target, box, new_item,
                               delete_item, has_delete, open, opacity] {
        std::optional<input_block> menu_guard;

        if (!open) {
            menu_guard.emplace(frame);
        }

        frame.draw->fill_rounded(
            box, engine::ui::theme::dialog.scaled_alpha(opacity),
            engine::ui::uniform_corners(engine::ui::theme::control_radius));

        frame.draw->stroke(
            box, engine::ui::theme::border_strong.scaled_alpha(opacity),
            engine::ui::uniform_corners(engine::ui::theme::control_radius),
            engine::ui::theme::stroke);

        if (menu_item(frame, widget_key("menu-new-scene"), new_item,
                      tr(engine::i18n::key::mapNewScene), opacity)) {
            add_scene_from_menu(game, *target, editor);
        }

        if (has_delete &&
            menu_item(frame, widget_key("menu-delete-scene"), delete_item,
                      tr(engine::i18n::key::mapDeleteScene), opacity)) {
            open_scene_delete(game, editor);
        }
    });
}

void draw_modals(core::state &game, frame_state &frame, map_state &view) {
    if (view.music_modal.visible()) {
        draw_map_music_modal(game, frame, view);
    }

    if (game.delete_confirm_open || view.delete_modal.visible()) {
        const card_dialog_action action = draw_delete_modal(
            frame, view.delete_modal.current, game.delete_confirm_open,
            delete_confirm_text(game));

        if (game.delete_confirm_open) {
            if (action == card_dialog_action::Confirm) {
                editor::execute_delete(game);
                game.delete_confirm_open = false;
            } else if (action == card_dialog_action::Cancel) {
                game.delete_confirm_open = false;
            }
        }
    }

    const bool message_open =
        game.package_modal_active == core::package_modal::Message;

    if (message_open) {
        view.package_message_text = game.package_message;
    }

    if (message_open || view.package_message_modal.visible()) {
        const card_dialog_action action = draw_message_modal(
            frame, view.package_message_modal.current, message_open,
            tr(engine::i18n::key::dialogExportTitle),
            view.package_message_text);

        if (message_open &&
            dialog_confirmed(frame, action == card_dialog_action::Confirm)) {
            core::close_package_modal(game);
        }
    }

    if (dialog_released(view.package_message_modal)) {
        view.package_message_text.clear();
    }
}
} // namespace manotete::game::ui
