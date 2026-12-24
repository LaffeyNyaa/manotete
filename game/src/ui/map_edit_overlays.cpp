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
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/map_edit_actions.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
struct map_edit_overlays_local {

    static void add_scene_from_menu(core::game &game, data::map &target,
                                    core::map_editor_state &editor);

    static void open_scene_delete(core::game &game,
                                  core::map_editor_state &editor);

    static bool menu_item(frame &frame, widget_id id, const rect &area,
                          std::string_view text, float opacity);
};
} // namespace
} // namespace manotete::game::ui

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

/// @param frame Current UI frame whose surface draws the widgets.
/// @param id Widget identifier carrying pressed state across frames.
/// @param area Screen rectangle in logical pixels.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @return True when the operation succeeded; false on refusal or failure.
bool map_edit_overlays_local::menu_item(frame &frame, widget_id id,
                                        const rect &area, std::string_view text,
                                        float opacity) {
    engine::ui::button_style style;
    style.alpha = opacity;
    return frame.buttons().button(id, area, text, style);
}

/// Appends a scene at the spot the menu was opened on, adopting it as the
/// spawn while the map still has none.
/// @param game Game services supplying state, settings and engine handles.
/// @param target Destination selected by the current layout or request.
/// @param editor Editor state owning the current selection.
/// @throws std::bad_alloc when allocating state or buffers.
void map_edit_overlays_local::add_scene_from_menu(
    core::game &game, data::map &target, core::map_editor_state &editor) {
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
        std::ignore = game.data()->map_save(target);

        if (!target.spawn_scene.has_value()) {
            target.spawn_scene = index;
            std::ignore = game.data()->map_save(target);
        }
    }

    editor.context_menu_open = false;
}

/// Hands the scene deletion over to the shared confirmation dialog.
/// @param game Game services supplying state, settings and engine handles.
/// @param editor Editor state owning the current selection.
void map_edit_overlays_local::open_scene_delete(
    core::game &game, core::map_editor_state &editor) {
    if (!editor.context_scene_index) {
        return;
    }

    game.delete_confirm_open() = true;
    game.delete_type() = core::delete_kind::Scene;

    game.delete_index() = static_cast<std::size_t>(*editor.context_scene_index);

    editor.context_menu_open = false;
}
} // namespace

void map_edit_actions_helpers::draw_floor_dropdown(
    frame &frame, core::map_editor_state &editor, map_state &view,
    const map_layout &layout, bool assets_ready,
    const std::vector<float> &floors) {
    if (!assets_ready) {
        view.floor_open = false;
        return;
    }

    const rect box = floor_overlay_box(layout.canvas_inner);

    const widget_id id = widget_key("dd-floor");
    widget_state &state = frame.state(id);

    if (frame.buttons().pressable(id, box, state, true)) {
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

    frame.surfaces().draw().fill_rounded(
        box, face,
        engine::ui::uniform_corners(engine::ui::theme::control_radius));

    frame.surfaces().draw().stroke(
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

        screen_helpers::label(frame, box, shown, engine::ui::theme::body_size,
                              engine::ui::theme::body_text, text_align::Center);
    }

    frame.surfaces().text().draw(
        frame.surfaces().draw(), glyph_down,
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
        form_helpers::dropdown_animated(frame, id, box, options, floor_choice);

    view.floor_open = floor_choice.open;

    if (picked.has_value() && *picked < floors.size()) {
        editor.floor_y = floors.at(*picked);
    }
}

void map_edit_actions_helpers::draw_coordinates(
    frame &frame, const map_layout &layout,
    const core::map_editor_state &editor, float unit, bool assets_ready) {
    if (!assets_ready) {
        return;
    }

    const std::string text{
        engine::i18n::format(
            engine::i18n::key::mapCoordinates,
            data::fixed_text({
                .value =
                    static_cast<double>((frame.pointer().mouse().x -
                                         layout.canvas_inner.x - editor.pan_x) /
                                        unit),
                .digits = 2,
            }),
            data::fixed_text({
                .value = static_cast<double>(-(frame.pointer().mouse().y -
                                               layout.canvas_inner.y -
                                               editor.pan_y - editor::map_top) /
                                             unit),
                .digits = 2,
            })),
    };

    const rect readout = coordinates_overlay_box(layout.canvas_inner);

    frame.surfaces().text().draw(
        frame.surfaces().draw(), text, readout,
        engine::ui::make_text_style(engine::ui::theme::small_size,
                                    engine::ui::theme::secondary,
                                    text_align::Right, coordinates_height));
}

void ui::editor_host::draw_context_menu(frame &frame,
                                        core::map_editor_state &editor,
                                        map_state &view, data::map &map_data,
                                        const map_layout &layout) const {
    core::game &game = owner();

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

    if (editor.context_menu_open && frame.pointer().buttons().pressed &&
        !box.contains(frame.pointer().mouse())) {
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

    frame.deferred().queue_popup([&frame, &game, &editor, target, box, new_item,
                                  delete_item, has_delete, open, opacity] {
        std::optional<input_block> menu_guard;

        if (!open) {
            menu_guard.emplace(frame);
        }

        frame.surfaces().draw().fill_rounded(
            box, engine::ui::theme::dialog.scaled_alpha(opacity),
            engine::ui::uniform_corners(engine::ui::theme::control_radius));

        frame.surfaces().draw().stroke(
            box, engine::ui::theme::border_strong.scaled_alpha(opacity),
            engine::ui::uniform_corners(engine::ui::theme::control_radius),
            engine::ui::theme::stroke);

        if (map_edit_overlays_local::menu_item(
                frame, widget_key("menu-new-scene"), new_item,
                tr(engine::i18n::key::mapNewScene), opacity)) {
            map_edit_overlays_local::add_scene_from_menu(game, *target, editor);
        }

        if (has_delete &&
            map_edit_overlays_local::menu_item(
                frame, widget_key("menu-delete-scene"), delete_item,
                tr(engine::i18n::key::mapDeleteScene), opacity)) {
            map_edit_overlays_local::open_scene_delete(game, editor);
        }
    });
}

void ui::editor_host::draw_modals(frame &frame, map_state &view) const {
    core::game &game = owner();

    if (view.music_modal.visible()) {
        game.editors_ui().draw_map_music_modal(frame, view);
    }

    if (game.delete_confirm_open() || view.delete_modal.visible()) {
        const card_dialog_action action = cards_helpers::draw_delete_modal(
            frame, view.delete_modal.current, game.delete_confirm_open(),
            game.screens_ui().delete_confirm_text());

        if (game.delete_confirm_open()) {
            if (action == card_dialog_action::Confirm) {
                game.execute_delete();
                game.delete_confirm_open() = false;
            } else if (action == card_dialog_action::Cancel) {
                game.delete_confirm_open() = false;
            }
        }
    }

    const bool message_open =
        game.packages().active_modal() == core::package_modal::Message;

    if (message_open) {
        view.package_message_text = game.packages().message();
    }

    if (message_open || view.package_message_modal.visible()) {
        const card_dialog_action action = cards_helpers::draw_message_modal(
            frame, view.package_message_modal.current, message_open,
            tr(engine::i18n::key::dialogExportTitle),
            view.package_message_text);

        if (message_open && form_helpers::dialog_confirmed(
                                frame, action == card_dialog_action::Confirm)) {
            game.close_package_modal();
        }
    }

    if (dialog_released(view.package_message_modal)) {
        view.package_message_text.clear();
    }
}
} // namespace manotete::game::ui
