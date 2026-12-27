#include "manotete/game/ui/map_edit_page.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/package.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_links.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/thumbnail_reveal.h"

namespace manotete::game::ui {
namespace {
using engine::i18n::tr;
using engine::ui::rect;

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
} // namespace

/// Whether the map's art is in VRAM; the fade waits for it so the canvas does
/// not pop in after the transition.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param view View state read and updated for this frame.
/// @return True when the operation succeeded; false on refusal or failure.
bool map_edit_page::sync_canvas_assets(core::game &game, frame &frame,
                                       map_state &view) {
    bool assets_ready = view.canvas_ready;

    if (!assets_ready) {
        assets_ready =
            game.screens_ui().screen_assets_ready(core::screen::MapEdit);

        view.canvas_ready = assets_ready;
    }

    thumbnail_reveal_helpers::advance_thumbnail_reveal(frame, view.canvas_fade,
                                                       assets_ready, false);

    return assets_ready;
}

/// Drops the scene cards, the open dropdowns and any music audition of the map
/// the editor left, so a newly opened map does not inherit them.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param editor Editor state owning the current selection.
/// @param view View state read and updated for this frame.
/// @param map_data Mutable map entity whose fields and files are updated.
void map_edit_page::sync_editor_state(core::game &game, frame &frame,
                                      core::map_editor_state &editor,
                                      map_state &view, data::map &map_data) {
    if (view.synced_map != editor.map_index || !view.meta_ready) {
        frame.scrolling().scroll_reset(widget_key("map-meta"));

        view.lines.clear();
        view.floor_open = false;
        view.spawn_open = false;

        if (editor.music_preview_index.has_value()) {
            game.editors_ui().stop_music_preview();
        }

        editor.music_modal_open = false;
    }

    game.editors_ui().sync_meta(view, editor, map_data);

    if (editor.floor_y) {
        editor.floor_memory[map_data.id] = *editor.floor_y;
    }

    if (!editor.music_modal_open && editor.music_preview_index.has_value()) {
        game.editors_ui().stop_music_preview();
    }
}

/// Advances the four modal fades and reports whether one of them blocks the
/// editor underneath.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param editor Editor state owning the current selection.
/// @param view View state read and updated for this frame.
/// @return True when the operation succeeded; false on refusal or failure.
bool map_edit_page::advance_modals(core::game &game, frame &frame,
                                   core::map_editor_state &editor,
                                   map_state &view) {
    const bool delete_open = game.delete_confirm_open();

    const bool message_open =
        game.packages().active_modal() == core::package_modal::Message;

    view.context_menu.sync(editor.context_menu_open);
    view.delete_modal.sync(delete_open);
    view.music_modal.sync(editor.music_modal_open);
    view.package_message_modal.sync(message_open);
    screen_helpers::advance_fade(frame, view.context_menu);
    screen_helpers::advance_fade(frame, view.delete_modal);
    screen_helpers::advance_fade(frame, view.music_modal);
    screen_helpers::advance_fade(frame, view.package_message_modal);

    return delete_open || view.delete_modal.visible() ||
           editor.music_modal_open || view.music_modal.visible() ||
           message_open || view.package_message_modal.visible();
}

/// Escape closes the topmost layer, and the last layer leaves the screen.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param editor Editor state owning the current selection.
/// @param view View state read and updated for this frame.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void map_edit_page::handle_escape(core::game &game, frame &frame,
                                  core::map_editor_state &editor,
                                  map_state &view) {
    if (frame.focus().blocked() || !screen_helpers::consume_escape(frame) ||
        game.import_job() != nullptr || game.packages().busy()) {
        return;
    }

    if (game.delete_confirm_open()) {
        game.delete_confirm_open() = false;
    } else if (game.packages().active_modal() != core::package_modal::None) {
        game.close_package_modal();
    } else if (editor.music_modal_open || view.music_modal.visible()) {
        editor.music_modal_open = false;
    } else if (editor.context_menu_open) {
        editor.context_menu_open = false;
    } else if (view.floor_open || view.spawn_open) {
        view.floor_open = false;
        view.spawn_open = false;
    } else if (frame.focus().focus_id() != 0) {
        frame.focus().set_focus_id(0);
    } else {
        editor.panning = false;
        editor.context_menu_open = false;
        view.floor_open = false;
        view.spawn_open = false;
        game.editors_ui().stop_music_preview();
        game.screens().set_screen(core::screen::MapList);
    }
}

void map_edit_page::draw_header(core::game &game, frame &frame,
                                core::map_editor_state &editor, map_state &view,
                                data::map &map_data) {
    const std::string_view export_label = tr(engine::i18n::key::commonExport);
    const float export_width = button_width(frame, export_label);

    if (screen_helpers::page_header(frame, tr(engine::i18n::key::mapEdit))) {
        editor.music_modal_open = false;
        editor.context_menu_open = false;
        view.floor_open = false;
        view.spawn_open = false;
        game.editors_ui().stop_music_preview();
        game.screens().set_screen(core::screen::MapList);
    }

    if (frame.buttons().button(widget_key("map-export"),
                               header_action_box(frame, export_width),
                               export_label)) {
        game.open_save_dialog(
            core::dialog_kind::MapExport, engine::i18n::key::packageFilterMap,
            "manotetemap",
            core::package_export_filename(map_data.name, map_data.id,
                                          data::map_package_extension));
    }
}

map_edit_page::canvas_hover
map_edit_page::canvas_target(frame &frame, const map_layout &layout,
                             const map_edit_page::canvas_boxes &boxes,
                             bool assets_ready) {
    const bool area = frame.focus().interactive() && !frame.focus().blocked() &&
                      assets_ready &&
                      layout.canvas_hot.contains(frame.pointer().mouse());

    const bool pointing = area &&
                          !boxes.floor.contains(frame.pointer().mouse()) &&
                          !boxes.coordinates.contains(frame.pointer().mouse());

    return {.area = area, .pointing = pointing};
}

/// A pinch or the wheel zooms around its anchor, and the pan follows the anchor
/// so the point under the fingers stays put while the zoom eases in.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param editor Editor state owning the current selection.
/// @param layout Precomputed boxes and metrics for this frame.
/// @param hover True while the pointer is over the widget.
void map_edit_page::apply_zoom(frame &frame, core::map_editor_state &editor,
                               const map_layout &layout,
                               const map_edit_page::canvas_hover &hover) {
    const float previous_zoom = editor.zoom_shown;

    if (hover.area && !editor.context_menu_open &&
        frame.pointer().touch().pinching &&
        frame.pointer().touch().zoom_scale > 0.0F) {
        const float target =
            std::clamp(editor.zoom * frame.pointer().touch().zoom_scale,
                       editor::zoom_min, editor::zoom_max);

        if (target != editor.zoom) {
            editor.zoom = target;

            editor.zoom_anchor_x =
                frame.pointer().touch().zoom_anchor.x - layout.canvas_inner.x;

            editor.zoom_anchor_y = frame.pointer().touch().zoom_anchor.y -
                                   layout.canvas_inner.y - editor::map_top;
        }
    }

    if (hover.area && !editor.context_menu_open &&
        !frame.pointer().wheel().used && frame.pointer().wheel().step != 0.0F) {
        const float target =
            std::clamp(editor.zoom * std::pow(editor::zoom_step,
                                              frame.pointer().wheel().step),
                       editor::zoom_min, editor::zoom_max);

        if (target != editor.zoom) {
            editor.zoom = target;

            editor.zoom_anchor_x =
                frame.pointer().mouse().x - layout.canvas_inner.x;

            editor.zoom_anchor_y = frame.pointer().mouse().y -
                                   layout.canvas_inner.y - editor::map_top;

            frame.pointer().set_wheel_used(true);
        }
    }

    editor.zoom_shown = engine::core::ease(
        editor.zoom_shown, {
                               .target = editor.zoom,
                               .delta_time = frame.metrics().dt(),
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
/// @param frame Current UI frame whose surface draws the widgets.
/// @param editor Editor state owning the current selection.
/// @param hover True while the pointer is over the widget.
void map_edit_page::apply_pan(frame &frame, core::map_editor_state &editor,
                              const map_edit_page::canvas_hover &hover) {
    if (hover.pointing && !editor.context_menu_open &&
        frame.pointer().buttons().middle_pressed) {
        editor.panning = true;
        editor.drag_mouse_x = frame.pointer().mouse().x;
        editor.drag_mouse_y = frame.pointer().mouse().y;
    }

    if (editor.panning) {
        if (frame.pointer().buttons().middle_down) {
            editor.pan_x += frame.pointer().mouse().x - editor.drag_mouse_x;
            editor.pan_y += frame.pointer().mouse().y - editor.drag_mouse_y;
            editor.drag_mouse_x = frame.pointer().mouse().x;
            editor.drag_mouse_y = frame.pointer().mouse().y;
        } else {
            editor.panning = false;
        }
    }

    if (hover.pointing && !editor.context_menu_open &&
        frame.pointer().touch().panning) {
        editor.pan_x += frame.pointer().touch().pan_delta.x;
        editor.pan_y += frame.pointer().touch().pan_delta.y;
    }
}

/// Right-clicking the canvas opens the context menu on the scene under the
/// pointer, storing both the menu's offset and the world position it maps to.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param view Read-only view state consulted for this frame.
/// @param editor Editor state owning the current selection.
/// @param layout Precomputed boxes and metrics for this frame.
/// @param unit Text fragment repeated to build the test input.
/// @param layout_mouse Read-only engine::ui::point borrowed for the call.
/// @param hover True while the pointer is over the widget.
void map_edit_page::open_scene_menu(frame &frame, const map_state &view,
                                    core::map_editor_state &editor,
                                    const map_layout &layout, float unit,
                                    const engine::ui::point &layout_mouse,
                                    const map_edit_page::canvas_hover &hover) {
    if (!hover.pointing || editor.context_menu_open ||
        !frame.pointer().buttons().right_pressed) {
        return;
    }

    editor.context_menu_x = frame.pointer().mouse().x - layout.canvas_inner.x;
    editor.context_menu_y = frame.pointer().mouse().y - layout.canvas_inner.y;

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
/// @param frame Current UI frame whose surface draws the widgets.
/// @param view Read-only view state consulted for this frame.
/// @param editor Editor state owning the current selection.
/// @param layout Precomputed boxes and metrics for this frame.
/// @param unit Text fragment repeated to build the test input.
/// @param hover True while the pointer is over the widget.
map_edit_page::canvas_pointer
map_edit_page::apply_canvas_input(frame &frame, const map_state &view,
                                  core::map_editor_state &editor,
                                  const map_layout &layout, float unit,
                                  const map_edit_page::canvas_hover &hover) {
    map_edit_page::apply_zoom(frame, editor, layout, hover);
    map_edit_page::apply_pan(frame, editor, hover);

    const float ratio = editor.zoom_shown / editor::zoom_max;

    const float layout_mouse_x =
        (frame.pointer().mouse().x - layout.canvas_inner.x - editor.pan_x) /
        ratio;

    const float layout_mouse_y =
        (frame.pointer().mouse().y - layout.canvas_inner.y - editor.pan_y -
         editor::map_top) /
        ratio;

    map_edit_page::open_scene_menu(frame, view, editor, layout, unit,
                                   {.x = layout_mouse_x, .y = layout_mouse_y},
                                   hover);

    return {.x = layout_mouse_x, .y = layout_mouse_y, .ratio = ratio};
}

/// Holds the canvas still while a modal is up: the guard blocks its input for
/// as long as it lives, and the dropdowns and the context menu close with it.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param editor Editor state owning the current selection.
/// @param view View state read and updated for this frame.
/// @param guard Borrowed std::optional<input_block> supplied by the caller.
/// @param blocking True to enable blocking; false to leave it off.
/// @throws std::bad_alloc when allocating state or buffers.
void map_edit_page::hold_canvas(core::game &game, frame &frame,
                                core::map_editor_state &editor, map_state &view,
                                std::optional<input_block> &guard,
                                bool blocking) {
    if (!blocking) {
        return;
    }

    guard.emplace(frame);
    view.floor_open = false;
    view.spawn_open = false;

    if (game.delete_confirm_open() ||
        game.packages().active_modal() == core::package_modal::Message) {
        editor.context_menu_open = false;
    }
}

/// Clicking a scene card opens the scene editor on it and closes whatever the
/// canvas had open.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param view View state read and updated for this frame.
/// @param editor Editor state owning the current selection.
/// @param pointing True to enable pointing; false to leave it off.
/// @param hovered Borrowed std::optional<std::size_t> supplied by the caller.
void map_edit_page::open_scene_at(core::game &game, frame &frame,
                                  map_state &view,
                                  core::map_editor_state &editor, bool pointing,
                                  std::optional<std::size_t> hovered) {
    if (!pointing || !frame.pointer().buttons().released ||
        frame.focus().pressed_id() != 0 || !hovered.has_value() ||
        editor.context_menu_open) {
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
    game.editors_ui().stop_music_preview();
    game.screens().set_screen(core::screen::SceneEdit);
}
} // namespace manotete::game::ui
