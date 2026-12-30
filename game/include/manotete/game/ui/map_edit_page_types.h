#ifndef MANO_GAME_UI_MAP_EDIT_PAGE_TYPES_H
#define MANO_GAME_UI_MAP_EDIT_PAGE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_links.h"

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

#endif // MANO_GAME_UI_MAP_EDIT_PAGE_TYPES_H
