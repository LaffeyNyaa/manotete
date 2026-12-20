#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/package.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/map_edit_actions.h"
#include "manotete/game/ui/map_edit_canvas.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_edit_meta.h"
#include "manotete/game/ui/map_links.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/thumbnail_reveal.h"

namespace manotete::game::ui {
namespace {
using engine::i18n::tr;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_key;

constexpr float body_top_gap = 16.0F;
constexpr float meta_share = 0.33F;
constexpr float canvas_gap = 12.0F;

/// The narrowest page that still fits the metadata column beside the canvas;
/// below it the two stack, because a third-width column cannot hold its own
/// buttons, thumbnail and text rows.
constexpr float split_min_width = 560.0F;

constexpr float meta_vertical_share = 0.46F;

map_layout measure_layout(const frame_state &frame) {
    const rect area = page_body(frame, body_top_gap);

    map_layout layout;

    if (area.w < split_min_width) {
        const float meta_height = area.h * meta_vertical_share;

        layout.meta = {.x = area.x, .y = area.y, .w = area.w, .h = meta_height};

        layout.canvas = {
            .x = area.x,
            .y = area.y + meta_height + canvas_gap,
            .w = area.w,
            .h = area.h - meta_height - canvas_gap,
        };
    } else {
        const float meta_width = area.w * meta_share;

        layout.meta = {.x = area.x, .y = area.y, .w = meta_width, .h = area.h};

        layout.canvas = {
            .x = area.x + meta_width + canvas_gap,
            .y = area.y,
            .w = area.w - meta_width - canvas_gap,
            .h = area.h,
        };
    }

    layout.meta_scroll = layout.meta.inset(engine::ui::theme::stroke);
    layout.meta_content = layout.meta_scroll.inset(meta_padding);
    layout.canvas_inner = layout.canvas.inset(engine::ui::theme::stroke);

    layout.canvas_hot = {
        .x = layout.canvas_inner.x,
        .y = layout.canvas_inner.y,
        .w = layout.canvas.w,
        .h = layout.canvas.h,
    };

    return layout;
}

std::optional<std::size_t> scene_at(const std::vector<link_card> &places,
                                    float x, float y) {
    for (std::size_t index = places.size(); index-- > 0;) {
        const link_card &place = places.at(index);

        if (place.visible && x >= place.x && x < place.x + place.width &&
            y >= place.y && y < place.y + place.height) {
            return index;
        }
    }

    return std::nullopt;
}

/// Whether the map's art is in VRAM; the fade waits for it so the canvas does
/// not pop in after the transition.
bool sync_canvas_assets(core::state &game, frame_state &frame,
                        map_state &view) {
    bool assets_ready = view.canvas_ready;

    if (!assets_ready) {
        assets_ready = screen_assets_ready(game, core::screen::MapEdit);
        view.canvas_ready = assets_ready;
    }

    advance_thumbnail_reveal(frame, view.canvas_fade, assets_ready, false);

    return assets_ready;
}

/// Drops the scene cards, the open dropdowns and any music audition of the map
/// the editor left, so a newly opened map does not inherit them.
void sync_editor_state(core::state &game, frame_state &frame,
                       core::map_editor_state &editor, map_state &view,
                       data::map &map_data) {
    if (view.synced_map != editor.map_index || !view.meta_ready) {
        engine::ui::scroll_reset(frame, widget_key("map-meta"));

        view.lines.clear();
        view.floor_open = false;
        view.spawn_open = false;

        if (editor.music_preview_index.has_value()) {
            stop_music_preview(game);
        }

        editor.music_modal_open = false;
    }

    sync_meta(game, view, editor, map_data);

    if (editor.floor_y) {
        editor.floor_memory[map_data.id] = *editor.floor_y;
    }

    if (!editor.music_modal_open && editor.music_preview_index.has_value()) {
        stop_music_preview(game);
    }
}

/// Advances the four modal fades and reports whether one of them blocks the
/// editor underneath.
bool advance_modals(core::state &game, frame_state &frame,
                    core::map_editor_state &editor, map_state &view) {
    const bool delete_open = game.delete_confirm_open;

    const bool message_open =
        game.package_modal_active == core::package_modal::Message;

    view.context_menu.sync(editor.context_menu_open);
    view.delete_modal.sync(delete_open);
    view.music_modal.sync(editor.music_modal_open);
    view.package_message_modal.sync(message_open);
    advance_fade(frame, view.context_menu);
    advance_fade(frame, view.delete_modal);
    advance_fade(frame, view.music_modal);
    advance_fade(frame, view.package_message_modal);

    return delete_open || view.delete_modal.visible() ||
           editor.music_modal_open || view.music_modal.visible() ||
           message_open || view.package_message_modal.visible();
}

/// Escape closes the topmost layer, and the last layer leaves the screen.
void handle_escape(core::state &game, frame_state &frame,
                   core::map_editor_state &editor, map_state &view) {
    if (frame.blocked || !consume_escape(frame) || game.import_job != nullptr ||
        game.package_busy) {
        return;
    }

    if (game.delete_confirm_open) {
        game.delete_confirm_open = false;
    } else if (game.package_modal_active != core::package_modal::None) {
        core::close_package_modal(game);
    } else if (editor.music_modal_open || view.music_modal.visible()) {
        editor.music_modal_open = false;
    } else if (editor.context_menu_open) {
        editor.context_menu_open = false;
    } else if (view.floor_open || view.spawn_open) {
        view.floor_open = false;
        view.spawn_open = false;
    } else if (frame.focus_id != 0) {
        frame.focus_id = 0;
    } else {
        editor.panning = false;
        editor.context_menu_open = false;
        view.floor_open = false;
        view.spawn_open = false;
        stop_music_preview(game);
        core::set_screen(game, core::screen::MapList);
    }
}

void draw_header(core::state &game, frame_state &frame,
                 core::map_editor_state &editor, map_state &view,
                 data::map &map_data) {
    const std::string_view export_label = tr(engine::i18n::key::commonExport);
    const float export_width = button_width(frame, export_label);

    if (page_header(frame, tr(engine::i18n::key::mapEdit))) {
        editor.music_modal_open = false;
        editor.context_menu_open = false;
        view.floor_open = false;
        view.spawn_open = false;
        stop_music_preview(game);
        core::set_screen(game, core::screen::MapList);
    }

    if (engine::ui::button(frame, widget_key("map-export"),
                           header_action_box(frame, export_width),
                           export_label)) {
        core::open_save_dialog(
            game, core::dialog_kind::MapExport,
            engine::i18n::key::packageFilterMap, "manotetemap",
            core::package_export_filename(map_data.name, map_data.id,
                                          data::map_package_extension));
    }
}

/// The two overlay boxes the canvas draws above the map itself.
struct canvas_boxes {
    rect floor;
    rect coordinates;
};

canvas_boxes overlay_boxes(const map_layout &layout) {
    return {
        .floor = floor_overlay_box(layout.canvas_inner),
        .coordinates = coordinates_overlay_box(layout.canvas_inner),
    };
}

/// Whether the pointer is over the canvas at all, and whether it is over the
/// map itself rather than over a dropdown or the zoom readout.
struct canvas_hover {
    bool area = false;
    bool pointing = false;
};

canvas_hover canvas_target(frame_state &frame, const map_layout &layout,
                           const canvas_boxes &boxes, bool assets_ready) {
    const bool area = frame.interactive && !frame.blocked && assets_ready &&
                      layout.canvas_hot.contains(frame.mouse);

    const bool pointing = area && !boxes.floor.contains(frame.mouse) &&
                          !boxes.coordinates.contains(frame.mouse);

    return {.area = area, .pointing = pointing};
}

/// The pointer in map layout coordinates, reported together with the zoom ratio
/// the camera and the scene cards are placed with.
struct canvas_pointer {
    float x;
    float y;
    float ratio;
};

/// A pinch or the wheel zooms around its anchor, and the pan follows the anchor
/// so the point under the fingers stays put while the zoom eases in.
void apply_zoom(frame_state &frame, core::map_editor_state &editor,
                const map_layout &layout, const canvas_hover &hover) {
    const float previous_zoom = editor.zoom_shown;

    if (hover.area && !editor.context_menu_open && frame.touch.pinching &&
        frame.touch.zoom_scale > 0.0F) {
        const float target = std::clamp(editor.zoom * frame.touch.zoom_scale,
                                        editor::zoom_min, editor::zoom_max);

        if (target != editor.zoom) {
            editor.zoom = target;

            editor.zoom_anchor_x =
                frame.touch.zoom_anchor.x - layout.canvas_inner.x;

            editor.zoom_anchor_y = frame.touch.zoom_anchor.y -
                                   layout.canvas_inner.y - editor::map_top;
        }
    }

    if (hover.area && !editor.context_menu_open && !frame.wheel_used &&
        frame.wheel != 0.0F) {
        const float target =
            std::clamp(editor.zoom * std::pow(editor::zoom_step, frame.wheel),
                       editor::zoom_min, editor::zoom_max);

        if (target != editor.zoom) {
            editor.zoom = target;
            editor.zoom_anchor_x = frame.mouse.x - layout.canvas_inner.x;

            editor.zoom_anchor_y =
                frame.mouse.y - layout.canvas_inner.y - editor::map_top;

            frame.wheel_used = true;
        }
    }

    editor.zoom_shown = engine::core::ease(editor.zoom_shown,
                                           {
                                               .target = editor.zoom,
                                               .delta_time = frame.dt,
                                               .rate = editor::zoom_ease_rate,
                                           });

    if (editor.zoom_shown != previous_zoom && previous_zoom > 0.0F) {
        const float zoom_ratio = editor.zoom_shown / previous_zoom;

        editor.pan_x = editor.zoom_anchor_x -
                       ((editor.zoom_anchor_x - editor.pan_x) * zoom_ratio);

        editor.pan_y = editor.zoom_anchor_y +
                       ((editor.pan_y - editor.zoom_anchor_y) * zoom_ratio);
    }
}

/// The middle button holds a pan while it stays down, and one finger pans the
/// map under itself.
void apply_pan(frame_state &frame, core::map_editor_state &editor,
               const canvas_hover &hover) {
    if (hover.pointing && !editor.context_menu_open && frame.middle_pressed) {
        editor.panning = true;
        editor.drag_mouse_x = frame.mouse.x;
        editor.drag_mouse_y = frame.mouse.y;
    }

    if (editor.panning) {
        if (frame.middle_down) {
            editor.pan_x += frame.mouse.x - editor.drag_mouse_x;
            editor.pan_y += frame.mouse.y - editor.drag_mouse_y;
            editor.drag_mouse_x = frame.mouse.x;
            editor.drag_mouse_y = frame.mouse.y;
        } else {
            editor.panning = false;
        }
    }

    if (hover.pointing && !editor.context_menu_open && frame.touch.panning) {
        editor.pan_x += frame.touch.pan_delta.x;
        editor.pan_y += frame.touch.pan_delta.y;
    }
}

/// Right-clicking the canvas opens the context menu on the scene under the
/// pointer, storing both the menu's offset and the world position it maps to.
void open_scene_menu(frame_state &frame, const map_state &view,
                     core::map_editor_state &editor, const map_layout &layout,
                     float unit, const engine::ui::point &layout_mouse,
                     const canvas_hover &hover) {
    if (!hover.pointing || editor.context_menu_open || !frame.right_pressed) {
        return;
    }

    editor.context_menu_x = frame.mouse.x - layout.canvas_inner.x;
    editor.context_menu_y = frame.mouse.y - layout.canvas_inner.y;

    const std::optional<std::size_t> picked =
        scene_at(view.places, layout_mouse.x, layout_mouse.y);

    editor.context_scene_index =
        picked.has_value() ? std::optional<int>{static_cast<int>(*picked)}
                           : std::nullopt;

    editor.context_world_x = (editor.context_menu_x - editor.pan_x) / unit;

    editor.context_world_z =
        -(editor.context_menu_y - editor.pan_y - editor::map_top) / unit;

    editor.context_menu_open = true;
}

/// The canvas gestures: a pinch or the wheel zooms around its anchor, the
/// middle button and one finger pan, and the right button opens the context
/// menu on the scene under the pointer.
canvas_pointer apply_canvas_input(frame_state &frame, const map_state &view,
                                  core::map_editor_state &editor,
                                  const map_layout &layout, float unit,
                                  const canvas_hover &hover) {
    apply_zoom(frame, editor, layout, hover);
    apply_pan(frame, editor, hover);

    const float ratio = editor.zoom_shown / editor::zoom_max;

    const float layout_mouse_x =
        (frame.mouse.x - layout.canvas_inner.x - editor.pan_x) / ratio;

    const float layout_mouse_y = (frame.mouse.y - layout.canvas_inner.y -
                                  editor.pan_y - editor::map_top) /
                                 ratio;

    open_scene_menu(frame, view, editor, layout, unit,
                    {.x = layout_mouse_x, .y = layout_mouse_y}, hover);

    return {.x = layout_mouse_x, .y = layout_mouse_y, .ratio = ratio};
}

/// Holds the canvas still while a modal is up: the guard blocks its input for
/// as long as it lives, and the dropdowns and the context menu close with it.
void hold_canvas(core::state &game, frame_state &frame,
                 core::map_editor_state &editor, map_state &view,
                 std::optional<input_block> &guard, bool blocking) {
    if (!blocking) {
        return;
    }

    guard.emplace(frame);
    view.floor_open = false;
    view.spawn_open = false;

    if (game.delete_confirm_open ||
        game.package_modal_active == core::package_modal::Message) {
        editor.context_menu_open = false;
    }
}

/// Clicking a scene card opens the scene editor on it and closes whatever the
/// canvas had open.
void open_scene_at(core::state &game, frame_state &frame, map_state &view,
                   core::map_editor_state &editor, bool pointing,
                   std::optional<std::size_t> hovered) {
    if (!pointing || !frame.mouse_released || frame.pressed_id != 0 ||
        !hovered.has_value() || editor.context_menu_open) {
        return;
    }

    editor.scene_index = *hovered;
    editor.panning = false;
    editor.context_menu_open = false;
    editor.adjacent_add_index = 0;
    editor.adjacent_add_open = false;
    editor.music_modal_open = false;
    editor.message.at(0) = '\0';
    view.floor_open = false;
    view.spawn_open = false;
    stop_music_preview(game);
    core::set_screen(game, core::screen::SceneEdit);
}
} // namespace

rect floor_overlay_box(const rect &canvas_inner) {
    return {
        .x = canvas_inner.x + floor_left,
        .y = canvas_inner.y + floor_top,
        .w = std::min(
            floor_width,
            std::max(canvas_inner.w - (floor_left + floor_right_gap), 0.0F)),
        .h = engine::ui::row_height,
    };
}

rect coordinates_overlay_box(const rect &canvas_inner) {
    const float width = std::min(
        coordinates_width, std::max(canvas_inner.w - coordinates_right, 0.0F));

    return {
        .x = canvas_inner.right() - coordinates_right - width,
        .y = canvas_inner.y + coordinates_top,
        .w = width,
        .h = coordinates_height,
    };
}

void draw_map_edit(core::state &game) {
    frame_state &frame = game.ui->frame();
    core::map_editor_state &editor = game.map_editor;
    data::map *map_data = editor::current_map(game);

    if (map_data == nullptr) {
        frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);
        editor::enter_map_list(game);
        return;
    }

    if (!game.map_view) {
        game.map_view = std::make_unique<map_state>();
        game.map_view->background_edit_text.clear();
    }

    map_state &view = *game.map_view;
    const map_layout layout = measure_layout(frame);

    frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);

    const bool assets_ready = sync_canvas_assets(game, frame, view);

    sync_editor_state(game, frame, editor, view, *map_data);

    const bool blocking = advance_modals(game, frame, editor, view);

    handle_escape(game, frame, editor, view);

    std::optional<input_block> guard;

    hold_canvas(game, frame, editor, view, guard, blocking);

    draw_header(game, frame, editor, view, *map_data);

    draw_meta(game, frame, view, editor, layout, *map_data, assets_ready);
    sync_canvas(frame, view, editor, *map_data);

    const canvas_boxes boxes = overlay_boxes(layout);

    panel_block floor_covered(frame);

    if (assets_ready) {
        floor_covered.cover(view.floor_open, boxes.floor, view.floors.size());
    }

    const canvas_hover hover =
        canvas_target(frame, layout, boxes, assets_ready);

    const float unit = editor::map_scale * editor.zoom_shown;

    const canvas_pointer pointer =
        apply_canvas_input(frame, view, editor, layout, unit, hover);

    const std::optional<std::size_t> hovered =
        hover.pointing ? scene_at(view.places, pointer.x, pointer.y)
                       : std::optional<std::size_t>{};

    const bool card_pressed =
        hovered.has_value() && frame.mouse_down && frame.pressed_id == 0;

    open_scene_at(game, frame, view, editor, hover.pointing, hovered);

    canvas_camera camera{
        .origin = layout.canvas_inner,
        .pan_x = editor.pan_x,
        .pan_y = editor.pan_y,
        .ratio = pointer.ratio,
        .opacity = view.canvas_fade.current,
    };

    draw_canvas_body(game, frame, view, *map_data, layout, camera, assets_ready,
                     hovered, card_pressed);

    draw_floor_dropdown(frame, editor, view, layout, assets_ready, view.floors);
    draw_coordinates(frame, layout, editor, unit, assets_ready);
    draw_context_menu(game, frame, editor, view, *map_data, layout);

    guard.reset();
    draw_modals(game, frame, view);
}
} // namespace manotete::game::ui
