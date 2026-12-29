#ifndef MANO_GAME_UI_PLAY_ITEMS_BACKPACK_HELPERS_H
#define MANO_GAME_UI_PLAY_ITEMS_BACKPACK_HELPERS_H

#include <stdbool.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"

typedef struct mano_game mano_game_t;
typedef struct mano_play_player mano_play_player_t;
typedef struct mano_play_driver mano_play_driver_t;
typedef struct mano_item_definition mano_item_definition_t;

/// One item picture and its width/height ratio.
typedef struct mano_play_items_picture {
    mano_texture_id_t texture;
    float aspect;
} mano_play_items_picture_t;

/// Look of one selectable backpack thumbnail.
typedef struct mano_play_items_thumb_look {
    bool selected;
    bool enabled;
    float opacity;
} mano_play_items_thumb_look_t;

mano_texture_id_t
mano_play_items_backpack_texture(mano_game_t *game,
                                 const mano_play_driver_t *driver,
                                 const mano_item_definition_t *entry);

float mano_play_items_backpack_aspect(mano_game_t *game,
                                      mano_texture_id_t texture);

mano_play_items_picture_t
mano_play_items_backpack_resolve_picture(mano_game_t *game,
                                         const mano_play_driver_t *driver,
                                         const mano_item_definition_t *entry);

void mano_play_items_backpack_draw_picture(mano_frame_t *frame,
                                           mano_play_items_picture_t picture,
                                           mano_rect_t box, float opacity);

bool mano_play_items_backpack_draw_thumb(mano_frame_t *frame,
                                         const mano_item_definition_t *item,
                                         mano_play_items_picture_t picture,
                                         mano_rect_t box,
                                         mano_play_items_thumb_look_t look);

void mano_play_items_backpack_draw_text(mano_frame_t *frame,
                                        const mano_item_definition_t *item,
                                        mano_rect_t pane, float opacity);

bool mano_play_items_backpack_draw_give_row(mano_frame_t *frame,
                                            const mano_play_player_t *player,
                                            mano_rect_t row, bool enabled,
                                            float opacity);

bool mano_play_items_backpack_draw_give_cancel(mano_frame_t *frame,
                                               mano_rect_t footer, bool ready,
                                               float alpha);

#endif // MANO_GAME_UI_PLAY_ITEMS_BACKPACK_HELPERS_H
