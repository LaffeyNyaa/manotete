#ifndef MANO_GAME_NET_SESSION_LOAD_CHARACTER_H
#define MANO_GAME_NET_SESSION_LOAD_CHARACTER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/character_json_types.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room_types.h"

/// Applies parsed character.json fields to `player`, leaving omitted fields at
/// their current values.
void mano_session_apply_character_json(mano_play_player_t *player,
                                       const mano_character_json_t *parsed);

/// Applies parsed expressions and presets to `player`'s character.
void mano_session_apply_character_parts(mano_play_player_t *player,
                                        const mano_character_json_t *parsed);

/// Parses `text` as a character.json document and loads its assets.
/// @return OK when the character was loaded and ready for play.
mano_status_t mano_session_character_load(mano_session_t *session,
                                          mano_play_player_t *player,
                                          const char *text, size_t size);

/// Resolves every sprite, voice and preset voice path for `player` from the
/// resource catalog, updating its progress.
void mano_session_resolve_character(mano_session_t *session,
                                    mano_play_player_t *player);

#endif // MANO_GAME_NET_SESSION_LOAD_CHARACTER_H
