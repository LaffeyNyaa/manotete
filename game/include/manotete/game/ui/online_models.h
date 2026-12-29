#ifndef MANO_GAME_UI_ONLINE_MODELS_H
#define MANO_GAME_UI_ONLINE_MODELS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/core/text_list_types.h"

/// One online configuration stage.
typedef enum mano_online_stage {
    MANO_ONLINE_STAGE_TTS = 0,
    MANO_ONLINE_STAGE_MT,
    MANO_ONLINE_STAGE_BOTS
} mano_online_stage_t;

#define MANO_ONLINE_TTS_PROVIDER_COUNT 2U
#define MANO_ONLINE_MT_PROVIDER_COUNT 2U
#define MANO_ONLINE_BOTS_PROVIDER_COUNT 3U

extern const char *const
    mano_online_tts_provider_ids[MANO_ONLINE_TTS_PROVIDER_COUNT];

extern const char *const
    mano_online_mt_provider_ids[MANO_ONLINE_MT_PROVIDER_COUNT];

extern const char *const
    mano_online_bots_provider_ids[MANO_ONLINE_BOTS_PROVIDER_COUNT];

/// @return The dropdown position of `provider_id`, or 0 for unknown ids.
int mano_online_provider_index_of(mano_online_stage_t stage,
                                  const char *provider_id, size_t size);

/// @return Borrowed provider id at `index`, clamped to the stage's list.
const char *mano_online_provider_id_at(mano_online_stage_t stage, int index);

/// Collects the model ids of `stage` and its provider at `provider_index`.
/// Release the result with `mano_text_list_destroy`.
mano_text_list_t mano_online_model_ids(mano_online_stage_t stage,
                                       int provider_index);

/// @return The dropdown position of `model_id`, or 0 for unknown ids.
int mano_online_model_index_of(mano_online_stage_t stage, int provider_index,
                               const char *model_id, size_t size);

/// @return OK and an owned model id at `model_index`, caller frees.
mano_text_result_t mano_online_model_id_at(mano_online_stage_t stage,
                                           int provider_index, int model_index);

#endif // MANO_GAME_UI_ONLINE_MODELS_H
