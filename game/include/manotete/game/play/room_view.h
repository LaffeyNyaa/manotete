#ifndef MANO_GAME_PLAY_ROOM_VIEW_H
#define MANO_GAME_PLAY_ROOM_VIEW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/play/room_types.h"

/// The live room state owned by a network session. It wraps the shared room
/// model so that room data and its queries stay outside the session's
/// inheritance chain and can be handed to the play screen directly.
typedef struct mano_play_room_view mano_play_room_view_t;

/// Creates a view holding an empty room; release it with
/// `mano_play_room_view_destroy`.
/// @return The new handle, or NULL when it cannot be allocated.
mano_play_room_view_t *mano_play_room_view_create(void);

/// Releases the view and the room it owns; NULL is a no-op.
void mano_play_room_view_destroy(mano_play_room_view_t *view);

/// @return The mutable shared room model, borrowed for the lifetime of `view`.
mano_play_room_t *mano_play_room_view_data(mano_play_room_view_t *view);

/// @return The shared room model, borrowed for the lifetime of `view`.
const mano_play_room_t *
mano_play_room_view_data_const(const mano_play_room_view_t *view);

mano_play_player_t *
mano_play_room_view_player_by_id(mano_play_room_view_t *view, uint32_t id);

const mano_play_player_t *
mano_play_room_view_player_by_id_const(const mano_play_room_view_t *view,
                                       uint32_t id);

mano_play_player_t *mano_play_room_view_self(mano_play_room_view_t *view);

const mano_play_player_t *
mano_play_room_view_self_const(const mano_play_room_view_t *view);

bool mano_play_room_view_current_scene(const mano_play_room_view_t *view,
                                       int32_t *out_scene);

uint32_t mano_play_room_view_people_count(const mano_play_room_view_t *view);

mano_text_result_t
mano_play_room_view_scene_image(const mano_play_room_view_t *view,
                                bool has_scene, int scene_index);

size_t mano_play_room_view_group_size(const mano_play_room_view_t *view,
                                      uint32_t key);

uint32_t
mano_play_room_view_cooldown_remaining(const mano_play_room_view_t *view,
                                       uint64_t now_ms);

#endif // MANO_GAME_PLAY_ROOM_VIEW_H
