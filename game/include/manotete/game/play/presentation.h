#ifndef MANO_GAME_PLAY_PRESENTATION_H
#define MANO_GAME_PLAY_PRESENTATION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/play/room_types.h"

/// The name an utterance is attributed to: the loaded character name when it
/// is available, the wire character name otherwise.
/// @return OK and the owned display name, which the caller frees.
mano_text_result_t mano_play_player_name(const mano_play_player_t *speaker);

/// @return The RGB display colour of `speaker`.
void mano_play_player_color(const mano_play_player_t *speaker,
                            uint8_t out_color[3]);

/// The runtime name and colour follow the loaded character when its id still
/// matches the room's, so an edit shows up without a reload and a swapped
/// character never keeps a stale identity.
/// @return OK and the sanitized display name, which the caller frees.
mano_text_result_t mano_play_player_name_of(const mano_play_player_t *target);

/// @return The RGB colour the member's character carries.
void mano_play_player_color_of(const mano_play_player_t *target,
                               uint8_t out_color[3]);

/// Text as the room is allowed to hold it: repaired to valid UTF-8, stripped of
/// what renders as nothing or overrides direction, and bounded in total and per
/// line. Every writer of incoming text runs it once at the entry to the shared
/// room model.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @return OK and the sanitized text, which the caller frees; ERR_ALLOC.
mano_text_result_t mano_play_sanitize_room_text(const char *text,
                                                size_t text_size);

/// Whether a voice source in `source_scene` reaches a listener in
/// `listener_scene`; sounds in the listener's own scene always do, and an
/// unknown side is just as audible.
bool mano_play_audible(const mano_play_room_t *room, bool has_source_scene,
                       int32_t source_scene, bool has_listener_scene,
                       int32_t listener_scene);

#endif // MANO_GAME_PLAY_PRESENTATION_H
