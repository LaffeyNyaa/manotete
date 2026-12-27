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
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/package.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/map_edit_actions.h"
#include "manotete/game/ui/map_edit_canvas.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_edit_meta.h"
#include "manotete/game/ui/map_edit_page.h"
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
using engine::ui::frame;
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

map_layout measure_layout(const frame &frame) {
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

map_edit_page::canvas_boxes overlay_boxes(const map_layout &layout) {
    return {
        .floor = floor_overlay_box(layout.canvas_inner),
        .coordinates = coordinates_overlay_box(layout.canvas_inner),
    };
}
} // namespace

void ui::editor_host::draw_map_edit() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();
    core::map_editor_state &editor = game.map_editor();
    data::map *map_data = game.current_map();

    if (map_data == nullptr) {
        frame.surfaces().draw().fill(frame.metrics().viewport(),
                                     engine::ui::theme::backdrop);

        game.enter_map_list();
        return;
    }

    if (game.map_view() == nullptr) {
        game.map_view_slot() = std::make_unique<map_state>();
        game.map_view()->background_edit_text.clear();
    }

    map_state &view = *game.map_view();
    const map_layout layout = measure_layout(frame);

    frame.surfaces().draw().fill(frame.metrics().viewport(),
                                 engine::ui::theme::backdrop);

    const bool assets_ready =
        map_edit_page::sync_canvas_assets(game, frame, view);

    map_edit_page::sync_editor_state(game, frame, editor, view, *map_data);

    const bool blocking =
        map_edit_page::advance_modals(game, frame, editor, view);

    map_edit_page::handle_escape(game, frame, editor, view);

    std::optional<input_block> guard;

    map_edit_page::hold_canvas(game, frame, editor, view, guard, blocking);

    map_edit_page::draw_header(game, frame, editor, view, *map_data);

    game.editors_ui().draw_meta(frame, view, editor, layout, *map_data,
                                assets_ready);

    map_edit_canvas_helpers::sync_canvas(frame, view, editor, *map_data);

    const map_edit_page::canvas_boxes boxes = overlay_boxes(layout);

    panel_block floor_covered(frame);

    if (assets_ready) {
        floor_covered.cover(view.floor_open, boxes.floor, view.floors.size());
    }

    const map_edit_page::canvas_hover hover =
        map_edit_page::canvas_target(frame, layout, boxes, assets_ready);

    const float unit = editor::map_scale * editor.zoom_shown;

    const map_edit_page::canvas_pointer pointer =
        map_edit_page::apply_canvas_input(frame, view, editor, layout, unit,
                                          hover);

    const std::optional<std::size_t> hovered =
        hover.pointing ? scene_at(view.places, pointer.x, pointer.y)
                       : std::optional<std::size_t>{};

    const bool card_pressed = hovered.has_value() &&
                              frame.pointer().buttons().down &&
                              frame.focus().pressed_id() == 0;

    map_edit_page::open_scene_at(game, frame, view, editor, hover.pointing,
                                 hovered);

    canvas_camera camera{
        .origin = layout.canvas_inner,
        .pan_x = editor.pan_x,
        .pan_y = editor.pan_y,
        .ratio = pointer.ratio,
        .opacity = view.canvas_fade.current,
    };

    game.editors_ui().draw_canvas_body(frame, view, *map_data, layout, camera,
                                       assets_ready, hovered, card_pressed);

    map_edit_actions_helpers::draw_floor_dropdown(frame, editor, view, layout,
                                                  assets_ready, view.floors);

    map_edit_actions_helpers::draw_coordinates(frame, layout, editor, unit,
                                               assets_ready);

    game.editors_ui().draw_context_menu(frame, editor, view, *map_data, layout);

    guard.reset();
    game.editors_ui().draw_modals(frame, view);
}
} // namespace manotete::game::ui
