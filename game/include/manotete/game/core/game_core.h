#ifndef MANO_GAME_CORE_GAME_CORE_H
#define MANO_GAME_CORE_GAME_CORE_H

#include <stdbool.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/platform/app.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"

/// Internal setters used by `game_core.c` while `struct mano_game` stays
/// private to `game.c`.
void mano_game_set_app(mano_game_t *game, const mano_app_t *value);

void mano_game_set_gpu(mano_game_t *game, const mano_renderer_t *value);
void mano_game_set_ui(mano_game_t *game, const mano_context_t *value);
void mano_game_set_audio(mano_game_t *game, const mano_audio_t *value);
void mano_game_set_assets(mano_game_t *game, const mano_asset_cache_t *value);
void mano_game_set_tasks(mano_game_t *game, const mano_task_pool_t *value);
void mano_game_set_online_tasks(mano_game_t *game,
                                const mano_task_pool_t *value);
void mano_game_set_version(mano_game_t *game, const char *version);
void mano_game_set_recover_root(mano_game_t *game, const char *value);
char *mano_game_take_recover_root(mano_game_t *game);

/// Internal frame orchestration for `mano_game_t`; declared here so `game.c`
/// and `game_core.c` can share the lifecycle without exposing struct layout.
void mano_game_core_shutdown(mano_game_t *game);

bool mano_game_core_configure_runtime(mano_game_t *game,
                                      const mano_game_config_t *source);

bool mano_game_core_setup_saved_state(mano_game_t *game);

bool mano_game_core_start_services(mano_game_t *game,
                                   const mano_game_config_t *source);

void mano_game_core_apply_window_mode(mano_game_t *game);

void mano_game_core_handle_event(mano_game_t *game, const SDL_Event *event);
void mano_game_core_update(mano_game_t *game, const mano_app_frame_t *window);
void mano_game_core_draw(mano_game_t *game, const mano_app_frame_t *frame);

#endif // MANO_GAME_CORE_GAME_CORE_H
