#ifndef MANO_GAME_UI_MAP_CANVAS_DRAW_H
#define MANO_GAME_UI_MAP_CANVAS_DRAW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_edit_page.h"
#include "manotete/game/ui/map_links.h"

typedef struct mano_game mano_game_t;
typedef struct mano_map mano_map_t;
typedef struct mano_scene mano_scene_t;

/// Folds what the metadata panel shows so the canvas compares a hash instead
/// of concatenating a fresh signature string every frame.
uint64_t mano_map_canvas_meta_source_hash(const mano_game_t *game,
                                          const mano_map_t *map_data);

/// Marks the off-storey scenes that keep a ghost card on the shown storey.
bool mano_map_canvas_mark_ghosts(const mano_map_t *map_data, float floor_y,
                                 bool *ghosts, size_t ghost_count);

/// Draws the facing arrow inside a scene card's yaw chip.
void mano_map_canvas_draw_arrow(const mano_frame_t *frame, mano_rect_t box,
                                int step, mano_color_t tint);

/// Reconciles the rasterized link segments with the faded line list.
void mano_map_canvas_sync_lines(const mano_frame_t *frame,
                                mano_map_state_t *view,
                                const mano_link_segment_t *segments,
                                size_t segment_count);

/// Draws the faded link segments on the canvas.
void mano_map_canvas_draw_links(const mano_frame_t *frame,
                                const mano_map_state_t *view,
                                const mano_canvas_camera_t *camera);

/// Draws one scene card with its image, name bar and yaw chip.
void mano_map_canvas_draw_scene_card(const mano_game_t *game,
                                     const mano_frame_t *frame,
                                     const mano_scene_t *item,
                                     const mano_link_card_t *place,
                                     const mano_canvas_camera_t *camera,
                                     float opacity,
                                     const mano_widget_state_t *interaction);

#endif // MANO_GAME_UI_MAP_CANVAS_DRAW_H
