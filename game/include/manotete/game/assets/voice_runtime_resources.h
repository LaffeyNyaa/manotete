#ifndef MANO_GAME_ASSETS_VOICE_RUNTIME_RESOURCES_H
#define MANO_GAME_ASSETS_VOICE_RUNTIME_RESOURCES_H

#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/assets/voice_types.h"

/// Shared ownership helpers split out of voice_runtime.c to keep the runtime
/// below the file size limit.
char *mano_asset_voice_copy_text(const char *text, size_t size);

void mano_asset_voice_online_config_destroy(
    mano_asset_voice_online_config_t *config);

mano_status_t mano_asset_voice_online_config_copy(
    mano_asset_voice_online_config_t *out,
    const mano_asset_voice_online_config_t *source);

#endif // MANO_GAME_ASSETS_VOICE_RUNTIME_RESOURCES_H
