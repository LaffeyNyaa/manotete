#ifndef MANO_GAME_UI_SCENE_EDIT_PAGE_H
#define MANO_GAME_UI_SCENE_EDIT_PAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/ui/card_grid_drawer.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/scene_edit_layout.h"
#include "manotete/game/ui/scene_edit_page_types.h"
#include "manotete/game/ui/ui_text.h"

typedef struct mano_game mano_game_t;

typedef struct mano_map mano_map_t;

typedef struct mano_map_editor_state mano_map_editor_state_t;

typedef struct mano_scene mano_scene_t;

typedef struct mano_panel_block mano_panel_block_t;

/// Releases `list` and every label it owns.
void mano_label_list_destroy(mano_label_list_t *list);

/// Appends an owned copy of `text` to `list`.
bool mano_label_list_push(mano_label_list_t *list, const char *text,
                          size_t size);

/// Initializes an empty scene view state.
void mano_scene_state_init(mano_scene_state_t *view);

/// Releases every buffer and label owned by `view`.
void mano_scene_state_destroy(mano_scene_state_t *view);

/// Copies the stored scene into the text buffers backing the fields.
void mano_scene_edit_page_sync_fields(const mano_scene_state_t *view,
                                      const mano_scene_t *item);

/// Commits one position axis once the field settles.
void mano_scene_edit_page_apply_position(const mano_game_t *game,
                                         const mano_map_t *map_data,
                                         mano_scene_t *item, size_t axis,
                                         const char *text, size_t text_size);

/// Commits the facing field, stored in radians.
void mano_scene_edit_page_apply_yaw(const mano_game_t *game,
                                    const mano_map_t *map_data,
                                    mano_scene_t *item, const char *text,
                                    size_t text_size);

/// Rebuilds the cached music labels when the track list or language changed.
const mano_label_list_t *
mano_scene_edit_page_cached_music_labels(mano_scene_state_t *view,
                                         const mano_map_t *map_data);

/// Draws the scene's own picture once the art is in VRAM.
void mano_scene_edit_page_draw_preview(const mano_game_t *game,
                                       const mano_frame_t *frame,
                                       const mano_scene_state_t *view,
                                       mano_rect_t box,
                                       const mano_scene_t *item);

/// Draws the music dropdown storing the picked track's id.
void mano_scene_edit_page_draw_music_row(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         const mano_scene_state_t *view,
                                         const mano_map_t *map_data,
                                         mano_scene_t *item, mano_rect_t area,
                                         float top,
                                         mano_panel_block_t *covered);

/// Draws the indoor echo switch, hidden unless the scene echoes.
void mano_scene_edit_page_draw_echo_row(const mano_game_t *game,
                                        const mano_frame_t *frame,
                                        const mano_map_t *map_data,
                                        mano_scene_t *item, mano_rect_t area,
                                        float top);

/// Draws the name field, committing on submit or focus loss.
void mano_scene_edit_page_draw_name_row(const mano_game_t *game,
                                        const mano_frame_t *frame,
                                        const mano_scene_state_t *view,
                                        mano_scene_t *item,
                                        const mano_map_t *map_data,
                                        mano_rect_t area, float top);

/// Draws the preview box, its upload and import buttons and caption row.
void mano_scene_edit_page_draw_image_section(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_scene_state_t *view, const mano_scene_t *item, mano_rect_t area,
    const mano_scene_edit_panel_boxes_t *layout, float origin,
    const mano_scene_edit_form_rows_t *rows, float content_w);

/// Draws the three position axes and the facing field.
void mano_scene_edit_page_draw_position_rows(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_scene_state_t *view, mano_scene_t *item,
    const mano_map_t *map_data, mano_rect_t area, float origin,
    const mano_scene_edit_form_rows_t *rows);

/// Resets the preview state when the editor moved to another scene.
void mano_scene_edit_page_sync_scene_switch(
    const mano_game_t *game, const mano_frame_t *frame,
    mano_scene_state_t *view, const mano_map_editor_state_t *editor,
    mano_scene_t *item);

/// Escape closes the dialog first, then focus, then menus, then the screen.
void mano_scene_edit_page_handle_scene_escape(const mano_game_t *game,
                                              const mano_frame_t *frame,
                                              mano_map_editor_state_t *editor,
                                              mano_scene_state_t *view,
                                              bool blocking);

#endif // MANO_GAME_UI_SCENE_EDIT_PAGE_H
