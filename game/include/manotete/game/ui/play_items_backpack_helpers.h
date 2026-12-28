#ifndef MANOTETE_GAME_UI_PLAY_ITEMS_BACKPACK_HELPERS_H
#define MANOTETE_GAME_UI_PLAY_ITEMS_BACKPACK_HELPERS_H

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/game/item/item.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::play {
struct player;
struct room_driver;
} // namespace manotete::game::play

namespace manotete::game::ui {
/// The backpack's drawing and texture-resolution helpers, shared by the strip,
/// the detail pane and the Give target window.
class play_items_backpack_helpers {
  public:
    struct item_picture {
        engine::gpu::texture_id texture = engine::gpu::texture_none;
        float aspect = 0.0F;
    };

    struct thumb_look {
        bool selected = false;
        bool enabled = true;
        float opacity = 1.0F;
    };

    static engine::gpu::texture_id
    backpack_texture(core::game &game, play::room_driver &driver,
                     const item::definition &entry);

    static float texture_aspect(core::game &game,
                                engine::gpu::texture_id texture);

    static item_picture resolve_item_picture(core::game &game,
                                             play::room_driver &driver,
                                             const item::definition &entry);

    static void draw_item_picture(engine::ui::frame &frame,
                                  const item_picture &picture,
                                  const engine::ui::rect &box, float opacity);

    static bool draw_backpack_thumb(engine::ui::frame &frame,
                                    const item::definition &item,
                                    const item_picture &picture,
                                    const engine::ui::rect &box,
                                    const thumb_look &look);

    static void draw_backpack_text(engine::ui::frame &frame,
                                   const item::definition &item,
                                   const engine::ui::rect &pane, float opacity);

    static bool draw_give_row(engine::ui::frame &frame,
                              const play::player &player,
                              const engine::ui::rect &row, bool enabled,
                              float opacity);

    static bool draw_give_cancel(engine::ui::frame &frame,
                                 const engine::ui::rect &footer, bool ready,
                                 float alpha);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_ITEMS_BACKPACK_HELPERS_H
