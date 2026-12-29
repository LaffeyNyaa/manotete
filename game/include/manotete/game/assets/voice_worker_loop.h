#ifndef MANO_GAME_ASSETS_VOICE_WORKER_LOOP_H
#define MANO_GAME_ASSETS_VOICE_WORKER_LOOP_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/assets/voice_runtime.h"

/// @return Whether `path` already has a usable clone.
bool mano_asset_voice_worker_loop_holds(
    const mano_asset_voice_runtime_t *runtime, const char *path,
    size_t path_size);

/// Loads the local translation model, then reports readiness and wakes waiters.
void mano_asset_voice_worker_loop_run_loader(
    mano_asset_voice_runtime_t *runtime);

/// Runs requests and preparations until the runtime stops.
void mano_asset_voice_worker_loop_run_worker(
    mano_asset_voice_runtime_t *runtime);

#endif // MANO_GAME_ASSETS_VOICE_WORKER_LOOP_H
