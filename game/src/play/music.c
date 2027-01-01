#include "manotete/game/play/music.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/media/audio.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/play/music_arbitrator.h"
#include "manotete/game/play/room_runtime.h"
#include "manotete/game/play/room_types.h"

typedef struct mano_play_selection {
    bool scene;
    bool loop;
} mano_play_selection_t;

typedef struct mano_play_track_facts {
    bool loop;
    bool failed;
    bool ended;
    bool advanced;
} mano_play_track_facts_t;

struct mano_play_music_director {
    mano_play_music_arbitrator_t *arbitrator;
    char *current_id;
    char *failed_id;
    bool has_current_index;
    size_t current_index;
    uint32_t current_global;
    uint32_t legacy_global;
    bool scene_track;
    bool looping;
};

static bool same_text(const char *left, const char *right) {
    if (left == NULL || right == NULL) {
        return left == right;
    }

    return strcmp(left, right) == 0;
}

static bool set_id(char **slot, const char *id) {
    return mano_play_set_text(slot, id, id != NULL ? strlen(id) : 0U) ==
           MANO_OK;
}

static void director_start(mano_play_music_director_t *director,
                           const mano_play_map_t *map, size_t index,
                           mano_play_selection_t flags, mano_audio_t *audio,
                           uint32_t global_index) {
    const mano_play_music_t *track = &map->musics.items[index];
    const char *path = track->path != NULL ? track->path : "";

    const mano_status_t status =
        mano_audio_play_music(audio, path, strlen(path), track->gain,
                              flags.loop, MANO_MUSIC_FADE_SECONDS);

    if (status != MANO_OK) {
        // A failed start does not own the output, and another director's
        // audible track must survive it: stopping here would fade that track
        // out and drop its token forever.
        if (mano_play_music_arbitrator_free_or_owned_by(director->arbitrator,
                                                        director)) {
            mano_audio_stop_music(audio, MANO_MUSIC_FADE_SECONDS);
            mano_play_music_arbitrator_release(director->arbitrator, director);
        }

        (void)set_id(&director->failed_id, track->id);
        director->current_id = NULL;
        director->has_current_index = false;
        director->current_global = MANO_NO_MUSIC_INDEX;
        director->scene_track = false;
        director->looping = false;
        return;
    }

    mano_play_music_arbitrator_claim(director->arbitrator, director);
    (void)set_id(&director->current_id, track->id);
    director->has_current_index = true;
    director->current_index = index;
    director->current_global = global_index;
    director->scene_track = flags.scene;
    director->looping = flags.loop;
}

static void director_hold(mano_play_music_director_t *director,
                          mano_audio_t *audio, mano_play_selection_t flags,
                          bool ended, uint32_t global_index) {
    director->current_global = global_index;
    director->scene_track = flags.scene;

    if (!flags.loop) {
        if (director->looping) {
            (void)mano_audio_set_music_loop(audio, false);
            director->looping = false;
        }

        return;
    }

    if (!director->looping || ended) {
        (void)mano_audio_set_music_loop(audio, true);
        director->looping = true;
    }
}

static void director_reset(mano_play_music_director_t *director) {
    free(director->current_id);
    director->current_id = NULL;
    director->has_current_index = false;
    director->current_global = MANO_NO_MUSIC_INDEX;
    director->scene_track = false;
    director->looping = false;
}

static void director_reset_all(mano_play_music_director_t *director) {
    director_reset(director);
    free(director->failed_id);
    director->failed_id = NULL;
    director->legacy_global = MANO_NO_MUSIC_INDEX;
}

static bool director_may_restart(const mano_play_music_director_t *director,
                                 mano_audio_t *audio) {
    return mano_play_music_arbitrator_free_or_owned_by(director->arbitrator,
                                                       director) &&
           !mano_audio_music_active(audio);
}

static void director_release(mano_play_music_director_t *director,
                             mano_audio_t *audio) {
    mano_play_music_arbitrator_release_music(director->arbitrator, audio,
                                             director);
}

static bool director_scene_track_handled(mano_play_music_director_t *director,
                                         const mano_play_map_t *map,
                                         bool has_scene_index,
                                         size_t scene_index, bool failed_now,
                                         bool ended, mano_audio_t *audio,
                                         uint32_t global_index) {
    const bool scene_ended = ended && !failed_now && director->scene_track;

    if (!has_scene_index || scene_ended) {
        return false;
    }

    const mano_play_music_t *track = &map->musics.items[scene_index];

    if (same_text(director->current_id, track->id)) {
        if (failed_now) {
            return false;
        }

        if (!ended && director_may_restart(director, audio)) {
            director_start(director, map, scene_index,
                           (mano_play_selection_t){true, true}, audio,
                           global_index);
        } else {
            director_hold(director, audio, (mano_play_selection_t){true, true},
                          ended, global_index);
        }

        return true;
    }

    if (same_text(track->id, director->failed_id)) {
        return false;
    }

    director_start(director, map, scene_index,
                   (mano_play_selection_t){true, true}, audio, global_index);

    return true;
}

static bool
director_playlist_position(const mano_play_music_director_t *director,
                           const mano_play_size_list_t *playlist,
                           uint32_t global_index, bool advance_at_end,
                           uint32_t *index, size_t *out_position) {
    if (global_index != MANO_NO_MUSIC_INDEX &&
        (size_t)global_index < playlist->count) {
        *out_position = (size_t)global_index;
        return true;
    }

    if (advance_at_end && director->legacy_global != MANO_NO_MUSIC_INDEX &&
        (size_t)director->legacy_global < playlist->count) {
        *index = director->legacy_global;
        *out_position = (size_t)director->legacy_global;
        return true;
    }

    return false;
}

static bool director_host_should_advance(
    const mano_play_music_director_t *director, const mano_play_map_t *map,
    const mano_play_size_list_t *playlist, size_t position,
    uint32_t global_index, bool ended, bool failed_now) {
    return !director->scene_track && ended && !failed_now &&
           director->current_global == global_index &&
           director->has_current_index &&
           director->current_index == playlist->items[position] &&
           same_text(director->current_id,
                     map->musics.items[playlist->items[position]].id);
}

static bool director_usable_track(const mano_play_music_director_t *director,
                                  const mano_play_map_t *map,
                                  size_t candidate) {
    return candidate < map->musics.count &&
           map->musics.items[candidate].path != NULL &&
           map->musics.items[candidate].path[0] != '\0' &&
           !same_text(map->musics.items[candidate].id, director->failed_id);
}

static bool director_desired_track(const mano_play_music_director_t *director,
                                   const mano_play_map_t *map,
                                   const mano_play_size_list_t *playlist,
                                   bool has_position, size_t position,
                                   uint32_t *index, size_t *out_track) {
    if (!has_position) {
        for (size_t ordinal = 0; ordinal < playlist->count; ++ordinal) {
            const size_t candidate = playlist->items[ordinal];

            if (director_usable_track(director, map, candidate)) {
                *index = (uint32_t)ordinal;
                *out_track = candidate;
                return true;
            }
        }

        return false;
    }

    if (director_usable_track(director, map, playlist->items[position])) {
        *out_track = playlist->items[position];
        return true;
    }

    for (size_t offset = 1; offset < playlist->count; ++offset) {
        const size_t ordinal = (position + offset) % playlist->count;

        if (director_usable_track(director, map, playlist->items[ordinal])) {
            *index = (uint32_t)ordinal;
            *out_track = playlist->items[ordinal];
            return true;
        }
    }

    return false;
}

static void director_apply_global_track(mano_play_music_director_t *director,
                                        const mano_play_map_t *map,
                                        size_t track,
                                        mano_play_track_facts_t facts,
                                        mano_audio_t *audio,
                                        uint32_t global_index) {
    const bool same =
        director->has_current_index && director->current_index == track &&
        same_text(director->current_id, map->musics.items[track].id);

    if (!same || facts.failed) {
        director_start(director, map, track,
                       (mano_play_selection_t){false, facts.loop}, audio,
                       global_index);

        return;
    }

    if (!facts.ended && !facts.advanced) {
        if (director_may_restart(director, audio)) {
            director_start(director, map, track,
                           (mano_play_selection_t){false, facts.loop}, audio,
                           global_index);

            return;
        }

        director_hold(director, audio,
                      (mano_play_selection_t){false, facts.loop}, false,
                      global_index);

        return;
    }

    if (facts.loop || facts.advanced) {
        director_hold(director, audio, (mano_play_selection_t){false, true},
                      true, global_index);

        return;
    }

    director_start(director, map, track, (mano_play_selection_t){false, false},
                   audio, global_index);
}

mano_play_music_director_t *
mano_play_music_director_create(mano_play_music_arbitrator_t *arbitrator) {
    if (arbitrator == NULL) {
        return NULL;
    }

    mano_play_music_director_t *director = calloc(1U, sizeof(*director));

    if (director == NULL) {
        return NULL;
    }

    director->arbitrator = arbitrator;
    director->current_global = MANO_NO_MUSIC_INDEX;
    director->legacy_global = MANO_NO_MUSIC_INDEX;
    return director;
}

void mano_play_music_director_destroy(mano_play_music_director_t *director) {
    if (director == NULL) {
        return;
    }

    mano_play_music_arbitrator_release(director->arbitrator, director);
    free(director->current_id);
    free(director->failed_id);
    free(director);
}

mano_play_music_update_result_t
mano_play_music_director_update(mano_play_music_director_t *director,
                                const mano_play_map_t *room_map, bool has_scene,
                                int scene, const mano_audio_t *audio,
                                uint32_t global_index, bool advance_at_end) {
    mano_play_music_update_result_t result = {
        .index = global_index,
        .advanced = false,
    };

    if (director == NULL || room_map == NULL || audio == NULL) {
        return result;
    }

    // The map editor's music preview owns the audible track; starting or
    // switching here would fade its track out behind the editor's back.
    if (!mano_play_music_arbitrator_free_or_owned_by(director->arbitrator,
                                                     director)) {
        return result;
    }

    const bool failed_now = mano_audio_music_failed(audio);
    const bool ended = mano_audio_music_ended(audio);

    if (failed_now && director->current_id != NULL) {
        (void)set_id(&director->failed_id, director->current_id);
    }

    bool has_scene_index = false;
    size_t scene_index = 0U;

    if (has_scene) {
        has_scene_index =
            mano_play_track_for_scene(room_map, true, scene, &scene_index);
    }

    if (director_scene_track_handled(director, room_map, has_scene_index,
                                     scene_index, failed_now, ended, audio,
                                     global_index)) {
        return result;
    }

    const mano_play_size_list_t playlist = mano_play_global_playlist(room_map);
    bool has_position = false;
    size_t position = 0U;

    if (director_playlist_position(director, &playlist, global_index,
                                   advance_at_end, &result.index, &position)) {
        has_position = true;
    }

    if (advance_at_end && has_position &&
        director_host_should_advance(director, room_map, &playlist, position,
                                     result.index, ended, failed_now)) {
        position = (position + 1U) % playlist.count;
        result.index = (uint32_t)position;
        result.advanced = true;
    }

    bool has_desired = false;
    size_t desired = 0U;

    if (has_position || advance_at_end) {
        has_desired =
            director_desired_track(director, room_map, &playlist, has_position,
                                   position, &result.index, &desired);
    }

    free(playlist.items);

    if (!has_desired) {
        if (director->current_id != NULL) {
            director_release(director, audio);
            director_reset(director);
        }

        return result;
    }

    if (advance_at_end && global_index == MANO_NO_MUSIC_INDEX) {
        director->legacy_global = result.index;
    }

    director_apply_global_track(director, room_map, desired,
                                (mano_play_track_facts_t){
                                    .loop = !advance_at_end,
                                    .failed = failed_now,
                                    .ended = ended,
                                    .advanced = result.advanced,
                                },
                                audio, result.index);

    return result;
}

void mano_play_music_director_stop(mano_play_music_director_t *director,
                                   const mano_audio_t *audio) {
    if (director == NULL) {
        return;
    }

    director_release(director, audio);
    director_reset_all(director);
}

mano_play_size_list_t
mano_play_global_playlist(const mano_play_map_t *room_map) {
    mano_play_size_list_t result = {0};

    if (room_map == NULL) {
        return result;
    }

    for (size_t index = 0; index < room_map->musics.count; ++index) {
        if (room_map->musics.items[index].global) {
            (void)mano_play_size_list_push(&result, index);
        }
    }

    return result;
}

bool mano_play_track_for_scene(const mano_play_map_t *room_map, bool has_scene,
                               int scene, size_t *out_index) {
    *out_index = 0U;

    if (room_map == NULL || !has_scene || scene < 0 ||
        (size_t)scene >= room_map->scenes.count) {
        return false;
    }

    const char *id = room_map->scenes.items[scene].music_id;

    if (id == NULL || id[0] == '\0') {
        return false;
    }

    for (size_t index = 0; index < room_map->musics.count; ++index) {
        const mano_play_music_t *music = &room_map->musics.items[index];

        if (same_text(music->id, id) && music->path != NULL &&
            music->path[0] != '\0') {
            *out_index = index;
            return true;
        }
    }

    return false;
}
