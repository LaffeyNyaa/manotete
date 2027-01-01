#ifndef MANO_GAME_PLAY_MUSIC_H
#define MANO_GAME_PLAY_MUSIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/media/audio.h"
#include "manotete/game/play/music_types.h"
#include "manotete/game/play/room_types.h"

typedef struct mano_play_music_arbitrator mano_play_music_arbitrator_t;
typedef struct mano_play_music_director mano_play_music_director_t;

/// Creates a director using `arbitrator` for per-game ownership of the audible
/// track; release it with `mano_play_music_director_destroy`.
/// @return The new handle, or NULL when it cannot be allocated.
mano_play_music_director_t *
mano_play_music_director_create(mano_play_music_arbitrator_t *arbitrator);

/// Releases ownership of the audible track, then frees `director`; NULL is a
/// no-op.
void mano_play_music_director_destroy(mano_play_music_director_t *director);

/// Reconciles the scene and the authoritative global index with playback.
/// `scene` may be empty; `advance_at_end` is set only where this machine owns
/// the playlist sequence. An unchanged selection keeps its progress instead of
/// restarting, and every start, stop and switch fades.
mano_play_music_update_result_t
mano_play_music_director_update(mano_play_music_director_t *director,
                                const mano_play_map_t *room_map, bool has_scene,
                                int scene, const mano_audio_t *audio,
                                uint32_t global_index, bool advance_at_end);

/// Stops playback, e.g. when the session closes. A director that another one
/// already replaced at the audio output leaves it alone.
void mano_play_music_director_stop(mano_play_music_director_t *director,
                                   const mano_audio_t *audio);

/// @return The global playlist in map order, which the caller frees with
/// `free`.
mano_play_size_list_t
mano_play_global_playlist(const mano_play_map_t *room_map);

/// Resolves the track the scene points at, setting `has_index` and `out_index`;
/// false when the scene has no music or the index falls outside the map.
bool mano_play_track_for_scene(const mano_play_map_t *room_map, bool has_scene,
                               int scene, size_t *out_index);

#endif // MANO_GAME_PLAY_MUSIC_H
