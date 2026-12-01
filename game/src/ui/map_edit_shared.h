#pragma once

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

using engine::ui::color;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;

/** The side panel and canvas rectangles the map edit screen lays out. */
struct map_layout {
    rect meta;
    rect meta_scroll;
    rect meta_content;
    rect canvas;
    rect canvas_inner;
    rect canvas_hot;
};

/** Where the canvas is drawn and how the pan and zoom place the scene cards. */
struct canvas_camera {
    rect origin;
    float pan_x = 0.0f;
    float pan_y = 0.0f;
    float ratio = 1.0f;
    float opacity = 1.0f;
};

/** The overlay boxes sit in the canvas corners the input handling tests, so the
    screen and the overlay drawing must read the same offsets. */
inline constexpr float floor_left = 8.0f;

inline constexpr float floor_top = 8.0f;
inline constexpr float floor_width = 180.0f;

inline constexpr float coordinates_top = 8.0f;
inline constexpr float coordinates_right = 12.0f;
inline constexpr float coordinates_height = 38.0f;
inline constexpr float coordinates_width = 400.0f;

/** The fill the metadata panel and the canvas panel share. */
inline constexpr color canvas_face = engine::ui::theme::panel;

/** One-line text style of the labels the map edit screen draws. */
inline text_style styled(int size, const color &tint,
                         text_align align = text_align::Left) {
    text_style style;
    style.size = size;
    style.tint = tint;
    style.align = align;
    return style;
}

/** Fills the metadata panel's edit buffers and restores the shown floor. */
void sync_meta(core::state &game, map_state &view,
               core::map_editor_state &editor, data::map &map_data);

/** Advances the scene card and link fades of the canvas from the edited map. */
void sync_canvas(frame_state &frame, map_state &view,
                 const core::map_editor_state &editor,
                 const data::map &map_data);

/** Draws the canvas panel, the scene cards and the links between them. */
void draw_canvas_body(core::state &game, frame_state &frame, map_state &view,
                      data::map &map_data, const map_layout &layout,
                      const canvas_camera &camera, bool assets_ready,
                      int hovered, bool card_pressed);

/** Draws the floor dropdown at the canvas corner and applies its pick. */
void draw_floor_dropdown(frame_state &frame, core::map_editor_state &editor,
                         map_state &view, data::map &map_data,
                         const map_layout &layout, bool assets_ready);

/** Draws the canvas coordinates readout of the pointer. */
void draw_coordinates(frame_state &frame, const map_layout &layout,
                      const core::map_editor_state &editor, float unit,
                      bool assets_ready);

/** Draws the canvas context menu as a popup and runs its scene actions. */
void draw_context_menu(core::state &game, frame_state &frame,
                       core::map_editor_state &editor, map_state &view,
                       data::map &map_data, const map_layout &layout);

/** Draws the delete, package message and music dialogs of the screen. */
void draw_modals(core::state &game, frame_state &frame, map_state &view);

} // namespace mano::game::ui
