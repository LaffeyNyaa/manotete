#ifndef MANO_GAME_RECORDING_PLAYBACK_SOURCE_LOADER_H
#define MANO_GAME_RECORDING_PLAYBACK_SOURCE_LOADER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/recording/manifest_types.h"
#include "manotete/game/recording/playback_derive_types.h"
#include "manotete/game/recording/replay_state_types.h"

/// Reads what a playback load needs before it can derive a room: the manifest
/// first, then the recording's replay source, filling in the localized failure
/// text and its detail when either cannot be used.

/// @return True when the manifest is readable and its protocol version is not
/// newer than this build's.
bool mano_playback_source_loader_read_manifest(
    const char *directory, size_t directory_size, const mano_manifest_t *loaded,
    mano_replay_derive_result_t *result);

/// @return True when the source is ready to derive a room from; takes ownership
/// of `out_source` on success.
bool mano_playback_source_loader_read_source(
    const char *directory, size_t directory_size, const mano_manifest_t *loaded,
    mano_replay_derive_result_t *result, mano_replay_source_t **out_source);

#endif // MANO_GAME_RECORDING_PLAYBACK_SOURCE_LOADER_H
