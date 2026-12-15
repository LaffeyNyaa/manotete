#ifndef MANOTETE_GAME_UI_MAP_EDIT_META_H
#define MANOTETE_GAME_UI_MAP_EDIT_META_H

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/** Inset the map metadata column keeps inside its frame; the column's own
    layout is measured from it before the panel is drawn. */
inline constexpr float meta_padding = 16.0F;

/** Draws the map metadata column: its name, thumbnail, music, spawn point and
    background prose, all scrolling inside the column. */
void draw_meta(core::state &game, engine::ui::frame_state &frame,
               map_state &view, core::map_editor_state &editor,
               const map_layout &layout, data::map &map_data,
               bool assets_ready);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_EDIT_META_H
