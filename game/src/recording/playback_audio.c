#include "manotete/game/recording/playback_audio.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/game/recording/playback_decode.h"
#include "manotete/game/recording/playback_history.h"
#include "manotete/game/recording/playback_output.h"
#include "manotete/game/recording/playback_timeline.h"

struct mano_playback_audio {
    mano_audio_t *device;
    const mano_replay_source_t *source;
    mano_voice_decode_sink_t *sink;
    mano_playback_timeline_t *timeline;
    mano_playback_history_t *history;
    char owner;
};

static void playback_audio_collect(mano_playback_audio_t *audio,
                                   const mano_play_room_t *room,
                                   uint64_t time_ms, bool timeline_only) {
    mano_voice_decode_result_list_t results = {0};
    mano_voice_decode_result_list_t leftovers = {0};
    mano_playback_decode_take_results(audio->sink, &results);

    for (size_t i = 0U; i < results.count; ++i) {
        if (results.items[i].history) {
            mano_playback_history_accept(audio->history, &results.items[i]);
        } else if (timeline_only) {
            if (leftovers.count == leftovers.capacity) {
                size_t next =
                    leftovers.capacity == 0U ? 8U : leftovers.capacity * 2U;

                mano_voice_decode_result_t *block =
                    realloc(leftovers.items, next * sizeof(*block));

                if (block != NULL) {
                    leftovers.items = block;
                    leftovers.capacity = next;
                }
            }

            if (leftovers.count < leftovers.capacity) {
                leftovers.items[leftovers.count++] = results.items[i];
                results.items[i].clip = NULL;
            }
        } else {
            mano_playback_timeline_accept(audio->timeline, &results.items[i],
                                          room, time_ms);
        }
    }

    if (timeline_only && leftovers.count > 0U) {
        mano_playback_decode_append_results(audio->sink, &leftovers);
        memset(&leftovers, 0, sizeof(leftovers));
    }

    mano_voice_decode_result_list_destroy(&leftovers);
    // Results consumed by accept are still owned by the list; clips handed to
    // a timeline ready map were cloned, so releasing the list is always safe.
    mano_voice_decode_result_list_destroy(&results);
}

mano_playback_audio_t *mano_playback_audio_create(mano_task_pool_t *workers,
                                                  mano_audio_t *device,
                                                  const char *directory,
                                                  size_t directory_size) {
    if (workers == NULL) {
        return NULL;
    }

    mano_playback_audio_t *audio = calloc(1U, sizeof(*audio));

    if (audio == NULL) {
        return NULL;
    }

    audio->device = device;
    audio->sink = mano_voice_decode_sink_create();

    if (audio->sink == NULL) {
        free(audio);
        return NULL;
    }

    audio->timeline = mano_playback_timeline_create(
        workers, device, directory, directory_size, audio->sink, &audio->owner);

    audio->history = mano_playback_history_create(workers, device, directory,
                                                  directory_size, audio->sink);

    if (audio->timeline == NULL || audio->history == NULL) {
        mano_playback_audio_destroy(audio);
        return NULL;
    }

    return audio;
}

void mano_playback_audio_destroy(mano_playback_audio_t *audio) {
    if (audio == NULL) {
        return;
    }

    mano_playback_audio_stop_history(audio);
    mano_playback_output_stop_owner_voices(audio->device, &audio->owner);
    mano_playback_history_destroy(audio->history);
    mano_playback_timeline_destroy(audio->timeline);
    mano_voice_decode_sink_destroy(audio->sink);
    free(audio);
}

void mano_playback_audio_attach(mano_playback_audio_t *audio,
                                const mano_replay_source_t *source) {
    if (audio == NULL) {
        return;
    }

    mano_playback_audio_stop_history(audio);
    audio->source = source;
    mano_playback_timeline_attach(audio->timeline, source);
    mano_playback_history_attach(audio->history, source);
}

void mano_playback_audio_update(mano_playback_audio_t *audio,
                                const mano_play_room_t *room,
                                uint64_t time_ms) {
    if (audio == NULL) {
        return;
    }

    playback_audio_collect(audio, room, time_ms, false);

    if (audio->source == NULL) {
        return;
    }

    mano_playback_timeline_update(audio->timeline, room, time_ms);
    mano_playback_history_advance(audio->history, (uint64_t)SDL_GetTicks());
}

void mano_playback_audio_prepare(mano_playback_audio_t *audio,
                                 const mano_play_room_t *room,
                                 uint64_t time_ms) {
    if (audio == NULL || audio->source == NULL) {
        return;
    }

    // Preload only queues and submits decodes; nothing is in the due list, so
    // collecting here stores every finished clip in the timeline's ready map
    // instead of starting it.
    mano_playback_timeline_prepare(audio->timeline, room, time_ms);
    playback_audio_collect(audio, room, time_ms, false);
}

bool mano_playback_audio_preparing(const mano_playback_audio_t *audio) {
    return audio != NULL && audio->source != NULL &&
           mano_playback_timeline_preparing(audio->timeline);
}

void mano_playback_audio_resume(mano_playback_audio_t *audio,
                                const mano_play_room_t *room, uint64_t time_ms,
                                const size_t *voices, size_t voice_count) {
    if (audio != NULL && audio->source != NULL) {
        mano_playback_timeline_resume(audio->timeline, room, time_ms, voices,
                                      voice_count);
    }
}

void mano_playback_audio_stop(mano_playback_audio_t *audio) {
    if (audio == NULL) {
        return;
    }

    mano_playback_audio_stop_history(audio);
    mano_playback_output_stop_owner_voices(audio->device, &audio->owner);
    mano_playback_timeline_stop(audio->timeline);
}

bool mano_playback_audio_busy(const mano_playback_audio_t *audio) {
    return audio != NULL && mano_playback_timeline_busy(audio->timeline);
}

bool mano_playback_audio_active(const mano_playback_audio_t *audio,
                                uint64_t time_ms) {
    return audio != NULL &&
           mano_playback_timeline_active(audio->timeline, time_ms);
}

bool mano_playback_audio_history_available(const mano_playback_audio_t *audio,
                                           uint32_t utterance) {
    return audio != NULL &&
           mano_playback_history_available(audio->history, utterance);
}

void mano_playback_audio_play_history(mano_playback_audio_t *audio,
                                      uint32_t utterance) {
    if (audio != NULL) {
        mano_playback_history_play(audio->history, utterance);
    }
}

void mano_playback_audio_stop_history(mano_playback_audio_t *audio) {
    if (audio != NULL) {
        mano_playback_history_stop(audio->history);
    }
}

bool mano_playback_audio_history_playing(const mano_playback_audio_t *audio) {
    return audio != NULL && mano_playback_history_playing(audio->history);
}

void mano_playback_audio_pump_history(mano_playback_audio_t *audio,
                                      uint64_t now_ms) {
    if (audio == NULL) {
        return;
    }

    playback_audio_collect(audio, NULL, 0U, true);
    mano_playback_history_advance(audio->history, now_ms);
}
