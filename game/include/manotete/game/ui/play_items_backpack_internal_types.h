#ifndef MANOTETE_GAME_UI_PLAY_ITEMS_BACKPACK_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_PLAY_ITEMS_BACKPACK_INTERNAL_TYPES_H

#include <cstdint>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/// One item image ready to paint: its uploaded texture and the width over
/// height ratio the GPU reports, which stays zero while the picture is not
/// local on this machine.
struct item_picture {
    engine::gpu::texture_id texture = engine::gpu::texture_none;
    float aspect = 0.0F;
};

/// One frame of the detail cross-fade: the elapsed seconds and the id the strip
/// has selected, bundled so the two numbers cannot trade places.
struct detail_step {
    float delta = 0.0F;
    std::uint32_t target = 0;
};

/// How one thumbnail paints this frame: whether it reads as the selection,
/// whether the strip takes a press and the panel's own opacity.
struct thumb_look {
    bool selected = false;
    bool enabled = true;
    float opacity = 1.0F;
};

/// The Hold action buttons under the square picture: Show, Give and Drop split
/// the picture's width evenly, so the row reads as one band under it.
struct backpack_actions {
    engine::ui::rect show;
    engine::ui::rect give;
    engine::ui::rect drop;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_ITEMS_BACKPACK_INTERNAL_TYPES_H
