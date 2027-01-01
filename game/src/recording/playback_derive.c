#include "manotete/game/recording/playback_derive.h"

#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include "manotete/engine/core/log.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/playback_source_loader.h"
#include "manotete/game/recording/recording_text.h"
#include "manotete/game/recording/replay_state.h"

void mano_replay_derive_result_destroy(mano_replay_derive_result_t *result) {
    if (result == NULL) {
        return;
    }

    free(result->error);
    free(result->detail);
    mano_replay_source_destroy(result->source);
    mano_manifest_destroy(&result->meta);
    mano_play_room_destroy(&result->room);
    free(result->voices);
    memset(result, 0, sizeof(*result));
}

void mano_replay_derive_result_list_destroy(
    mano_replay_derive_result_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t i = 0U; i < list->count; ++i) {
        mano_replay_derive_result_destroy(&list->items[i]);
    }

    free(list->items);
    memset(list, 0, sizeof(*list));
}

mano_replay_derive_sink_t *mano_replay_derive_sink_create(void) {
    mano_replay_derive_sink_t *sink = calloc(1U, sizeof(*sink));

    if (sink == NULL) {
        return NULL;
    }

    if (mtx_init(&sink->mutex, mtx_plain) != thrd_success) {
        free(sink);
        return NULL;
    }

    atomic_init(&sink->camera, MANO_REPLAY_CAMERA_NONE);
    return sink;
}

void mano_replay_derive_sink_destroy(mano_replay_derive_sink_t *sink) {
    if (sink == NULL) {
        return;
    }

    mano_replay_derive_result_list_destroy(&sink->results);
    mtx_destroy(&sink->mutex);
    free(sink);
}

void mano_replay_derive_sink_push(mano_replay_derive_sink_t *sink,
                                  mano_replay_derive_result_t *result) {
    if (sink == NULL || result == NULL) {
        mano_replay_derive_result_destroy(result);
        return;
    }

    (void)mtx_lock(&sink->mutex);

    if (sink->results.count == sink->results.capacity) {
        size_t next =
            sink->results.capacity == 0U ? 8U : sink->results.capacity * 2U;

        mano_replay_derive_result_t *items =
            realloc(sink->results.items, next * sizeof(*items));

        if (items != NULL) {
            sink->results.items = items;
            sink->results.capacity = next;
        }
    }

    if (sink->results.count < sink->results.capacity) {
        sink->results.items[sink->results.count++] = *result;
        memset(result, 0, sizeof(*result));
    }

    (void)mtx_unlock(&sink->mutex);
    mano_replay_derive_result_destroy(result);
}

void mano_replay_derive_sink_take(mano_replay_derive_sink_t *sink,
                                  mano_replay_derive_result_list_t *out) {
    if (sink == NULL || out == NULL) {
        return;
    }

    (void)mtx_lock(&sink->mutex);
    *out = sink->results;
    memset(&sink->results, 0, sizeof(sink->results));
    (void)mtx_unlock(&sink->mutex);
}

void mano_playback_derive_load(const mano_replay_derive_sink_t *sink,
                               const char *directory, size_t directory_size,
                               uint64_t history_revision_seed) {
    if (sink == NULL) {
        return;
    }

    mano_replay_derive_result_t *result = calloc(1U, sizeof(*result));

    if (result == NULL) {
        return;
    }

    result->initial = true;
    mano_manifest_init(&result->meta);
    mano_play_room_init(&result->room);

    mano_manifest_t loaded = {0};
    mano_manifest_init(&loaded);
    mano_replay_source_t *source = NULL;

    if (mano_playback_source_loader_read_manifest(directory, directory_size,
                                                  &loaded, result) &&
        mano_playback_source_loader_read_source(directory, directory_size,
                                                &loaded, result, &source)) {
        int camera = atomic_load(&sink->camera);

        mano_replay_position_t position = {
            .time_ms = 0U,
            .history_revision_seed = history_revision_seed,
        };

        mano_replay_state_derive_room(
            &result->room, source, camera != MANO_REPLAY_CAMERA_NONE, camera,
            loaded.voice_synthesis, &position, &result->cursor);

        result->voices = mano_replay_state_voices_at(
            source->events, source->event_count, 0U, &result->voice_count);

        result->source = source;
        result->meta = loaded;
        memset(&loaded, 0, sizeof(loaded));
        result->ok = true;
    } else {
        mano_manifest_destroy(&loaded);
        char *dir = malloc(directory_size + 1U);

        if (dir != NULL) {
            memcpy(dir, directory, directory_size);
            dir[directory_size] = '\0';

            mano_log_message_args(MANO_LOG_LEVEL_WARNING,
                                  "logRecordingLoadFailed", dir,
                                  result->detail != NULL ? result->detail : "");

            free(dir);
        }
    }

    mano_replay_derive_sink_push(sink, result);
}

void mano_playback_derive_derive(const mano_replay_derive_sink_t *sink,
                                 const mano_replay_source_t *source,
                                 const mano_derive_request_t *request) {
    if (sink == NULL || source == NULL || request == NULL) {
        return;
    }

    mano_replay_derive_result_t *result = calloc(1U, sizeof(*result));

    if (result == NULL) {
        return;
    }

    mano_play_room_init(&result->room);
    result->serial = request->serial;
    result->time_ms = request->position.time_ms;

    mano_replay_state_derive_room(
        &result->room, source, request->has_camera_scene, request->camera_scene,
        request->voice_synthesis, &request->position, &result->cursor);

    result->voices = mano_replay_state_voices_at(
        source->events, source->event_count, request->position.time_ms,
        &result->voice_count);

    result->ok = true;
    mano_replay_derive_sink_push(sink, result);
}

bool mano_playback_derive_has_music_events(const mano_replay_source_t *source) {
    if (source == NULL) {
        return false;
    }

    for (size_t i = 0U; i < source->event_count; ++i) {
        if (source->events[i].kind == MANO_EVENT_KIND_MUSIC) {
            return true;
        }
    }

    return false;
}

char *mano_playback_derive_compose_room_label(const mano_manifest_t *meta) {
    if (meta == NULL) {
        return NULL;
    }

    const char *room = meta->room_name != NULL ? meta->room_name : "";
    const char *map = meta->map_name != NULL ? meta->map_name : "";
    const char *name = meta->name != NULL ? meta->name : "";

    if (room[0] != '\0' && map[0] != '\0' && strcmp(room, map) != 0) {
        size_t size = strlen(room) + 3U + strlen(map);
        char *label = malloc(size + 1U);

        if (label != NULL) {
            memcpy(label, room, strlen(room));
            memcpy(label + strlen(room), " - ", 3U);
            memcpy(label + strlen(room) + 3U, map, strlen(map) + 1U);
        }

        return label;
    }

    const char *chosen = room[0] != '\0' ? room : (map[0] != '\0' ? map : name);
    return mano_recording_text_copy(chosen, strlen(chosen)).text;
}
