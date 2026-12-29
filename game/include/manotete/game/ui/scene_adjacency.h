#ifndef MANO_GAME_UI_SCENE_ADJACENCY_H
#define MANO_GAME_UI_SCENE_ADJACENCY_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/model_types.h"

typedef struct mano_map mano_map_t;

/// Owned list of scene indices that can still be linked to a scene.
typedef struct mano_scene_candidates {
    size_t *items;
    size_t count;
    size_t capacity;
} mano_scene_candidates_t;

/// Releases `list`'s owned indices.
void mano_scene_candidates_destroy(mano_scene_candidates_t *list);

/// Whether a scene other than `scene_index` can still be linked to it.
bool mano_scene_has_candidates(const mano_map_t *map_data, size_t scene_index);

/// Cheap signature of the only data the candidate list depends on.
/// @return OK and the owned signature text, which the caller frees.
mano_text_result_t mano_scene_candidate_signature(const mano_map_t *map_data,
                                                  size_t scene_index);

/// Collects the scenes that can still be linked to `scene_index`.
/// @return OK and the owned candidate indices.
int mano_scene_candidate_indices(const mano_map_t *map_data, size_t scene_index,
                                 mano_scene_candidates_t *out);

#endif // MANO_GAME_UI_SCENE_ADJACENCY_H
