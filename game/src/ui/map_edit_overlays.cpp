#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/editor/editor.h"
#include "mano/game/ui/cards.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/state.h"

#include "map_edit_shared.h"

namespace mano::game::ui {

void draw_map_music_modal(core::state &game, frame_state &frame,
                          map_state &view);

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

constexpr float floor_arrow_top = 9.0f;
constexpr float floor_arrow_right = 14.0f;
constexpr float floor_arrow_size = 18.0f;

constexpr float menu_width = 192.0f;
constexpr float menu_padding = 6.0f;
constexpr float menu_item_height = 38.0f;
constexpr float menu_item_gap = 6.0f;
constexpr float menu_border = 1.0f;
constexpr float menu_body = menu_padding * 2.0f + menu_border * 2.0f;

constexpr color floor_face = rgb(0x0B0B10);
constexpr color floor_face_press = rgb(0x0D0D12);

constexpr std::string_view glyph_down = "\xE2\x96\xBC";

} // namespace

void draw_floor_dropdown(frame_state &frame, core::map_editor_state &editor,
                         map_state &view, data::map &map_data,
                         const map_layout &layout, bool assets_ready) {
    if (!assets_ready) {
        view.floor_open = false;
        return;
    }

    const std::vector<float> floors = map_data.floors();
    std::vector<std::string> options;
    options.reserve(floors.size());

    for (const float value : floors) {
        options.push_back(data::floor_label(value));
    }

    int selected = 0;

    for (std::size_t index = 0; index < floors.size(); ++index) {
        if (editor.has_floor &&
            std::fabs(floors[index] - editor.floor_y) < 0.01f) {
            selected = static_cast<int>(index);
        }
    }

    const rect box{layout.canvas_inner.x + floor_left,
                   layout.canvas_inner.y + floor_top, floor_width,
                   engine::ui::row_height};

    const widget_id id = widget_key("dd-floor");
    widget_state &state = frame.state(id);

    if (engine::ui::pressable(frame, id, box, state, true)) {
        view.floor_open = !view.floor_open;
    }

    color face = floor_face;
    color line = engine::ui::theme::border_strong;

    if (state.hover) {
        face = engine::ui::theme::control_hover;
        line = engine::ui::theme::border_hover;
    }

    if (state.press) {
        face = floor_face_press;
    }

    frame.draw->fill_rounded(box, face,
                             corners{engine::ui::theme::control_radius});

    frame.draw->stroke(box, line, corners{engine::ui::theme::control_radius},
                       engine::ui::theme::stroke);

    if (!options.empty()) {
        label(frame, box, options[static_cast<std::size_t>(selected)],
              engine::ui::theme::body_size, engine::ui::theme::body_text,
              text_align::Center);
    }

    text_style arrow = styled(engine::ui::theme::body_size,
                              engine::ui::theme::secondary, text_align::Center);

    arrow.line_height = floor_arrow_size;

    frame.text->draw(*frame.draw, glyph_down,

                     {box.right() - floor_arrow_right - floor_arrow_size,
                      box.y + floor_arrow_top, floor_arrow_size,
                      floor_arrow_size},

                     arrow);

    if (options.empty()) {
        return;
    }

    const int picked = dropdown_animated(frame, widget_key("dd-floor"), box,
                                         options, selected, view.floor_open);

    if (picked >= 0) {
        const std::vector<float> list = map_data.floors();

        if (static_cast<std::size_t>(picked) < list.size()) {
            editor.floor_y = list[static_cast<std::size_t>(picked)];
            editor.has_floor = true;
        }
    }
}

void draw_coordinates(frame_state &frame, const map_layout &layout,
                      const core::map_editor_state &editor, float unit,
                      bool assets_ready) {
    if (!assets_ready) {
        return;
    }

    char text[96];

    std::snprintf(
        text, sizeof(text), tr(engine::i18n::key::mapCoordinates).data(),
        static_cast<double>(
            (frame.mouse.x - layout.canvas_inner.x - editor.pan_x) / unit),
        static_cast<double>(-(frame.mouse.y - layout.canvas_inner.y -
                              editor.pan_y - editor::map_top) /
                            unit));

    text_style style = styled(engine::ui::theme::small_size,
                              engine::ui::theme::secondary, text_align::Right);

    style.line_height = coordinates_height;

    frame.text->draw(
        *frame.draw, text,

        {layout.canvas_inner.right() - coordinates_right - coordinates_width,
         layout.canvas_inner.y + coordinates_top, coordinates_width,
         coordinates_height},

        style);
}

void draw_context_menu(core::state &game, frame_state &frame,
                       core::map_editor_state &editor, map_state &view,
                       data::map &map_data, const map_layout &layout) {
    if (!editor.context_menu_open && view.context_menu.current <= 0.0f) {
        return;
    }

    const bool has_delete = editor.context_scene_index >= 0;

    const float menu_height =
        menu_body + menu_item_height +
        (has_delete ? menu_item_gap + menu_item_height : 0.0f);

    const float menu_left =
        std::clamp(editor.context_menu_x, 0.0f,
                   std::max(layout.canvas.w - menu_width, 0.0f));

    const float menu_top =
        std::clamp(editor.context_menu_y, 0.0f,
                   std::max(layout.canvas.h - menu_height, 0.0f));

    const rect box{layout.canvas_inner.x + menu_left,
                   layout.canvas_inner.y + menu_top, menu_width, menu_height};

    if (editor.context_menu_open && frame.mouse_pressed &&
        !box.contains(frame.mouse)) {
        editor.context_menu_open = false;
    }

    if (!editor.context_menu_open && view.context_menu.current <= 0.0f) {
        return;
    }

    const bool open = editor.context_menu_open;
    const float opacity = view.context_menu.current;

    const rect new_item{
        box.x + menu_padding + menu_border, box.y + menu_padding + menu_border,
        menu_width - (menu_padding + menu_border) * 2.0f, menu_item_height};

    const rect delete_item{new_item.x,
                           new_item.y + menu_item_height + menu_item_gap,
                           new_item.w, menu_item_height};

    data::map *target = &map_data;

    frame.popups.push_back([&frame, &game, &editor, target, box, new_item,
                            delete_item, has_delete, open, opacity] {
        std::optional<input_block> menu_guard;

        if (!open) {
            menu_guard.emplace(frame);
        }

        frame.draw->fill_rounded(box,
                                 fade_color(engine::ui::theme::dialog, opacity),
                                 corners{engine::ui::theme::control_radius});

        frame.draw->stroke(
            box, fade_color(engine::ui::theme::border_strong, opacity),
            corners{engine::ui::theme::control_radius},

            engine::ui::theme::stroke);

        const auto item = [&frame, opacity](widget_id id, const rect &area,
                                            std::string_view text) {
            widget_state &state = frame.state(id);

            const bool activated =
                engine::ui::pressable(frame, id, area, state, true);

            color face = fade_color(engine::ui::theme::control, opacity);
            color line = fade_color(engine::ui::theme::border, opacity);
            color tint = fade_color(engine::ui::theme::body_text, opacity);

            if (state.hover) {
                face = fade_color(engine::ui::theme::control_hover, opacity);
                line = fade_color(engine::ui::theme::border_hover, opacity);
            }

            if (state.press) {
                face = fade_color(engine::ui::theme::control_press, opacity);
                line = fade_color(engine::ui::theme::border_press, opacity);
            }

            frame.draw->fill_rounded(
                area, face, corners{engine::ui::theme::control_radius});

            frame.draw->stroke(area, line,
                               corners{engine::ui::theme::control_radius},

                               engine::ui::theme::stroke);

            text_style style =
                styled(engine::ui::theme::body_size, tint, text_align::Center);

            style.line_height = area.h;
            frame.text->draw(*frame.draw, text, area, style);
            return activated;
        };

        if (item(widget_key("menu-new-scene"), new_item,
                 tr(engine::i18n::key::mapNewScene))) {
            const int index = target->scene_add(
                tr(engine::i18n::key::sceneNew).data(), editor.context_world_x,
                editor.floor_y, editor.context_world_z, 0.0f);

            if (index >= 0) {
                game.data->map_save(*target);

                if (target->spawn_scene < 0) {
                    target->spawn_scene = index;
                    game.data->map_save(*target);
                }
            }

            editor.context_menu_open = false;
        }

        if (has_delete && item(widget_key("menu-delete-scene"), delete_item,
                               tr(engine::i18n::key::mapDeleteScene))) {
            game.delete_confirm_open = true;
            game.delete_type = core::delete_kind::Scene;

            game.delete_index =
                static_cast<std::size_t>(editor.context_scene_index);

            editor.context_menu_open = false;
        }
    });
}

void draw_modals(core::state &game, frame_state &frame, map_state &view) {
    if (view.music_modal.current > 0.0f) {
        draw_map_music_modal(game, frame, view);
    }

    if (game.delete_confirm_open || view.delete_modal.current > 0.0f) {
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

    if (message_open || view.package_message_modal.current > 0.0f) {
        const card_dialog_action action = draw_message_modal(
            frame, view.package_message_modal.current, message_open,
            tr(engine::i18n::key::dialogExportTitle),
            view.package_message_text);

        if (message_open &&
            (action == card_dialog_action::Confirm || enter_pressed(frame))) {
            core::close_package_modal(game);
        }
    }

    if (dialog_released(view.package_message_modal)) {
        view.package_message_text.clear();
    }
}

} // namespace mano::game::ui
