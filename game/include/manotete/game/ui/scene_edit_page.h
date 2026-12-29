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

typedef struct mano_game mano_game_t;
typedef struct mano_map mano_map_t;
typedef struct mano_map_editor_state mano_map_editor_state_t;
typedef struct mano_scene mano_scene_t;
typedef struct mano_panel_block mano_panel_block_t;

/// Owned list of NUL-terminated labels kept while a dropdown stays open.
typedef struct mano_label_list {
    char **items;
    size_t count;
    size_t capacity;
} mano_label_list_t;

/// Releases `list` and every label it owns.
void mano_label_list_destroy(mano_label_list_t *list);

/// Appends an owned copy of `text` to `list`.
bool mano_label_list_push(mano_label_list_t *list, const char *text,
                          size_t size);

/// Copies `text` into `buffer`, keeping it NUL-terminated and reusable by the
/// text field widget, which may realloc it on later edits.
bool mano_ui_text_set(mano_text_buffer_t *buffer, const char *text,
                      size_t size);

/// Returns a malloced NUL-terminated copy of `text`, or NULL on failure.
char *mano_ui_text_duplicate(const char *text, size_t size);

/// View state of one scene editor visit. Allocated by the scene editor host
/// into `mano_game_scene_view_slot`.
struct mano_scene_state {
    size_t synced_scene;
    bool preview_ready;
    mano_fade_t preview_fade;
    mano_fade_t adjacent_modal;
    mano_reorder_list_view_t adjacent;
    bool adjacent_open;
    bool music_open;
    bool adjacent_dialog_open;

    /// Heap-owned edit buffers; the text field widget reallocs them in place.
    mano_text_buffer_t name;

    mano_text_buffer_t x;
    mano_text_buffer_t y;
    mano_text_buffer_t z;
    mano_text_buffer_t yaw;

    /// Cached music dropdown labels and the key they were built for.
    mano_label_list_t music_labels;

    uint64_t music_labels_key;
};
typedef struct mano_scene_state mano_scene_state_t;

/// Initializes an empty scene view state.
void mano_scene_state_init(mano_scene_state_t *view);

/// Releases every buffer and label owned by `view`.
void mano_scene_state_destroy(mano_scene_state_t *view);

/// Copies the stored scene into the text buffers backing the fields.
void mano_scene_edit_page_sync_fields(mano_scene_state_t *view,
                                      const mano_scene_t *item);

/// Commits one position axis once the field settles.
void mano_scene_edit_page_apply_position(mano_game_t *game,
                                         mano_map_t *map_data,
                                         mano_scene_t *item, size_t axis,
                                         const char *text, size_t text_size);

/// Commits the facing field, stored in radians.
void mano_scene_edit_page_apply_yaw(mano_game_t *game, mano_map_t *map_data,
                                    mano_scene_t *item, const char *text,
                                    size_t text_size);

/// Rebuilds the cached music labels when the track list or language changed.
const mano_label_list_t *
mano_scene_edit_page_cached_music_labels(mano_scene_state_t *view,
                                         const mano_map_t *map_data);

/// Draws the scene's own picture once the art is in VRAM.
void mano_scene_edit_page_draw_preview(mano_game_t *game, mano_frame_t *frame,
                                       mano_scene_state_t *view,
                                       mano_rect_t box,
                                       const mano_scene_t *item);

/// Draws the music dropdown storing the picked track's id.
void mano_scene_edit_page_draw_music_row(mano_game_t *game, mano_frame_t *frame,
                                         mano_scene_state_t *view,
                                         mano_map_t *map_data,
                                         mano_scene_t *item, mano_rect_t area,
                                         float top,
                                         mano_panel_block_t *covered);

/// Draws the indoor echo switch, hidden unless the scene echoes.
void mano_scene_edit_page_draw_echo_row(mano_game_t *game, mano_frame_t *frame,
                                        mano_map_t *map_data,
                                        mano_scene_t *item, mano_rect_t area,
                                        float top);

/// Draws the name field, committing on submit or focus loss.
void mano_scene_edit_page_draw_name_row(mano_game_t *game, mano_frame_t *frame,
                                        mano_scene_state_t *view,
                                        mano_scene_t *item,
                                        mano_map_t *map_data, mano_rect_t area,
                                        float top);

/// Draws the preview box, its upload and import buttons and caption row.
void mano_scene_edit_page_draw_image_section(
    mano_game_t *game, mano_frame_t *frame, mano_scene_state_t *view,
    const mano_scene_t *item, mano_rect_t area,
    const mano_scene_edit_panel_boxes_t *layout, float origin,
    const mano_scene_edit_form_rows_t *rows, float content_w);

/// Draws the three position axes and the facing field.
void mano_scene_edit_page_draw_position_rows(
    mano_game_t *game, mano_frame_t *frame, mano_scene_state_t *view,
    mano_scene_t *item, mano_map_t *map_data, mano_rect_t area, float origin,
    const mano_scene_edit_form_rows_t *rows);

/// Resets the preview state when the editor moved to another scene.
void mano_scene_edit_page_sync_scene_switch(
    mano_game_t *game, mano_frame_t *frame, mano_scene_state_t *view,
    const mano_map_editor_state_t *editor, mano_scene_t *item);

/// Escape closes the dialog first, then focus, then menus, then the screen.
void mano_scene_edit_page_handle_scene_escape(mano_game_t *game,
                                              mano_frame_t *frame,
                                              mano_map_editor_state_t *editor,
                                              mano_scene_state_t *view,
                                              bool blocking);

#endif // MANO_GAME_UI_SCENE_EDIT_PAGE_H
