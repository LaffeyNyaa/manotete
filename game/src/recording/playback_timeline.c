#include "manotete/game/recording/playback_timeline.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/play/presentation.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/playback_output.h"

#define MANO_REPLAY_VOICE_PRELOAD_MS 2000ULL

typedef struct mano_timeline_ready {
    size_t event;
    mano_clip_t *clip;
} mano_timeline_ready_t;

typedef struct mano_timeline_entry {
    size_t event;
    uint64_t end_ms;
} mano_timeline_entry_t;

struct mano_playback_timeline {
    mano_task_pool_t *workers;
    mano_audio_t *audio;
    char *directory;
    mano_voice_decode_sink_t *sink;
    const void *owner;
    const mano_replay_source_t *source;
    size_t *schedule;
    size_t schedule_count;
    size_t preload_cursor;
    size_t start_cursor;
    uint64_t epoch;
    size_t seek_decodes;
    mano_timeline_ready_t *ready;
    size_t ready_count;
    size_t ready_capacity;
    size_t *due;
    size_t due_count;
    size_t due_capacity;
    size_t *pending;
    size_t pending_count;
    size_t pending_capacity;
    mano_timeline_entry_t *voice_ends;
    size_t voice_end_count;
    size_t voice_end_capacity;
};

static bool timeline_add_size(size_t **items, size_t *count, size_t *capacity,
                              size_t value) {
    for (size_t i = 0U; i < *count; ++i) {
        if ((*items)[i] == value) {
            return true;
        }
    }

    if (*count == *capacity) {
        size_t next = *capacity == 0U ? 8U : *capacity * 2U;
        size_t *block = realloc(*items, next * sizeof(*block));

        if (block == NULL) {
            return false;
        }

        *items = block;
        *capacity = next;
    }

    (*items)[(*count)++] = value;
    return true;
}

static bool timeline_remove_size(size_t *items, size_t *count, size_t value) {
    for (size_t i = 0U; i < *count; ++i) {
        if (items[i] == value) {
            memmove(&items[i], &items[i + 1U],
                    (*count - i - 1U) * sizeof(*items));

            --(*count);
            return true;
        }
    }

    return false;
}

static bool timeline_contains_size(const size_t *items, size_t count,
                                   size_t value) {
    for (size_t i = 0U; i < count; ++i) {
        if (items[i] == value) {
            return true;
        }
    }

    return false;
}

static void timeline_clear(mano_playback_timeline_t *timeline) {
    ++timeline->epoch;

    for (size_t i = 0U; i < timeline->ready_count; ++i) {
        mano_clip_destroy(timeline->ready[i].clip);
    }

    timeline->ready_count = 0U;
    timeline->due_count = 0U;
    timeline->pending_count = 0U;
    timeline->voice_end_count = 0U;
    timeline->seek_decodes = 0U;
}

static uint64_t timeline_start_of(const mano_playback_timeline_t *timeline,
                                  size_t event_index) {
    return timeline->source->events[event_index].voice.start_ms;
}

static uint64_t timeline_voice_offset(const mano_recording_voice_event_t *voice,
                                      uint64_t time_ms) {
    if (time_ms <= voice->start_ms) {
        return 0U;
    }

    uint64_t offset = time_ms - voice->start_ms;
    return offset < voice->duration_ms ? offset : voice->duration_ms;
}

static bool timeline_submit(mano_playback_timeline_t *timeline, size_t event,
                            const char *path, size_t path_size, bool for_seek,
                            uint64_t offset_ms) {
    if (!mano_playback_decode_submit(timeline->sink, timeline->workers, event,
                                     timeline->epoch, path, path_size, for_seek,
                                     offset_ms, false, 0U)) {
        return false;
    }

    if (for_seek) {
        ++timeline->seek_decodes;
    } else {
        (void)timeline_add_size(&timeline->pending, &timeline->pending_count,
                                &timeline->pending_capacity, event);
    }

    return true;
}

static void timeline_start_clip(const mano_playback_timeline_t *timeline,
                                const mano_play_room_t *room, size_t event,
                                const mano_clip_t *clip, uint64_t offset_ms) {
    const mano_recording_event_t *value = &timeline->source->events[event];

    if (value->kind == MANO_EVENT_KIND_VOICE) {
        mano_playback_output_append_timeline_voice(timeline->audio, room,
                                                   &value->voice, clip,
                                                   offset_ms, timeline->owner);
    }
}

static void timeline_preload(mano_playback_timeline_t *timeline,
                             const mano_play_room_t *room, size_t event) {
    if (timeline_contains_size(timeline->due, timeline->due_count, event) ||
        timeline_contains_size(timeline->pending, timeline->pending_count,
                               event)) {
        return;
    }

    for (size_t i = 0U; i < timeline->ready_count; ++i) {
        if (timeline->ready[i].event == event) {
            return;
        }
    }

    const mano_recording_voice_event_t *voice =
        &timeline->source->events[event].voice;

    if (!mano_play_audible(room, voice->has_scene, voice->scene,
                           room->has_listener_scene, room->listener_scene)) {
        return;
    }

    if (voice->file == NULL) {
        return;
    }

    mano_text_result_t path = mano_definition_voice_path(
        timeline->directory, strlen(timeline->directory), voice->file,
        strlen(voice->file));

    if (path.status != MANO_OK) {
        return;
    }

    if (mano_voice_clip_cache_find(mano_voice_decode_sink_cache(timeline->sink),
                                   path.text, strlen(path.text)) == NULL) {
        (void)timeline_submit(timeline, event, path.text, strlen(path.text),
                              false, 0U);
    }

    free(path.text);
}

static void timeline_start_voice(mano_playback_timeline_t *timeline,
                                 const mano_play_room_t *room, size_t event,
                                 uint64_t time_ms) {
    const mano_recording_voice_event_t *voice =
        &timeline->source->events[event].voice;

    if (!mano_play_audible(room, voice->has_scene, voice->scene,
                           room->has_listener_scene, room->listener_scene)) {
        return;
    }

    uint64_t offset = timeline_voice_offset(voice, time_ms);

    if (offset >= voice->duration_ms) {
        return;
    }

    if (timeline->voice_end_count == timeline->voice_end_capacity) {
        size_t next = timeline->voice_end_capacity == 0U
                          ? 8U
                          : timeline->voice_end_capacity * 2U;

        mano_timeline_entry_t *ends =
            realloc(timeline->voice_ends, next * sizeof(*ends));

        if (ends == NULL) {
            return;
        }

        timeline->voice_ends = ends;
        timeline->voice_end_capacity = next;
    }

    timeline->voice_ends[timeline->voice_end_count].event = event;

    timeline->voice_ends[timeline->voice_end_count].end_ms =
        voice->start_ms + voice->duration_ms;

    ++timeline->voice_end_count;

    for (size_t i = 0U; i < timeline->ready_count; ++i) {
        if (timeline->ready[i].event == event) {
            mano_clip_t *clip = timeline->ready[i].clip;

            memmove(&timeline->ready[i], &timeline->ready[i + 1U],
                    (timeline->ready_count - i - 1U) *
                        sizeof(*timeline->ready));

            --timeline->ready_count;
            timeline_start_clip(timeline, room, event, clip, offset);
            mano_clip_destroy(clip);
            return;
        }
    }

    if (voice->file == NULL) {
        return;
    }

    mano_text_result_t path = mano_definition_voice_path(
        timeline->directory, strlen(timeline->directory), voice->file,
        strlen(voice->file));

    if (path.status != MANO_OK) {
        return;
    }

    const mano_clip_t *cached =
        mano_voice_clip_cache_find(mano_voice_decode_sink_cache(timeline->sink),
                                   path.text, strlen(path.text));

    if (cached != NULL) {
        timeline_start_clip(timeline, room, event, cached, offset);
        free(path.text);
        return;
    }

    bool queued = timeline_contains_size(timeline->pending,
                                         timeline->pending_count, event) ||
                  timeline_submit(timeline, event, path.text, strlen(path.text),
                                  false, 0U);

    if (queued) {
        (void)timeline_add_size(&timeline->due, &timeline->due_count,
                                &timeline->due_capacity, event);
    }

    free(path.text);
}

static void timeline_reset_cursors(mano_playback_timeline_t *timeline,
                                   uint64_t time_ms) {
    size_t cursor = 0U;

    while (cursor < timeline->schedule_count &&
           timeline_start_of(timeline, timeline->schedule[cursor]) <= time_ms) {
        ++cursor;
    }

    timeline->preload_cursor = cursor;
    timeline->start_cursor = cursor;
}

mano_playback_timeline_t *mano_playback_timeline_create(
    mano_task_pool_t *workers, mano_audio_t *audio, const char *directory,
    size_t directory_size, mano_voice_decode_sink_t *sink, const void *owner) {
    if (workers == NULL || sink == NULL) {
        return NULL;
    }

    mano_playback_timeline_t *timeline = calloc(1U, sizeof(*timeline));

    if (timeline == NULL) {
        return NULL;
    }

    timeline->workers = workers;
    timeline->audio = audio;
    timeline->sink = sink;
    timeline->owner = owner;
    timeline->directory = malloc(directory_size + 1U);

    if (timeline->directory == NULL) {
        free(timeline);
        return NULL;
    }

    memcpy(timeline->directory, directory, directory_size);
    timeline->directory[directory_size] = '\0';
    return timeline;
}

void mano_playback_timeline_destroy(mano_playback_timeline_t *timeline) {
    if (timeline == NULL) {
        return;
    }

    timeline_clear(timeline);
    free(timeline->ready);
    free(timeline->due);
    free(timeline->pending);
    free(timeline->voice_ends);
    free(timeline->schedule);
    free(timeline->directory);
    free(timeline);
}

void mano_playback_timeline_attach(mano_playback_timeline_t *timeline,
                                   const mano_replay_source_t *source) {
    if (timeline == NULL) {
        return;
    }

    timeline_clear(timeline);
    free(timeline->schedule);
    timeline->schedule = NULL;
    timeline->schedule_count = 0U;
    timeline->preload_cursor = 0U;
    timeline->start_cursor = 0U;
    timeline->source = source;

    if (source == NULL || source->voice_schedule_count == 0U) {
        return;
    }

    timeline->schedule =
        malloc(source->voice_schedule_count * sizeof(*timeline->schedule));

    if (timeline->schedule != NULL) {
        timeline->schedule_count = source->voice_schedule_count;

        memcpy(timeline->schedule, source->voice_schedule,
               source->voice_schedule_count * sizeof(*timeline->schedule));
    }
}

void mano_playback_timeline_prepare(mano_playback_timeline_t *timeline,
                                    const mano_play_room_t *room,
                                    uint64_t time_ms) {
    if (timeline == NULL || timeline->source == NULL) {
        return;
    }

    const uint64_t limit = time_ms + MANO_REPLAY_VOICE_PRELOAD_MS;

    while (timeline->preload_cursor < timeline->schedule_count &&
           timeline_start_of(timeline,
                             timeline->schedule[timeline->preload_cursor]) <=
               limit) {
        timeline_preload(timeline, room,
                         timeline->schedule[timeline->preload_cursor]);

        ++timeline->preload_cursor;
    }
}

bool mano_playback_timeline_preparing(
    const mano_playback_timeline_t *timeline) {
    return timeline != NULL &&
           (timeline->seek_decodes > 0U || timeline->pending_count > 0U);
}

void mano_playback_timeline_update(mano_playback_timeline_t *timeline,
                                   const mano_play_room_t *room,
                                   uint64_t time_ms) {
    if (timeline == NULL || timeline->source == NULL) {
        return;
    }

    uint64_t limit = time_ms + MANO_REPLAY_VOICE_PRELOAD_MS;

    while (timeline->preload_cursor < timeline->schedule_count &&
           timeline_start_of(timeline,
                             timeline->schedule[timeline->preload_cursor]) <=
               limit) {
        timeline_preload(timeline, room,
                         timeline->schedule[timeline->preload_cursor]);

        ++timeline->preload_cursor;
    }

    while (timeline->start_cursor < timeline->schedule_count &&
           timeline_start_of(timeline,
                             timeline->schedule[timeline->start_cursor]) <=
               time_ms) {
        timeline_start_voice(timeline, room,
                             timeline->schedule[timeline->start_cursor],
                             time_ms);

        ++timeline->start_cursor;
    }

    size_t kept = 0U;

    for (size_t i = 0U; i < timeline->voice_end_count; ++i) {
        if (timeline->voice_ends[i].end_ms > time_ms) {
            timeline->voice_ends[kept++] = timeline->voice_ends[i];
        }
    }

    timeline->voice_end_count = kept;
}

void mano_playback_timeline_resume(mano_playback_timeline_t *timeline,
                                   const mano_play_room_t *room,
                                   uint64_t time_ms, const size_t *voices,
                                   size_t voice_count) {
    if (timeline == NULL || timeline->source == NULL) {
        return;
    }

    timeline_reset_cursors(timeline, time_ms);

    for (size_t i = 0U; i < voice_count; ++i) {
        size_t event = voices[i];

        if (event >= timeline->source->event_count) {
            continue;
        }

        const mano_recording_event_t *value = &timeline->source->events[event];

        if (value->kind != MANO_EVENT_KIND_VOICE ||
            value->voice.duration_ms == 0U || value->voice.file == NULL) {
            continue;
        }

        uint64_t offset = timeline_voice_offset(&value->voice, time_ms);

        if (offset >= value->voice.duration_ms ||
            !mano_play_audible(room, value->voice.has_scene, value->voice.scene,
                               room->has_listener_scene,
                               room->listener_scene)) {
            continue;
        }

        if (timeline->voice_end_count == timeline->voice_end_capacity) {
            size_t next = timeline->voice_end_capacity == 0U
                              ? 8U
                              : timeline->voice_end_capacity * 2U;

            mano_timeline_entry_t *ends =
                realloc(timeline->voice_ends, next * sizeof(*ends));

            if (ends == NULL) {
                continue;
            }

            timeline->voice_ends = ends;
            timeline->voice_end_capacity = next;
        }

        timeline->voice_ends[timeline->voice_end_count].event = event;

        timeline->voice_ends[timeline->voice_end_count].end_ms =
            value->voice.start_ms + value->voice.duration_ms;

        ++timeline->voice_end_count;

        mano_text_result_t path = mano_definition_voice_path(
            timeline->directory, strlen(timeline->directory), value->voice.file,
            strlen(value->voice.file));

        if (path.status != MANO_OK) {
            continue;
        }

        const mano_clip_t *cached = mano_voice_clip_cache_find(
            mano_voice_decode_sink_cache(timeline->sink), path.text,
            strlen(path.text));

        if (cached != NULL) {
            timeline_start_clip(timeline, room, event, cached, offset);
        } else {
            (void)timeline_submit(timeline, event, path.text, strlen(path.text),
                                  true, offset);
        }

        free(path.text);
    }
}

void mano_playback_timeline_accept(mano_playback_timeline_t *timeline,
                                   const mano_voice_decode_result_t *result,
                                   const mano_play_room_t *room,
                                   uint64_t time_ms) {
    if (timeline == NULL || result == NULL || timeline->source == NULL) {
        return;
    }

    if (result->for_seek) {
        if (result->epoch != timeline->epoch) {
            return;
        }

        if (timeline->seek_decodes > 0U) {
            --timeline->seek_decodes;
        }

        if (result->ok && result->clip != NULL &&
            result->event < timeline->source->event_count &&
            timeline->source->events[result->event].kind ==
                MANO_EVENT_KIND_VOICE) {
            timeline_start_clip(timeline, room, result->event, result->clip,
                                0U);
        }

        return;
    }

    timeline_remove_size(timeline->pending, &timeline->pending_count,
                         result->event);

    if (result->epoch != timeline->epoch) {
        return;
    }

    bool due = timeline_remove_size(timeline->due, &timeline->due_count,
                                    result->event);

    if (!result->ok || result->clip == NULL ||
        result->event >= timeline->source->event_count) {
        return;
    }

    if (!due) {
        if (timeline->ready_count == timeline->ready_capacity) {
            size_t next = timeline->ready_capacity == 0U
                              ? 8U
                              : timeline->ready_capacity * 2U;

            mano_timeline_ready_t *ready =
                realloc(timeline->ready, next * sizeof(*ready));

            if (ready == NULL) {
                return;
            }

            timeline->ready = ready;
            timeline->ready_capacity = next;
        }

        if (mano_clip_create_copy(
                mano_clip_const_samples(result->clip),
                mano_clip_sample_count(result->clip),
                mano_clip_sample_rate(result->clip),
                &timeline->ready[timeline->ready_count].clip) == MANO_OK) {
            timeline->ready[timeline->ready_count++].event = result->event;
        }

        return;
    }

    const mano_recording_event_t *value =
        &timeline->source->events[result->event];

    if (value->kind != MANO_EVENT_KIND_VOICE) {
        return;
    }

    uint64_t offset = timeline_voice_offset(&value->voice, time_ms);

    if (offset < value->voice.duration_ms) {
        timeline_start_clip(timeline, room, result->event, result->clip,
                            offset);
    }
}

void mano_playback_timeline_stop(mano_playback_timeline_t *timeline) {
    if (timeline != NULL) {
        timeline_clear(timeline);
    }
}

bool mano_playback_timeline_busy(const mano_playback_timeline_t *timeline) {
    return timeline != NULL && timeline->seek_decodes > 0U;
}

bool mano_playback_timeline_active(const mano_playback_timeline_t *timeline,
                                   uint64_t time_ms) {
    if (timeline == NULL) {
        return false;
    }

    for (size_t i = 0U; i < timeline->voice_end_count; ++i) {
        if (time_ms < timeline->voice_ends[i].end_ms) {
            return true;
        }
    }

    return false;
}
