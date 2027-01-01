#ifndef MANO_GAME_UI_PLAY_ITEMS_ADMIN_H
#define MANO_GAME_UI_PLAY_ITEMS_ADMIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/item/item_types.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_layout_types.h"
#include "manotete/game/ui/play_view_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_play_room mano_play_room_t;
typedef struct mano_play_room_driver mano_play_room_driver_t;

/// Opens the editor on an empty item, rebuilding the location options from the
/// room's scenes, unique roles and connected players.
void mano_play_items_admin_open_add(mano_items_admin_state_t *state,
                                    const mano_game_t *game);

/// Opens the editor on an existing item, keeping its id and image.
void mano_play_items_admin_open_edit(mano_items_admin_state_t *state,
                                     const mano_game_t *game,
                                     const mano_item_definition_t *entry);

/// Asks for confirmation before removing `entry`.
void mano_play_items_admin_open_remove(mano_items_admin_state_t *state,
                                       const mano_item_definition_t *entry);

/// Drops the editor's draft and transient upload state.
void mano_play_items_admin_reset_editor(mano_items_admin_state_t *state);

/// The catalog file name of a prepared image, the last segment of its relative
/// name; borrowed from `rel`.
const char *mano_play_items_admin_image_file_name(const char *rel,
                                                  size_t *size);

mano_texture_id_t
mano_play_items_admin_item_texture(const mano_game_t *game,
                                   const mano_play_driver_t *driver,
                                   const mano_item_definition_t *entry);

bool mano_play_items_admin_draw_items_header(
    const mano_frame_t *frame, const mano_items_admin_state_t *state,
    mano_rect_t header, bool ready, mano_play_items_header_paint_t paint);

mano_play_items_row_action_t mano_play_items_admin_draw_items_row(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_play_driver_t *driver, const mano_play_room_t *room,
    const mano_item_definition_t *entry, size_t index, mano_rect_t box,
    bool ready, mano_play_items_row_paint_t paint);

void mano_play_items_admin_snapshot_image_sequence(
    mano_items_admin_state_t *state, const mano_game_t *game);

void mano_play_items_admin_build_location_options(
    mano_items_admin_state_t *state, const mano_game_t *game,
    const mano_item_definition_t *existing);

void mano_play_items_admin_draw_image_row(const mano_game_t *game,
                                          const mano_frame_t *frame,
                                          mano_items_admin_state_t *state,
                                          const mano_play_room_driver_t *driver,
                                          mano_row_boxes_t row, bool ready,
                                          float opacity);

void mano_play_items_admin_poll_image_result(
    mano_items_admin_state_t *state, const mano_play_room_driver_t *driver);

void mano_play_items_admin_poll_save_result(
    mano_items_admin_state_t *state, const mano_play_room_driver_t *driver);

/// Builds the item definition from the editor's draft; returns false when
/// validation failed and writes the localized error into the editor state.
bool mano_play_items_admin_build_definition(mano_items_admin_state_t *state);

/// Releases the strings and lists owned by the admin state.
void mano_play_items_admin_state_release(mano_items_admin_state_t *state);

#endif // MANO_GAME_UI_PLAY_ITEMS_ADMIN_H
