#ifndef MANO_GAME_PLAY_LAYERS_H
#define MANO_GAME_PLAY_LAYERS_H

#include <stddef.h>

#include "manotete/game/play/layers_types.h"

/// Every switchable layer of the play screen, in registration order.
#define MANO_PLAY_LAYER_RULE_COUNT 22U

extern const mano_play_layer_rule_t
    MANO_PLAY_LAYER_RULES[MANO_PLAY_LAYER_RULE_COUNT];

/// @return True when `rule`'s layer is open.
bool mano_play_layer_open(const mano_play_view_t *state,
                          const mano_play_layer_rule_t *rule);

/// @return True when `rule`'s layer is open or still visible while its fade
/// runs out.
bool mano_play_layer_visible(const mano_play_view_t *state,
                             const mano_play_layer_rule_t *rule);

/// @return True when any layer is open.
bool mano_play_any_layer_open(const mano_play_view_t *state);

/// @return True when any layer of `kind` is open.
bool mano_play_any_layer_open_of_kind(const mano_play_view_t *state,
                                      mano_play_layer_kind_t kind);

/// @return True when any layer is open or still visible while its fade runs
/// out.
bool mano_play_any_layer_visible(const mano_play_view_t *state);

#endif // MANO_GAME_PLAY_LAYERS_H
