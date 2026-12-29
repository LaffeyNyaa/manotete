#ifndef MANO_GAME_RECORDING_RECORDER_ASSETS_H
#define MANO_GAME_RECORDING_RECORDER_ASSETS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/session.h"
#include "manotete/game/play/room_types.h"
#include "manotete/game/recording/event_types.h"
#include "manotete/game/recording/recorder_assets_types.h"

/// Initializes `assets` to empty owned values.
void mano_map_assets_init(mano_map_assets_t *assets);

/// Releases `assets` definition and copies; NULL is a no-op.
void mano_map_assets_destroy(mano_map_assets_t *assets);

/// Releases `assets` definition and copies; NULL is a no-op.
void mano_character_assets_destroy(mano_character_assets_t *assets);

/// The room state the session currently shows; the broadcast that produced it
/// arrived before the recorder existed, so it seeds the journal.
void mano_recorder_assets_initial_room_state(
    const mano_session_context_t *context, mano_recording_room_event_t *out);

/// Resolves the recorded view of the session's runtime map, every local asset
/// path replaced by its asset-relative destination.
/// @return True on success, false on allocation failure.
bool mano_recorder_assets_build_map_assets(
    const mano_session_context_t *context, mano_map_assets_t *out);

/// Resolves the recorded view of one loaded character; `owner` is the peer the
/// room reports for the character's resources.
/// @return True on success, false on allocation failure.
bool mano_recorder_assets_build_character_assets(
    const mano_session_context_t *context,
    const mano_play_character_t *character, uint32_t owner,
    mano_character_assets_t *out);

/// Copies one asset into `recording_directory`; runs on a worker and only
/// degrades a recording when the source is missing or unreadable.
void mano_recorder_assets_copy_asset(const char *recording_directory,
                                     size_t directory_size,
                                     const mano_asset_copy_t *copy);

#endif // MANO_GAME_RECORDING_RECORDER_ASSETS_H
