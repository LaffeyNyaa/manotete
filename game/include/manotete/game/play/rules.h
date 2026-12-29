#ifndef MANO_GAME_PLAY_RULES_H
#define MANO_GAME_PLAY_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/play/room_types.h"
#include "manotete/game/play/rules_types.h"

/// @return The scene of the local listener, setting `has_scene`, or false when
/// it stands in no scene.
bool mano_play_rules_current_scene(const mano_play_room_t *room,
                                   int32_t *out_scene);

/// Expression index of a player clamped to the available range.
uint32_t mano_play_rules_current_expression(const mano_play_player_t *target);

/// Sprite path of an expression, clamped to the available range. The result is
/// borrowed from the player's character data, or NULL when there is none.
const char *mano_play_rules_expression_path(const mano_play_player_t *target,
                                            uint32_t expression);

/// Whether the sprite drawn for one expression keeps humanoid full-height
/// framing. The expression's own flag decides; an out-of-range index reads the
/// entry the stage actually draws, and an empty list falls back to the legacy
/// character-level flag.
bool mano_play_rules_expression_humanoid(const mano_play_player_t *target,
                                         uint32_t expression);

/// Horizontal center of one standing sprite among `members`, whose slots run
/// from left to right. A lone sprite stands centered, a pair takes the closer
/// inner sides and a trio spreads wider.
float mano_play_rules_standing_x(const mano_play_standing_layout_t *group);

/// The standing slot a script actor's stored position takes among `members`
/// actors: the script stores a center as `0`, a left as `1` and a right as `2`,
/// while a pair has no center slot, so a stored center reads as its left side.
size_t
mano_play_rules_script_actor_slot(const mano_play_actor_placement_t *placement);

#endif // MANO_GAME_PLAY_RULES_H
