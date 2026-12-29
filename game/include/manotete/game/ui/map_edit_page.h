#ifndef MANO_GAME_UI_MAP_EDIT_PAGE_H
#define MANO_GAME_UI_MAP_EDIT_PAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_links.h"

/// Largest background text a map holds; the editor buffer commits at most this
/// much minus one for the terminator.
#define MANO_MAP_BACKGROUND_CAPACITY 4096U

typedef struct mano_map_card_fade {
    mano_link_card_t place;
    mano_fade_t value;
} mano_map_card_fade_t;

typedef struct mano_map_line_fade {
    mano_link_segment_t shape;
    mano_fade_t value;
} mano_map_line_fade_t;

/// Per-visit view state of the map editor, allocated into
/// `mano_game_map_view_slot`.
struct mano_map_state {
    size_t synced_map;
    bool canvas_ready;
    mano_fade_t canvas_fade;

    bool *ghosts;
    size_t ghost_count;
    size_t ghost_capacity;

    mano_link_card_t *places;
    size_t place_count;
    size_t place_capacity;

    mano_map_card_fade_t *cards;
    size_t card_count;
    size_t card_capacity;

    mano_map_line_fade_t *lines;
    size_t line_count;
    size_t line_capacity;

    mano_text_buffer_t name;
    mano_text_buffer_t background;
    char *background_sync;
    char *background_edit_text;
    bool background_edited;

    uint64_t meta_hash;
    uint64_t floor_hash;
    bool meta_ready;
    bool floor_hash_valid;
    float *floors;
    size_t floor_count;
    size_t floor_capacity;

    bool spawn_open;
    bool floor_open;
    bool music_open;
    mano_fade_t context_menu;
    mano_fade_t delete_modal;
    mano_fade_t music_modal;
    mano_fade_t package_message_modal;
    char package_message_text[MANO_GAME_MESSAGE_CAPACITY];
};
typedef struct mano_map_state mano_map_state_t;
typedef struct mano_game mano_game_t;

/// Initializes an empty map view state.
void mano_map_state_init(mano_map_state_t *view);

/// Releases every buffer and owned array of `view`.
void mano_map_state_destroy(mano_map_state_t *view);

/// Measures the metadata column and canvas boxes for one frame.
mano_map_layout_t mano_map_edit_measure_layout(const mano_frame_t *frame);

/// Begins a reorder or press gesture on the canvas and reports whether a scene
/// card was pressed.
bool mano_map_edit_apply_canvas_input(mano_game_t *game, mano_frame_t *frame,
                                      mano_map_state_t *view,
                                      const mano_map_layout_t *layout,
                                      const mano_canvas_camera_t *camera,
                                      bool has_hovered, size_t hovered);

/// Advances the canvas and modal fades and reports whether input is blocked.
bool mano_map_edit_advance_modals(mano_game_t *game, mano_frame_t *frame,
                                  mano_map_state_t *view);

/// Handles Escape and the page header navigation.
void mano_map_edit_handle_escape(mano_game_t *game, mano_frame_t *frame,
                                 mano_map_state_t *view,
                                 mano_map_editor_state_t *editor,
                                 bool blocking);

#endif // MANO_GAME_UI_MAP_EDIT_PAGE_H
