#ifndef MANO_GAME_UI_MAP_EDIT_META_FIELDS_H
#define MANO_GAME_UI_MAP_EDIT_META_FIELDS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"

typedef struct mano_game mano_game_t;
typedef struct mano_map mano_map_t;
typedef struct mano_map_editor_state mano_map_editor_state_t;
typedef struct mano_map_state mano_map_state_t;
typedef struct mano_panel_block mano_panel_block_t;

/// Vertical anchors of the metadata column.
typedef struct mano_map_meta_heights {
    float background_box_height;
    float background_top;
    float content_height;
    float message_top;
    float message_height;
} mano_map_meta_heights_t;

/// Validates and commits a map rename through the shared field helper.
void mano_map_edit_meta_commit_name(const mano_game_t *game,
                                    const mano_map_state_t *view,
                                    mano_map_t *map_data);

/// Commits the edited background text once the text area loses focus.
void mano_map_edit_meta_commit_background(const mano_game_t *game,
                                          mano_map_state_t *view,
                                          mano_map_t *map_data);

/// Measures the metadata column for the current map and message.
mano_map_meta_heights_t mano_map_edit_meta_measure(
    const mano_frame_t *frame, const mano_map_t *map_data, const char *message,
    size_t message_size, mano_rect_t area, float muted_height);

/// Draws the name field and commits on submit or focus loss.
void mano_map_edit_meta_draw_name(const mano_game_t *game,
                                  const mano_frame_t *frame,
                                  const mano_map_state_t *view,
                                  mano_map_t *map_data, mano_rect_t area,
                                  float top);

/// Draws the thumbnail upload button and preview.
void mano_map_edit_meta_draw_thumb(const mano_game_t *game,
                                   const mano_frame_t *frame,
                                   const mano_map_state_t *view,
                                   const mano_map_t *map_data, mano_rect_t area,
                                   float top, bool assets_ready);

/// Draws the music management button.
void mano_map_edit_meta_draw_music(const mano_frame_t *frame,
                                   mano_map_editor_state_t *editor,
                                   mano_rect_t area, float top);

/// Draws the spawn scene dropdown, or the empty-map hint.
void mano_map_edit_meta_draw_spawn(const mano_game_t *game,
                                   const mano_frame_t *frame,
                                   mano_map_state_t *view, mano_map_t *map_data,
                                   const mano_panel_block_t *covered,
                                   mano_rect_t area, float top,
                                   float muted_height);

/// Draws the multi-line background text area.
void mano_map_edit_meta_draw_background(const mano_game_t *game,
                                        const mano_frame_t *frame,
                                        mano_map_state_t *view,
                                        mano_map_t *map_data, mano_rect_t area,
                                        float top, float background_top,
                                        float box_height);

#endif // MANO_GAME_UI_MAP_EDIT_META_FIELDS_H
